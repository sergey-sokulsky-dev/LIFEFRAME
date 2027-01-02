#include "github_ota.h"

#include <HTTPClient.h>
#include <SHA2Builder.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_task_wdt.h>
#include <time.h>

#include "app_config.h"
#include "common/github_ca.h"
#include "common/storage.h"

namespace {

bool extractJsonString(const String& json, const char* key, String& out) {
    String pattern = String("\"") + key + "\"";
    int kIdx = json.indexOf(pattern);
    if (kIdx < 0) return false;
    int colon = json.indexOf(':', kIdx + pattern.length());
    if (colon < 0) return false;
    int q1 = json.indexOf('"', colon + 1);
    if (q1 < 0) return false;
    int q2 = json.indexOf('"', q1 + 1);
    if (q2 < 0) return false;
    out = json.substring(q1 + 1, q2);
    out.trim();
    return out.length() > 0;
}

bool extractJsonNumber(const String& json, const char* key, size_t& out) {
    String pattern = String("\"") + key + "\"";
    int kIdx = json.indexOf(pattern);
    if (kIdx < 0) return false;
    int colon = json.indexOf(':', kIdx + pattern.length());
    if (colon < 0) return false;
    int i = colon + 1;
    while (i < static_cast<int>(json.length()) && (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n')) {
        ++i;
    }
    size_t val = 0;
    bool hasDigit = false;
    while (i < static_cast<int>(json.length()) && json[i] >= '0' && json[i] <= '9') {
        val = val * 10 + static_cast<size_t>(json[i] - '0');
        hasDigit = true;
        ++i;
    }
    if (!hasDigit) return false;
    out = val;
    return true;
}

void parseSemVer(const String& s, int& maj, int& min, int& pat) {
    maj = min = pat = 0;
    const char* p = s.c_str();
    if (*p == 'v' || *p == 'V') ++p;
    sscanf(p, "%d.%d.%d", &maj, &min, &pat);
}

bool isAllowedFirmwareUrl(const String& url) {
    String expectedPrefix = String("https://github.com/") + AppConfig::GITHUB_REPO + "/releases/download/";
    if (url.startsWith(expectedPrefix)) {
        return true;
    }
    return url.startsWith("https://objects.githubusercontent.com/") ||
           url.startsWith("https://release-assets.githubusercontent.com/");
}

// Для проверки срока действия TLS-сертификатов mbedTLS требуется актуальное время.
bool ensureTlsTimeSynced() {
    if (time(nullptr) >= 1700000000L) {
        return true;
    }
    const char* currentTz = getenv("TZ");
    configTzTime((currentTz && currentTz[0]) ? currentTz : "UTC0",
                 "pool.ntp.org", "time.nist.gov", "de.pool.ntp.org");
    const unsigned long startMs = millis();
    while (millis() - startMs < 5000) {
        if (time(nullptr) >= 1700000000L) {
            return true;
        }
        delay(100);
    }
    return time(nullptr) >= 1700000000L;
}

} // namespace

namespace GithubOta {

bool fetchLatestRelease(ReleaseInfo& out) {
    out = ReleaseInfo{};
    if (WiFi.status() != WL_CONNECTED) {
        out.error = "Нет подключения к Wi-Fi.";
        return false;
    }

    if (!ensureTlsTimeSynced()) {
        out.error = "Не удалось синхронизировать время NTP для проверки TLS-сертификата GitHub.";
        return false;
    }

    WiFiClientSecure client;
    client.setCACert(GithubCa::ROOT_CAS);

    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(12000);
    http.setUserAgent("LIFEFRAME-OTA");

    if (!http.begin(client, AppConfig::GITHUB_MANIFEST_URL)) {
        out.error = "Не удалось открыть соединение с GitHub.";
        return false;
    }

    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        if (code == HTTP_CODE_NOT_FOUND) {
            out.error = "На GitHub ещё нет опубликованных релизов (manifest.json не найден).";
        } else {
            out.error = String("Ошибка GitHub HTTP ") + String(code);
        }
        http.end();
        return false;
    }

