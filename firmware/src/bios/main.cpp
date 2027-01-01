#include <Arduino.h>
#include <WiFi.h>
#include <SHA2Builder.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

#include "app_config.h"
#include "bios_display.h"
#include "board_pins.h"
#include "common/device_auth.h"
#include "common/github_ota.h"
#include "common/storage.h"
#include "wifi_portal.h"

namespace {

constexpr uint32_t kBootWindowMs = 2500;
constexpr uint32_t kResetHoldMs = 3000;
// Зависший BIOS перезагружается сам. Запас большой: загрузка прошивки идёт долго.
constexpr uint32_t kWdtTimeoutMs = 5UL * 60UL * 1000UL;

void initWatchdog() {
    esp_task_wdt_config_t cfg = {
        .timeout_ms = kWdtTimeoutMs,
        .idle_core_mask = 0,
        .trigger_panic = true,
    };
    esp_task_wdt_reconfigure(&cfg);
    esp_task_wdt_add(nullptr);
}

unsigned long bootBtnPressedAt = 0;

// Если сохранённая сеть не ответила (например, роутер ещё загружается после отключения света),
// портал не должен висеть вечно: без подключённых клиентов перезагружаемся и пробуем снова.
constexpr uint32_t kRetrySavedWifiMs = 10UL * 60UL * 1000UL;
bool retrySavedWifi = false;
unsigned long portalIdleSinceMs = 0;

// Автообновление: если прежнее приложение уже стёрто, а установить не вышло, пробуем снова.
constexpr uint32_t kUpdateRetryMs = 30UL * 60UL * 1000UL;
bool retryUpdate = false;
bool installNow = false;
constexpr uint32_t kFirstInstallRetryMs = 5UL * 60UL * 1000UL;
unsigned long lastUpdateTryMs = 0;
// Приложение уже стёрто или не ставилось: сначала повторяем быстро, потом всё реже.
uint8_t updateTries = 0;
bool appBroken = false; // приложение падает после запуска: ждём выпуск новее

// Плата не должна навсегда оставаться в BIOS: без действий пользователя она возвращается в календарь.
constexpr uint32_t kIdleReturnMs = 30UL * 60UL * 1000UL;
unsigned long idleSinceMs = 0;

// false, если в ota_0 лежит приложение, которое уже не смогло запуститься.
bool appIsBootable() {
    const esp_partition_t* app = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr
    );
    if (!app || Storage::hasBiosStage()) {
        return false;
    }
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(app, &state) != ESP_OK
        || (state != ESP_OTA_IMG_INVALID && state != ESP_OTA_IMG_ABORTED);
}

// Возвращается в приложение, только если образ в ota_0 цел; тогда функция не возвращается.
void returnToApp() {
    if (Storage::hasBiosStage()) {
        return; // в ota_0 сейчас не приложение
    }
    const esp_partition_t* app = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr
    );
    if (app && esp_ota_set_boot_partition(app) == ESP_OK) {
        Storage::clearUpdatePending();
        ESP.restart();
    }
}

// Ставит свежий выпуск. При успехе перезагружает плату в новое приложение.
void tryInstallUpdate() {
    Storage::UpdateState st;
    Storage::loadUpdateState(st);

    GithubOta::ReleaseInfo rel;
    if (!GithubOta::fetchLatestRelease(rel)) {
        return;
    }
    if (rel.version == st.bad) {
        // Приложения нет совсем: даём той же версии один второй шанс. Откат мог случиться
        // просто потому, что в первый запуск выключили питание.
        if (appIsBootable() || Storage::loadSecondChance() == rel.version) {
            return;
        }
        Storage::saveSecondChance(rel.version);
    }
    String current;
    if (st.pending != st.bad && Storage::loadInstalledAppVersion(current)
        && !GithubOta::isNewerVersion(rel.version, current)) {
        if (appBroken) {
            return; // тот же выпуск не поможет
        }
        returnToApp();
    }
    String error;
    if (!GithubOta::installFromRelease(rel, error)) {
        Serial.printf("BIOS: auto update failed: %s\n", error.c_str());
        return;
    }
    Storage::saveCounter(Storage::kAppBroken, 0);
    st.pending = rel.version;
    st.installed = true;
    Storage::saveUpdateState(st);
    Storage::clearLastRenderDate(); // новая версия может рисовать экран иначе
    delay(300);
    ESP.restart();
}

