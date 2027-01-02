#include "device_auth.h"
#include "common/storage.h"
#include <esp_random.h>
#include <MD5Builder.h>

namespace {

constexpr uint32_t kLockoutDurationMs = 30UL * 60UL * 1000UL; // 30 минут
constexpr uint32_t kNonceLifetimeMs = 60UL * 60UL * 1000UL;   // потом браузер молча берёт новый
// Браузер сам отправляет старый закэшированный пароль (например после сброса), поэтому блокируем
// не с первой, а с третьей подряд неверной попытки (1 = блокировка сразу).
constexpr uint8_t kMaxFailedAttempts = 3;
// Защита от подбора с разных адресов: после стольких ошибок за 30 минут новые адреса ждут.
// Адрес, с которого уже входили после включения, это не затрагивает.
constexpr uint8_t kMaxFailedTotal = 20;
constexpr const char* kRealm = "LIFEFRAME";

size_t utf8CodepointCount(const String& text) {
    size_t count = 0;
    for (size_t i = 0; i < text.length(); ++i) {
        if ((static_cast<uint8_t>(text[i]) & 0xC0) != 0x80) ++count;
    }
    return count;
}

struct Client {
    uint32_t ip = 0;
    uint8_t failed = 0;
    bool locked = false;
    bool trusted = false;
    uint32_t lockStartMs = 0;
    uint32_t seenMs = 0;
};
Client clients[8];

uint8_t totalFailed = 0;
uint32_t totalStartMs = 0;
bool lastNonceStale = false;

uint32_t clientIp(WebServer& server) {
    return static_cast<uint32_t>(server.client().remoteIP());
}

Client* findClient(uint32_t ip) {
    for (Client& c : clients) {
        if (c.ip == ip) return &c;
    }
    return nullptr;
}

// Запись для нового адреса: пустая, иначе самая старая из обычных.
Client& addClient(uint32_t ip) {
    Client* slot = findClient(ip);
    if (slot) return *slot;
    int best = -1;
    uint32_t bestScore = 0;
    for (int i = 0; i < 8; ++i) {
        const Client& c = clients[i];
        const uint32_t rank = c.ip == 0 ? 3 : (!c.locked && !c.trusted ? 2 : (c.locked ? 1 : 0));
        const uint32_t age = (millis() - c.seenMs) / 1000UL;
        const uint32_t score = rank * 10000000UL + age;
        if (best < 0 || score > bestScore) {
            best = i;
            bestScore = score;
        }
    }
    clients[best] = Client{};
    clients[best].ip = ip;
    clients[best].seenMs = millis();
    return clients[best];
}

uint32_t remainingMs(uint32_t ip) {
    Client* c = findClient(ip);
    if (c && c->locked) {
        const uint32_t elapsed = millis() - c->lockStartMs;
        if (elapsed < kLockoutDurationMs) return kLockoutDurationMs - elapsed;
        c->locked = false;
    }
    if (totalFailed > 0 && millis() - totalStartMs >= kLockoutDurationMs) {
        totalFailed = 0;
    }
    if (totalFailed >= kMaxFailedTotal && !(c && c->trusted)) {
        return kLockoutDurationMs - (millis() - totalStartMs);
    }
    return 0;
}

void registerFailure(uint32_t ip) {
    Client& c = addClient(ip);
    c.seenMs = millis();
    if (totalFailed == 0) totalStartMs = millis();
    if (totalFailed < kMaxFailedTotal) ++totalFailed;
    if (++c.failed >= kMaxFailedAttempts) {
        c.failed = 0;
        c.locked = true;
        c.lockStartMs = millis();
        Serial.println("AUTH: Wrong Admin password! This address is locked for 30 minutes.");
    }
}

void registerSuccess(uint32_t ip) {
    Client& c = addClient(ip);
    c.seenMs = millis();
    c.failed = 0;
    c.trusted = true;
}

String md5(const String& text) {
    MD5Builder b;
    b.begin();
    b.add(text);
    b.calculate();
    return b.toString();
}

String randomHex() {
    uint8_t rnd[16];
    esp_fill_random(rnd, sizeof(rnd));
    char hex[33];
    for (size_t i = 0; i < sizeof(rnd); ++i) {
        snprintf(hex + i * 2, 3, "%02x", rnd[i]);
    }
    hex[32] = '\0';
    return String(hex);
}

// Выданные сервером одноразовые числа (nonce). Каждый номер запроса (nc) принимается
// только раз, поэтому перехваченный заголовок повторить нельзя.
struct Nonce {
    String value;
    uint32_t issuedMs = 0;
    uint32_t usedMs = 0;
    uint32_t maxNc = 0;
    uint32_t window = 0; // какие из последних 32 номеров уже были
    uint32_t lastNc = 0;
    uint32_t lastIp = 0;
    uint16_t lastPort = 0;
};
Nonce nonces[16];
uint32_t lastSuccessMs = 0;

String makeNonce() {
    // Свободная ячейка, иначе самая старая неиспользованная, иначе давно не нужная.
    int best = 0;
    uint32_t bestScore = 0;
    for (int i = 0; i < 16; ++i) {
        const Nonce& n = nonces[i];
        const uint32_t rank = n.value.length() == 0 ? 2 : (n.maxNc == 0 ? 1 : 0);
        const uint32_t age = (millis() - (n.maxNc ? n.usedMs : n.issuedMs)) / 1000UL;
        const uint32_t score = rank * 10000000UL + age;
        if (i == 0 || score > bestScore) {
            best = i;
            bestScore = score;
        }
    }
    nonces[best] = Nonce{};
    nonces[best].value = randomHex();
    nonces[best].issuedMs = millis();
    return nonces[best].value;
}

bool useNonce(WebServer& server, const String& value, const String& ncText) {
    const uint32_t nc = static_cast<uint32_t>(strtoul(ncText.c_str(), nullptr, 16));
    if (nc == 0 || value.length() == 0) return false;
    const uint32_t ip = clientIp(server);
    const uint16_t port = server.client().remotePort();
    for (Nonce& n : nonces) {
        if (n.value != value) continue;
        if (millis() - n.issuedMs >= kNonceLifetimeMs) return false;
        if (nc > n.maxNc) {
            const uint32_t shift = nc - n.maxNc;
            n.window = shift >= 32 ? 0 : n.window << shift;
            n.window |= 1UL;
            n.maxNc = nc;
        } else {
            const uint32_t back = n.maxNc - nc;
            if (back >= 32) return false;
            if (n.window & (1UL << back)) {
                // Повторная проверка того же самого запроса (загрузка файла), а не новый запрос.
                return nc == n.lastNc && ip == n.lastIp && port == n.lastPort;
            }
            n.window |= 1UL << back;
        }
        n.lastNc = nc;
        n.lastIp = ip;
        n.lastPort = port;
        n.usedMs = millis();
        return true;
    }
    return false;
}

const String& opaqueValue() {
    static String value;
    if (value.length() == 0) value = randomHex();
    return value;
}

// Значение поля из заголовка «Digest a="..", b=..».
String digestParam(const String& header, const char* name) {
    const int len = header.length();
    if (len < 7 || !header.substring(0, 7).equalsIgnoreCase("Digest ")) {
        return "";
    }
    int i = 7; // после "Digest "
    while (i < len) {
        while (i < len && (header[i] == ' ' || header[i] == ',')) ++i;
        const int keyStart = i;
        while (i < len && header[i] != '=') ++i;
        if (i >= len) break;
        const String key = header.substring(keyStart, i);
        ++i;
        String value;
        if (i < len && header[i] == '"') {
            ++i;
            while (i < len && header[i] != '"') {
                if (header[i] == '\\' && i + 1 < len) ++i;
                value += header[i++];
            }
            if (i < len) ++i;
        } else {
            const int start = i;
            while (i < len && header[i] != ',') ++i;
            value = header.substring(start, i);
        }
        if (key == name) return value;
    }
    return "";
}

bool sameText(const String& a, const String& b) {
    if (a.length() != b.length()) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < a.length(); ++i) {
        diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    }
    return diff == 0;
}