    constexpr int kMaxManifestBytes = 8192;
    const int contentLen = http.getSize();
    if (contentLen > kMaxManifestBytes) {
        out.error = "manifest.json слишком большой.";
        http.end();
        return false;
    }

    String payload = http.getString();
    http.end();
    if (payload.length() == 0 || payload.length() > kMaxManifestBytes) {
        out.error = "Некорректный размер manifest.json.";
        return false;
    }

    if (!extractJsonString(payload, "version", out.version) ||
        !extractJsonString(payload, "url", out.url)) {
        out.error = "Некорректный формат manifest.json.";
        return false;
    }
    extractJsonNumber(payload, "size", out.size);
    extractJsonString(payload, "sha256", out.sha256);
    out.sha256.toLowerCase();
    // Без контрольной суммы релиз не ставим: это единственная проверка целостности файла.
    if (out.sha256.length() != 64) {
        out.error = "В manifest.json нет контрольной суммы SHA-256.";
        return false;
    }

    if (!isAllowedFirmwareUrl(out.url)) {
        out.error = "Недопустимый URL прошивки в manifest.json.";
        return false;
    }

    // BIOS необязателен: при неполных данных просто не обновляем его.
    if (extractJsonString(payload, "bios_version", out.biosVersion)) {
        extractJsonString(payload, "bios_url", out.biosUrl);
        extractJsonNumber(payload, "bios_size", out.biosSize);
        extractJsonString(payload, "bios_sha256", out.biosSha256);
        out.biosSha256.toLowerCase();
        if (out.biosSha256.length() != 64 || out.biosSize == 0 || !isAllowedFirmwareUrl(out.biosUrl)) {
            out.biosVersion = "";
        }
    }

    out.ok = true;
    return true;
}

bool isNewerVersion(const String& remoteVer, const String& localVer) {
    int rMaj = 0, rMin = 0, rPat = 0;
    int lMaj = 0, lMin = 0, lPat = 0;
    parseSemVer(remoteVer, rMaj, rMin, rPat);
    parseSemVer(localVer, lMaj, lMin, lPat);
    if (rMaj != lMaj) return rMaj > lMaj;
    if (rMin != lMin) return rMin > lMin;
    return rPat > lPat;
}

bool isNewBios(const ReleaseInfo& rel) {
    const String installed = Storage::loadBiosVersion();
    return rel.biosVersion.length() > 0 && rel.biosVersion != Storage::loadBiosBad()
        && (installed.length() == 0 || isNewerVersion(rel.biosVersion, installed));
}

bool installFromRelease(const ReleaseInfo& rel, String& outError, bool asApp) {
    outError = "";
    if (!rel.ok || rel.url.length() == 0) {
        outError = "Данные релиза не загружены.";
        return false;
    }
    if (!isAllowedFirmwareUrl(rel.url)) {
        outError = "URL прошивки не принадлежит репозиторию LIFEFRAME.";
        return false;
    }

    const esp_partition_t* otaPartition = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr
    );
    if (!otaPartition) {
        outError = "Раздел ota_0 не найден.";
        return false;
    }
    if (rel.size > 0 && rel.size > otaPartition->size) {
        outError = "Размер прошивки превышает раздел ota_0.";
        return false;
    }
    if (rel.sha256.length() != 64) {
        outError = "Отсутствует или некорректен SHA-256.";
        return false;
    }

    if (!ensureTlsTimeSynced()) {
        outError = "Не удалось синхронизировать время NTP для проверки TLS-сертификата GitHub.";
        return false;
    }

    WiFiClientSecure client;
    client.setCACert(GithubCa::ROOT_CAS);

    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(20000);
    http.setUserAgent("LIFEFRAME-OTA");