// Выполняется до вывода на экран: при удачном обновлении календарь не сменяется экраном BIOS.
void runPendingUpdate() {
    Storage::UpdateState st;
    Storage::loadUpdateState(st);
    if (st.pending.length() == 0) {
        return;
    }
    if (st.installed || st.pending == st.bad) {
        // Новое приложение не подтвердило запуск. Эту версию не ставим, ждём другой выпуск.
        st.bad = st.pending;
        st.installed = false;
        Storage::saveUpdateState(st);
        retryUpdate = true;
        lastUpdateTryMs = millis();
        return;
    }
    Storage::saveCounter(Storage::kUpdateFailed, 1); // снимет приложение, если всё получится
    Storage::WifiCredentials creds;
    if (Storage::loadWifi(creds) && WifiPortal::connectSaved(creds)) {
        for (int attempt = 0; attempt < 3; ++attempt) {
            esp_task_wdt_reset();
            tryInstallUpdate();
            returnToApp(); // сюда доходим только после неудачи: прежнее приложение цело?
            delay(5000);
        }
    } else {
        returnToApp();
    }
    retryUpdate = true;
    lastUpdateTryMs = millis();
}

void pollUpdateRetry() {
    if (!retryUpdate || !WifiPortal::isConnected()) {
        return;
    }
    const uint32_t wait = WifiPortal::hasApp() ? kUpdateRetryMs
        : updateTries < 2 ? 60UL * 1000UL : kFirstInstallRetryMs;
    if (!installNow && millis() - lastUpdateTryMs < wait) {
        return;
    }
    installNow = false;
    lastUpdateTryMs = millis();
    if (updateTries < 255) ++updateTries;
    tryInstallUpdate();
}

// Из коробки: приложения ещё нет, поэтому ставим свежий выпуск сами, без кнопок.
void installIfNoApp() {
    if (!WifiPortal::hasApp()) {
        retryUpdate = true;
        installNow = true;
    }
}

// Настройка сохранена: возвращаемся в приложение, а если его нет, ставим.
void pollSetupFinished() {
    if (!WifiPortal::takeSetupFinished()) {
        return;
    }
    retrySavedWifi = false;
    if (WifiPortal::hasApp() && appIsBootable()) {
        returnToApp();
    }
    installIfNoApp();
}

void pollSavedWifiRetry() {
    if (!retrySavedWifi) {
        return;
    }
    if (WifiPortal::isConnected()) {
        retrySavedWifi = false;
    } else if (WiFi.softAPgetStationNum() > 0) {
        portalIdleSinceMs = millis();
    } else if (millis() - portalIdleSinceMs >= kRetrySavedWifiMs) {
        Serial.println("BIOS: portal idle -> back to app or reboot to retry saved Wi-Fi.");
        if (appIsBootable()) {
            returnToApp();
        }
        ESP.restart();
    }
}

void pollIdleReturn() {
    if (WiFi.softAPgetStationNum() > 0) {
        idleSinceMs = millis();
        return;
    }
    const uint32_t lastAuth = DeviceAuth::lastAuthMs();
    if (millis() - idleSinceMs < kIdleReturnMs || (lastAuth != 0 && millis() - lastAuth < kIdleReturnMs)) {
        return;
    }
    idleSinceMs = millis();
    Storage::WifiCredentials creds;
    if (Storage::loadWifi(creds) && appIsBootable()) {
        Serial.println("BIOS: idle for 30 min -> back to app.");
        returnToApp();
    }
}

bool safeMode = false;

// Страховка для обновляемого BIOS: три сбоя подряд — уходим в приложение,
// а оно скачает исправленный BIOS. Должна выполняться самой первой.
void guardAgainstCrashLoop() {
    const esp_reset_reason_t reason = esp_reset_reason();
    const bool crashed = reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT
        || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
    const uint8_t count = crashed ? Storage::loadBiosCrashes() + 1 : 0;
    Storage::saveBiosCrashes(count);
    if (count >= 3) {
        if (appIsBootable()) {
            Storage::saveBiosCrashes(0);
            returnToApp();
        }
        safeMode = true; // уходить некуда: оставляем только сеть и веб-панель
    }
}