String digestHash(const String& password) {
    return md5(String(DeviceAuth::ADMIN_USER) + ":" + kRealm + ":" + password);
}

String adminHash() {
    String stored;
    if (Storage::loadAdminHash(stored)) return stored;
    if (Storage::loadAdminPass(stored)) return digestHash(stored); // ещё не перенесён
    return digestHash(DeviceAuth::getDevicePasscode());
}

// Совпадает ли ответ клиента с паролем. Свежесть nonce проверяется отдельно.
bool isPasswordRight(WebServer& server, const String& header) {
    const String uri = digestParam(header, "uri");
    const String nonce = digestParam(header, "nonce");
    const String nc = digestParam(header, "nc");
    const String cnonce = digestParam(header, "cnonce");
    const int query = uri.indexOf('?');
    const String path = query < 0 ? uri : uri.substring(0, query);
    if (digestParam(header, "username") != DeviceAuth::ADMIN_USER
        || digestParam(header, "realm") != kRealm
        || digestParam(header, "qop") != "auth"
        || nonce.length() == 0 || path != server.uri()) {
        return false;
    }
    const String method = http_method_str(server.method());
    const String expected = md5(adminHash() + ":" + nonce + ":" + nc + ":" + cnonce
                                + ":auth:" + md5(method + ":" + uri));
    return sameText(digestParam(header, "response"), expected);
}