    Serial.printf("GITHUB OTA: downloading %s...\n", rel.url.c_str());
    if (!http.begin(client, rel.url)) {
        outError = "Не удалось подключиться к GitHub для скачивания .bin.";
        return false;
    }

    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        outError = String("Ошибка скачивания .bin (HTTP ") + String(code) + ")";
        http.end();
        return false;
    }

    const int contentLen = http.getSize();
    if (contentLen > 0 && static_cast<size_t>(contentLen) > otaPartition->size) {
        outError = "Размер файла превышает раздел ota_0.";
        http.end();
        return false;
    }

    esp_ota_handle_t otaHandle = 0;
    esp_err_t err = esp_ota_begin(otaPartition, OTA_SIZE_UNKNOWN, &otaHandle);
    if (err != ESP_OK) {
        outError = String("Ошибка esp_ota_begin: ") + esp_err_to_name(err);
        http.end();
        return false;
    }

    // Если установка сорвалась, портим начало раздела: непроверенный файл не должен запуститься.
    struct EraseOnFailure {
        const esp_partition_t* part;
        bool done = false;
        ~EraseOnFailure() {
            if (!done) esp_partition_erase_range(part, 0, 4096);
        }
    } guard{otaPartition};

    SHA256Builder sha;
    sha.begin();

    WiFiClient* stream = http.getStreamPtr();
    uint8_t buf[2048];
    size_t written = 0;
    unsigned long lastDataMs = millis();

    while ((http.connected() || stream->available() > 0) &&
           (contentLen < 0 || written < static_cast<size_t>(contentLen))) {
        esp_task_wdt_reset(); // долгое скачивание — не зависание
        int avail = stream->available();
        if (avail > 0) {
            int toRead = (avail > static_cast<int>(sizeof(buf))) ? static_cast<int>(sizeof(buf)) : avail;
            int n = stream->readBytes(buf, toRead);
            if (n <= 0) {
                continue;
            }
            lastDataMs = millis();

            if (written == 0 && buf[0] != 0xE9) {
                outError = "Некорректный заголовок ESP32 (ожидался байт 0xE9).";
                esp_ota_abort(otaHandle);
                http.end();
                return false;
            }
            if (written + static_cast<size_t>(n) > otaPartition->size) {
                outError = "Превышен размер раздела ota_0.";
                esp_ota_abort(otaHandle);
                http.end();
                return false;
            }

            err = esp_ota_write(otaHandle, buf, n);
            if (err != ESP_OK) {
                outError = String("Ошибка записи OTA: ") + esp_err_to_name(err);
                esp_ota_abort(otaHandle);
                http.end();
                return false;
            }
            sha.add(buf, static_cast<size_t>(n));
            written += static_cast<size_t>(n);
        } else {
            if (millis() - lastDataMs > 15000) {
                outError = "Таймаут скачивания прошивки с GitHub.";
                esp_ota_abort(otaHandle);
                http.end();
                return false;
            }
            delay(10);
        }
    }

    http.end();
    sha.calculate();

    if (written == 0) {
        esp_ota_abort(otaHandle);
        outError = "Скачан пустой файл прошивки.";
        return false;
    }
    if (rel.size > 0 && written != rel.size) {
        esp_ota_abort(otaHandle);
        outError = "Размер скачанного файла не совпадает с manifest.json.";
        return false;
    }
    {
        String actualHash = sha.toString();
        if (!actualHash.equalsIgnoreCase(rel.sha256)) {
            esp_ota_abort(otaHandle);
            outError = "Ошибка контрольной суммы SHA-256 — файл повреждён.";
            return false;
        }
    }

    err = esp_ota_end(otaHandle);
    if (err != ESP_OK) {
        outError = String("Невалидный образ прошивки: ") + esp_err_to_name(err);
        return false;
    }

    err = esp_ota_set_boot_partition(otaPartition);
    if (err != ESP_OK) {
        outError = String("Не удалось активировать ota_0: ") + esp_err_to_name(err);
        return false;
    }

    guard.done = true;
    if (asApp) {
        Storage::clearBiosStage();
        Storage::saveInstalledAppVersion(rel.version);
    }
    Serial.printf("GITHUB OTA: installed v%s (%u bytes, SHA-256 verified).\n",
                  rel.version.c_str(), static_cast<unsigned>(written));
    return true;
}

} // namespace GithubOta