const esp_partition_t* findApp(esp_partition_subtype_t subtype) {
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, subtype, nullptr);
}

bool runningFromOta0() {
    const esp_partition_t* running = esp_ota_get_running_partition();
    return running && running->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0;
}

// SHA-256 первых size байт раздела.
String partitionSha(const esp_partition_t* part, uint32_t size) {
    static uint8_t buf[4096];
    SHA256Builder sha;
    sha.begin();
    for (uint32_t done = 0; done < size; done += sizeof(buf)) {
        const uint32_t len = size - done < sizeof(buf) ? size - done : sizeof(buf);
        esp_task_wdt_reset();
        if (esp_partition_read(part, done, buf, len) != ESP_OK) {
            return "";
        }
        sha.add(buf, len);
    }
    sha.calculate();
    return sha.toString();
}

// Переписывает себя из ota_0 в factory. Первый сектор пишется последним:
// недописанный BIOS загрузчик не запустит, а ota_0 всё это время остаётся выбранным.
bool copySelfToFactory(const Storage::BiosStage& stage) {
    constexpr uint32_t kSector = 4096;
    const esp_partition_t* from = esp_ota_get_running_partition();
    const esp_partition_t* to = findApp(ESP_PARTITION_SUBTYPE_APP_FACTORY);
    if (!to || stage.size < kSector || stage.size > to->size
        || !partitionSha(from, stage.size).equalsIgnoreCase(stage.sha256)) {
        return false;
    }
    if (partitionSha(to, stage.size).equalsIgnoreCase(stage.sha256)) {
        return true; // уже переписано, питание пропало перед переключением
    }
    static uint8_t head[kSector];
    static uint8_t sector[kSector];
    if (esp_partition_read(from, 0, head, kSector) != ESP_OK
        || esp_partition_erase_range(to, 0, kSector) != ESP_OK) {
        return false;
    }
    for (uint32_t done = kSector; done < stage.size; done += kSector) {
        const uint32_t len = stage.size - done < kSector ? stage.size - done : kSector;
        esp_task_wdt_reset();
        if (esp_partition_read(from, done, sector, len) != ESP_OK
            || esp_partition_erase_range(to, done, kSector) != ESP_OK
            || esp_partition_write(to, done, sector, len) != ESP_OK) {
            return false;
        }
    }
    return esp_partition_write(to, 0, head, kSector) == ESP_OK
        && partitionSha(to, stage.size).equalsIgnoreCase(stage.sha256);
}

// Главное умение BIOS это скачать следующую версию. Без него пробу не засчитываем.
bool canReachReleases() {
    Storage::WifiCredentials creds;
    if (!Storage::loadWifi(creds) || !WifiPortal::connectSaved(creds)) {
        return false;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        esp_task_wdt_reset();
        GithubOta::ReleaseInfo rel;
        if (GithubOta::fetchLatestRelease(rel)) {
            return true;
        }
        delay(5000);
    }
    return false;
}

// Новый BIOS запущен из ota_0. Если он упадёт до подтверждения, загрузчик вернёт старый.
// Доказав, что работает, он занимает factory. Возвращается, только если factory не записать
// и старый BIOS уже стёрт: тогда плата продолжает работать как BIOS из ota_0.
void runStagedBios() {
    Storage::BiosStage stage;
    Storage::loadBiosStage(stage);

    const esp_partition_t* running = esp_ota_get_running_partition();
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    const bool onTrial = esp_ota_get_state_partition(running, &state) == ESP_OK
        && state == ESP_OTA_IMG_PENDING_VERIFY;

    BiosDisplay::init();
    Storage::WifiCredentials creds;
    Storage::loadWifi(creds);
    if (onTrial) {
        if (!canReachReleases()) {
            // Не подтверждаем: загрузчик вернёт старый BIOS. Это может быть и просто роутер.
            Storage::saveCounter(Storage::kNetTrialFlag, 1);
            ESP.restart();
        }
        BiosDisplay::showConnected(creds.ssid.c_str(), WiFi.localIP().toString().c_str());
        WifiPortal::startStatusServer();
        WifiPortal::handleClient();
        Storage::clearLastRenderDate();
        esp_ota_mark_app_valid_cancel_rollback();
    }

    const esp_partition_t* factory = findApp(ESP_PARTITION_SUBTYPE_APP_FACTORY);
    if (copySelfToFactory(stage)) {
        Storage::saveBiosVersion(stage.version);
        Storage::saveBiosRequest("");
        Storage::saveCounter(Storage::kNetTrialCount, 0);
        Storage::saveCounter(Storage::kCopyFailCount, 0);
        esp_ota_set_boot_partition(factory);
        ESP.restart();
    }
    const uint8_t fails = Storage::loadCounter(Storage::kCopyFailCount);
    if (fails < 3) {
        Storage::saveCounter(Storage::kCopyFailCount, fails + 1);
        delay(10000);
        ESP.restart();
    }
    // Копирование не выходит. Если старый BIOS цел, возвращаемся в него (образ проверяет сама ESP-IDF).
    Storage::saveBiosBad(stage.version);
    Storage::saveBiosRequest("");
    if (esp_ota_set_boot_partition(factory) == ESP_OK) {
        Storage::saveCounter(Storage::kCopyFailCount, 0);
        ESP.restart();
    }
}