void sendLockoutResponse(WebServer& server) {
    uint32_t remSec = DeviceAuth::getLockoutRemainingSeconds(server);
    uint32_t mins = remSec / 60;
    uint32_t secs = remSec % 60;

    char timeBuf[16];
    snprintf(timeBuf, sizeof(timeBuf), "%02lu:%02lu",
             static_cast<unsigned long>(mins),
             static_cast<unsigned long>(secs));

    server.sendHeader("Retry-After", String(remSec));
    server.sendHeader("Cache-Control", "no-store");

    String html = F(
        "<!DOCTYPE html><html lang='ru'><head>"
        "<meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>LIFEFRAME — Доступ заблокирован</title>"
        "<style>"
        "body{font-family:Inter,-apple-system,BlinkMacSystemFont,Segoe UI,sans-serif;"
        "background:#e0261c;color:#efeee8;margin:0;padding:48px 20px}"
        ".card{max-width:440px;margin:0 auto}"
        ".badge{display:inline-block;border:1px solid #efeee8;border-radius:99px;font-size:11px;"
        "font-weight:700;padding:4px 10px;margin-bottom:22px}"
        "h1{margin:0 0 14px;font-size:48px;line-height:.95;letter-spacing:-.05em}"
        ".timer{font-size:72px;font-weight:900;letter-spacing:-.03em;margin:22px 0;border-block:3px solid #efeee8;padding:10px 0}"
        "p{font-size:16px;line-height:1.5;margin:8px 0}"
        "</style></head><body><div class='card'>"
        "<div class='badge'>ДОСТУП ЗАБЛОКИРОВАН</div>"
        "<h1>Неверный пароль</h1>"
        "<p>Слишком много неудачных попыток входа. Подождите перед следующей попыткой:</p>"
        "<div class='timer' id='t'>"
    );
    html += timeBuf;
    html += F(
        "</div>"
        "<p style='font-size:12px;color:#efeee8'>Чтобы разблокировать сразу при физическом доступе, "
        "перезагрузите питание устройства. Забыли пароль — как задать новый, написано в инструкции.</p>"
        "<script>"
        "var s="
    );
    html += String(remSec);
    html += F(
        ";var el=document.getElementById('t');"
        "setInterval(function(){if(s>0){s--;var m=Math.floor(s/60),r=s%60;"
        "el.textContent=(m<10?'0':'')+m+':'+(r<10?'0':'')+r;}else{location.reload();}},1000);"
        "</script></div></body></html>"
    );

    server.send(429, "text/html; charset=utf-8", html);
}

} // namespace

