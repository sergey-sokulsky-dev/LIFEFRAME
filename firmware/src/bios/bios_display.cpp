#include "bios_display.h"

#include <Arduino.h>

#include "app_config.h"
#include "common/epd75b.h"
#include "common/device_auth.h"
#include "common/lf_text.h"
#include "common/storage.h"
#include "qr_mini.h"

namespace {

Epd75b epd; // свой драйвер: common/epd75b.h

bool epdInitialized = false;

void ensureInit() {
    if (!epdInitialized) {
        epd.begin();
        epd.setRotation(3); // Портрет: 480x800
        epdInitialized = true;
    }
}

void text(const LfFonts::Font& font, int x, int y, const char* value, uint16_t color = Epd75b::BLACK) {
    LfText::draw(epd, font, x, y, value, color);
}

// Красная шапка и фирменная строка клеток: общая для всех экранов BIOS.
void drawHeader(const char* status) {
    epd.fillRect(0, 0, 480, 150, Epd75b::RED);
    text(LfFonts::Hero, 32, 78, AppConfig::APP_NAME, Epd75b::WHITE);
    text(LfFonts::Med, 32, 122, status, Epd75b::WHITE);
    char ver[24];
    snprintf(ver, sizeof(ver), "BIOS %s", AppConfig::BIOS_VERSION_STR);
    LfText::drawRight(epd, LfFonts::Small, 448, 122, ver, Epd75b::WHITE);
    for (int i = 0; i < 26; ++i) {
        const int x = 32 + i * 16;
        if (i < 9) epd.fillRect(x, 168, 12, 12, Epd75b::BLACK);
        else if (i == 9) epd.fillRect(x, 168, 12, 12, Epd75b::RED);
        else epd.drawRect(x, 168, 12, 12, Epd75b::BLACK);
    }
}

// Номер шага в чёрном круге и подпись.
void drawStep(int number, int y, const char* label) {
    epd.fillCircle(48, y - 7, 16, Epd75b::BLACK);
    char n[4];
    snprintf(n, sizeof(n), "%d", number);
    LfText::drawCenter(epd, LfFonts::Med, 48, y, n, Epd75b::WHITE);
    text(LfFonts::Med, 76, y, label);
}

void drawFooter(const char* value) {
    epd.drawLine(32, 730, 448, 730, Epd75b::BLACK);
    text(LfFonts::Small, 32, 762, value);
}

} // namespace

namespace BiosDisplay {

void init() {
    ensureInit();
}

void showSetupMode(const char* apSsid, const char* apPass, const char* apIp, const char* note) {
    ensureInit();

    char ipBuf[48];
    snprintf(ipBuf, sizeof(ipBuf), "http://%s", apIp);

    char qrPayload[64];
    snprintf(qrPayload, sizeof(qrPayload), "WIFI:T:WPA;S:%s;P:%s;;", apSsid, apPass);
    uint8_t qr[QrMini::SIZE][QrMini::SIZE];
    const bool hasQr = QrMini::encode(qrPayload, qr);

    epd.firstPage();
    do {
        epd.fillScreen(Epd75b::WHITE);
        drawHeader("Настройка Wi-Fi");

        drawStep(1, 228, "Подключите телефон к сети");
        epd.drawRoundRect(32, 248, 416, 118, 10, Epd75b::BLACK);
        text(LfFonts::Big, 52, 296, apSsid);
        text(LfFonts::Small, 52, 340, "пароль");
        text(LfFonts::Big, 120, 344, apPass, Epd75b::RED);

        if (hasQr) {
            constexpr int16_t kScale = 6;
            constexpr int16_t kSide = QrMini::SIZE * kScale;
            constexpr int16_t kX = (480 - kSide) / 2;
            constexpr int16_t kY = 396;
            for (int y = 0; y < QrMini::SIZE; ++y) {
                for (int x = 0; x < QrMini::SIZE; ++x) {
                    if (qr[y][x]) epd.fillRect(kX + x * kScale, kY + y * kScale, kScale, kScale, Epd75b::BLACK);
                }
            }
            LfText::drawCenter(epd, LfFonts::Small, 240, kY + kSide + 24, "или наведите камеру на код", Epd75b::BLACK);
        }

        drawStep(2, 638, "Откройте в браузере");
        text(LfFonts::Big, 76, 682, ipBuf, Epd75b::RED);

        if (note != nullptr && note[0] != '\0') text(LfFonts::Small, 32, 718, note, Epd75b::RED);

        drawFooter("Там выберите домашний Wi-Fi и придумайте пароль");
    } while (epd.nextPage());

    epd.hibernate();
}

void showConnected(const char* ssid, const char* ip) {
    ensureInit();

    char ipBuf[48];
    snprintf(ipBuf, sizeof(ipBuf), "или http://%s", ip);
    char loginBuf[64];
    snprintf(loginBuf, sizeof(loginBuf), "Логин %s и ваш пароль", DeviceAuth::ADMIN_USER);

    epd.firstPage();
    do {
        epd.fillScreen(Epd75b::WHITE);
        drawHeader("Wi-Fi подключён");

        text(LfFonts::Small, 32, 232, "домашняя сеть");
        text(LfFonts::Big, 32, 272, ssid);

        drawStep(1, 360, "Откройте в браузере");
        epd.fillRoundRect(32, 382, 416, 124, 10, Epd75b::BLACK);
        const String host = Storage::loadHostname() + ".local";
        text(LfFonts::Big, 52, 436, host.c_str(), Epd75b::WHITE);
        text(LfFonts::Med, 52, 480, ipBuf, Epd75b::WHITE);

        drawStep(2, 570, "Войдите");
        text(LfFonts::Med, 76, 606, loginBuf);

        drawStep(3, 670, "Дальше всё само");

        drawFooter("Сетка жизни появится после установки");
    } while (epd.nextPage());

    epd.hibernate();
}

} // namespace BiosDisplay