// Старый BIOS: кладёт заказанный новый в ota_0 и запускает его на проверку.
void runBiosUpdate() {
    const String wanted = Storage::loadBiosRequest();
    if (wanted.length() == 0) {
        return;
    }
    const esp_partition_t* app = findApp(ESP_PARTITION_SUBTYPE_APP_OTA_0);
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    if (Storage::hasBiosStage() && app && esp_ota_get_state_partition(app, &state) == ESP_OK
        && (state == ESP_OTA_IMG_INVALID || state == ESP_OTA_IMG_ABORTED)) {
        // Новый BIOS не подтвердил запуск: эту версию больше не ставим.
        // Если проба сорвалась из-за сети, версию не бракуем: три попытки в разные дни.
        const bool network = Storage::loadCounter(Storage::kNetTrialFlag) != 0;
        const uint8_t netFails = network ? Storage::loadCounter(Storage::kNetTrialCount) + 1 : 0;
        Storage::saveCounter(Storage::kNetTrialFlag, 0);
        if (!network || netFails >= 3) {
            Storage::saveBiosBad(wanted);
        }
        Storage::saveCounter(Storage::kNetTrialCount, netFails >= 3 ? 0 : netFails);
        Storage::saveBiosRequest("");
        esp_ota_set_boot_partition(findApp(ESP_PARTITION_SUBTYPE_APP_FACTORY));
        return;
    }
    Storage::WifiCredentials creds;
    GithubOta::ReleaseInfo rel;
    if (wanted != Storage::loadBiosBad() && Storage::loadWifi(creds) && WifiPortal::connectSaved(creds)
        && GithubOta::fetchLatestRelease(rel) && rel.biosVersion == wanted) {
        const esp_partition_t* factory = findApp(ESP_PARTITION_SUBTYPE_APP_FACTORY);
        if (!factory || rel.biosSize > factory->size) {
            if (factory) Storage::saveBiosBad(wanted); // не поместится: даже не начинаем
            Storage::saveBiosRequest("");
            return;
        }
        Storage::BiosStage stage;
        stage.version = rel.biosVersion;
        stage.size = rel.biosSize;
        stage.sha256 = rel.biosSha256;
        GithubOta::ReleaseInfo image = rel;
        image.url = rel.biosUrl;
        image.size = rel.biosSize;
        image.sha256 = rel.biosSha256;
        // Пустой otadata: без подтверждения загрузчик вернётся именно сюда.
        esp_ota_set_boot_partition(factory);
        Storage::saveBiosStage(stage);
        String error;
        if (GithubOta::installFromRelease(image, error, false)) {
            delay(300);
            ESP.restart();
        }
        Serial.printf("BIOS: update failed: %s\n", error.c_str());
    }
    Storage::saveBiosRequest(""); // приложение закажет снова при следующей проверке
}

bool checkBootButtonWindow() {
    unsigned long startMs = millis();
    digitalWrite(BoardPins::USER_LED, HIGH);
    while (millis() - startMs < kBootWindowMs) {
        if (digitalRead(BoardPins::BOOT_BTN) == LOW) {
            digitalWrite(BoardPins::USER_LED, LOW);
            return true;
        }
        delay(20);
    }
    digitalWrite(BoardPins::USER_LED, LOW);
    return false;
}