namespace DeviceAuth {

String getDevicePasscode() {
    String stored;
    if (Storage::loadApPasscode(stored)) {
        return stored;
    }

    static const char kAlphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    uint8_t rnd[8];
    esp_fill_random(rnd, sizeof(rnd));

    char buf[16] = "LF-";
    for (size_t i = 0; i < sizeof(rnd); ++i) {
        buf[3 + i] = kAlphabet[rnd[i] % (sizeof(kAlphabet) - 1)];
    }
    buf[3 + sizeof(rnd)] = '\0';

    String generated(buf);
    Storage::saveApPasscode(generated);
    return generated;
}

const String& getCsrfToken() {
    static String token;
    if (token.length() == 0) {
        uint8_t rnd[16];
        esp_fill_random(rnd, sizeof(rnd));
        char hex[33];
        for (size_t i = 0; i < sizeof(rnd); ++i) {
            snprintf(hex + i * 2, 3, "%02x", rnd[i]);
        }
        hex[32] = '\0';
        token = String(hex);
    }
    return token;
}

bool isCsrfValid(WebServer& server) {
    const String& expected = getCsrfToken();
    String provided = server.header("X-CSRF-Token");
    if (provided.length() == 0 && server.hasArg("csrf_token")) {
        provided = server.arg("csrf_token");
    }
    if (provided.length() != expected.length()) {
        return false;
    }
    uint8_t diff = 0;
    for (size_t i = 0; i < expected.length(); ++i) {
        diff |= static_cast<uint8_t>(provided[i] ^ expected[i]);
    }
    return diff == 0;
}

bool verifyCsrf(WebServer& server) {
    if (isCsrfValid(server)) {
        return true;
    }
    server.sendHeader("Cache-Control", "no-store");
    server.send(403, "text/plain; charset=utf-8", "Неверный или отсутствующий CSRF-токен. Обновите страницу.");
    return false;
}

bool isAdminPasswordLongEnough(const String& password) {
    return utf8CodepointCount(password) >= 8;
}

bool setAdminPassword(const String& password) {
    if (!isAdminPasswordLongEnough(password)) return false;
    return Storage::saveAdminHash(digestHash(password));
}

void migrateAdminPassword() {
    String plain;
    if (Storage::loadAdminPass(plain)) {
        Storage::saveAdminHash(digestHash(plain));
    }
}

uint32_t getLockoutRemainingSeconds(WebServer& server) {
    return (remainingMs(clientIp(server)) + 999UL) / 1000UL;
}

bool isAuthenticated(WebServer& server) {
    lastNonceStale = false;
    const uint32_t ip = clientIp(server);
    if (remainingMs(ip) > 0) {
        return false;
    }

    const String header = server.header("Authorization");
    // Пустой запрос и вход открытым паролем (Basic) не считаются попыткой подбора.
    if (header.length() < 7 || !header.substring(0, 7).equalsIgnoreCase("Digest ")) {
        return false;
    }
    if (!isPasswordRight(server, header)) {
        registerFailure(ip);
        return false;
    }
    if (!useNonce(server, digestParam(header, "nonce"), digestParam(header, "nc"))) {
        lastNonceStale = true; // пароль верный, браузер повторит запрос сам
        return false;
    }
    registerSuccess(ip);
    lastSuccessMs = millis();
    return true;
}

uint32_t lastAuthMs() {
    return lastSuccessMs;
}

void sendAuthChallenge(WebServer& server) {
    if (getLockoutRemainingSeconds(server) > 0) {
        sendLockoutResponse(server);
        return;
    }

    String challenge = String("Digest realm=\"") + kRealm + "\", qop=\"auth\", nonce=\"" + makeNonce()
                       + "\", opaque=\"" + opaqueValue() + "\"";
    if (lastNonceStale) challenge += ", stale=true";
    server.sendHeader("WWW-Authenticate", challenge);
    server.send(401, "text/plain; charset=utf-8", "Требуется авторизация");
}

bool requireAuth(WebServer& server) {
    if (isAuthenticated(server)) {
        return true;
    }

    sendAuthChallenge(server);
    return false;
}

} // namespace DeviceAuth