void pollResetButton() {
    if (digitalRead(BoardPins::BOOT_BTN) == LOW) {
        if (bootBtnPressedAt == 0) {
            bootBtnPressedAt = millis();
        } else if (millis() - bootBtnPressedAt >= kResetHoldMs) {
            Serial.println("BIOS: BOOT held 3s -> clearing Wi-Fi & Admin Password and rebooting...");
            digitalWrite(BoardPins::USER_LED, HIGH);
            Storage::clearWifi();
            Storage::clearAdminPass();
            Storage::clearApPasscode();
            Storage::clearUpdatePending();
            delay(300);
            ESP.restart();
        }
    } else {
        bootBtnPressedAt = 0;
    }
}

} // namespace

// Не даём Arduino подтвердить прошивку раньше нас: иначе откат нового BIOS не сработает.
extern "C" bool verifyRollbackLater() {
    return true;
}

void setup() {
    guardAgainstCrashLoop();

    pinMode(BoardPins::USER_LED, OUTPUT);
    pinMode(BoardPins::BOOT_BTN, INPUT_PULLUP);

    Serial.begin(115200);
    delay(600);
    initWatchdog();

    Serial.println();
    Serial.printf("=== %s BIOS v%s (%s) ===\n",
                  AppConfig::APP_NAME,
                  AppConfig::BIOS_VERSION_STR,
                  ESP.getChipModel());

    // 1. Окно 2.5 с для принудительного сброса (если нажать BOOT при старте).
    bool forceSetup = checkBootButtonWindow();
    if (forceSetup) {
        Serial.println("BIOS: BOOT pressed at startup -> forcing Wi-Fi & Admin setup.");
        Storage::clearWifi();
        Storage::clearAdminPass();
        Storage::clearApPasscode();
    }

    DeviceAuth::migrateAdminPassword();
    Storage::markBiosAutoUpdate();
    if (runningFromOta0()) {
        runStagedBios();
    }
    Storage::saveBiosVersion(AppConfig::BIOS_VERSION_STR);
    if (forceSetup) {
        Storage::clearUpdatePending();
        Storage::saveBiosRequest("");
    } else if (!safeMode && !runningFromOta0()) {
        runBiosUpdate();
        runPendingUpdate();
    }

    // В безопасном режиме экран и автоустановку не трогаем: сбой мог быть в них.
    if (safeMode) WifiPortal::disableDisplay();
    if (!safeMode) BiosDisplay::init();
    // BIOS занимает экран, поэтому приложение не должно считать календарь нарисованным.
    Storage::clearLastRenderDate();

    // 2. Пробуем подключиться к сохранённой сети; при неудаче поднимаем LIFEFRAME-Setup.
    Storage::WifiCredentials creds;
    if (!forceSetup && Storage::loadWifi(creds)) {
        if (WifiPortal::connectSaved(creds)) {
            if (!safeMode) BiosDisplay::showConnected(creds.ssid.c_str(), WiFi.localIP().toString().c_str());
            WifiPortal::startStatusServer();
            if (!safeMode) installIfNoApp();
            appBroken = Storage::loadCounter(Storage::kAppBroken) != 0;
            if (appBroken && !safeMode) {
                retryUpdate = true;
                installNow = true;
            }
            return;
        }

        String apPass = WifiPortal::getApPassword();
        if (!safeMode) BiosDisplay::showSetupMode(
            WifiPortal::AP_SSID,
            apPass.c_str(),
            WifiPortal::AP_IP,
            "Сохранённый Wi-Fi недоступен. Настройте снова."
        );
        WifiPortal::startSetupPortal();
        retrySavedWifi = true;
        portalIdleSinceMs = millis();
        return;
    }

    String apPass = WifiPortal::getApPassword();
    if (!safeMode) BiosDisplay::showSetupMode(WifiPortal::AP_SSID, apPass.c_str(), WifiPortal::AP_IP);
    WifiPortal::startSetupPortal();
}

void loop() {
    esp_task_wdt_reset();
    WifiPortal::handleClient();
    if (!safeMode) pollSetupFinished();
    pollResetButton();
    pollSavedWifiRetry();
    if (!safeMode) pollUpdateRetry();
    pollIdleReturn();
    delay(10);
}
