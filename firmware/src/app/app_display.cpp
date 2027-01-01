#include "app_display.h"

#include <Arduino.h>

#include "app_config.h"
#include "common/epd75b.h"
#include "common/lf_text.h"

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

// Сверху прожитое, снизу эта неделя: клетка это неделя, квадрат это день.
void drawScreen(const Calendar::LifeStats& stats, const Storage::LifeConfig& cfg,
                const BatteryMonitor::Status& battery, uint16_t bg, uint16_t fg) {
    const uint16_t accent = Epd75b::RED;
    const bool week = cfg.powerMode != 2; // экран меняется раз в неделю: дни устарели бы
    const int top = 20;
    const int bottom = week ? 682 : 772;

    // Клетки идут подряд и занимают всё место: чем больше прожито, тем они мельче.
    const int count = (stats.weeksLived < 18000 ? stats.weeksLived : 18000) + 1;
    int pitch = 32, gap = 0, cols = 0, rows = 0;
    for (;; --pitch) {
        gap = (pitch * 28 + 50) / 100;
        if (gap < 2) gap = 2;
        cols = 448 / pitch;
        rows = (count + cols - 1) / cols;
        if (pitch <= 4 || rows * pitch - gap <= bottom - top) break;
    }
    const int cell = pitch - gap;
    const int gridX = (480 - (cols * pitch - gap)) / 2;
    const int gridY = top + (bottom - top - (rows * pitch - gap)) / 2;

    for (int i = 0; i < count - 1; ++i) {
        epd.fillRect(gridX + (i % cols) * pitch, gridY + (i / cols) * pitch, cell, cell, fg);
    }
    // Текущая неделя красная. Мелкую клетку увеличиваем, чтобы она не терялась.
    const int x = gridX + ((count - 1) % cols) * pitch;
    const int y = gridY + ((count - 1) / cols) * pitch;
    if (cell >= 11) {
        epd.fillRect(x, y, cell, cell, accent);
    } else {
        const int mx = x + cell / 2, my = y + cell / 2;
        epd.fillRect(mx - 7, my - 7, 15, 15, bg);
        epd.fillRect(mx - 6, my - 6, 13, 13, accent);
    }

    if (week) {
        const int today = stats.weekDay;
        for (int i = 0; i < 7; ++i) {
            const int x = 33 + i * 60;
            if (i < today) {
                epd.fillRect(x, 716, 53, 53, fg);
            } else if (i == today) {
                epd.fillRect(x, 716, 53, 53, accent);
            } else {
                for (int t = 0; t < 3; ++t) epd.drawRect(x + t, 716 + t, 53 - 2 * t, 53 - 2 * t, fg);
            }
        }
    }

    // Заряд появляется только тогда, когда его пора подключить.
    if (battery.available && battery.low) {
        char buf[40];
        snprintf(buf, sizeof(buf), "АКБ %u%% %s", battery.percent, battery.critical ? "!!" : "!");
        LfText::drawCenter(epd, LfFonts::Small, 240, 793, buf, accent);
    }
}

} // namespace

namespace AppDisplay {

void init() {
    ensureInit();
}


// Копии этого макета на JavaScript: app_web.cpp, tools/poster.js и site/poster.js.
void drawCalendar(const Calendar::LifeStats& stats, const Storage::LifeConfig& cfg,
                  const BatteryMonitor::Status& battery) {
    ensureInit();
    const uint16_t bg = cfg.darkTheme ? Epd75b::BLACK : Epd75b::WHITE;
    const uint16_t fg = cfg.darkTheme ? Epd75b::WHITE : Epd75b::BLACK;

    epd.firstPage();
    do {
        epd.fillScreen(bg);
        drawScreen(stats, cfg, battery, bg, fg);
    } while (epd.nextPage());
    epd.hibernate();
}

void drawLowBattery() {
    ensureInit();

    epd.firstPage();
    do {
        epd.fillScreen(Epd75b::WHITE);
        // Крупная батарейка: контур, носик и красный остаток заряда.
        epd.fillRect(190, 130, 100, 30, Epd75b::BLACK);
        epd.fillRect(120, 160, 240, 420, Epd75b::BLACK);
        epd.fillRect(138, 178, 204, 384, Epd75b::WHITE);
        epd.fillRect(156, 496, 168, 48, Epd75b::RED);

        LfText::drawCenter(epd, LfFonts::Big, 240, 670, "Зарядите", Epd75b::BLACK);
        LfText::drawCenter(epd, LfFonts::Med, 240, 720, "Подключите кабель USB-C.", Epd75b::BLACK);
        LfText::drawCenter(epd, LfFonts::Small, 240, 766, "Прожитое никуда не делось.", Epd75b::BLACK);
    } while (epd.nextPage());
    epd.hibernate();
}

void drawError(const char* title, const char* details) {
    ensureInit();

    epd.firstPage();
    do {
        epd.fillScreen(Epd75b::WHITE);
        epd.fillRect(0, 0, 480, 190, Epd75b::RED);
        LfText::draw(epd, LfFonts::Hero, 32, 96, AppConfig::APP_NAME, Epd75b::WHITE);
        LfText::draw(epd, LfFonts::Med, 32, 140, "сетка жизни", Epd75b::WHITE);

        // Фирменная строка клеток
        for (int i = 0; i < 26; ++i) {
            const int x = 32 + i * 16;
            if (i < 9) epd.fillRect(x, 214, 12, 12, Epd75b::BLACK);
            else if (i == 9) epd.fillRect(x, 214, 12, 12, Epd75b::RED);
            else epd.drawRect(x, 214, 12, 12, Epd75b::BLACK);
        }

        LfText::draw(epd, LfFonts::Big, 32, 310, title, Epd75b::BLACK);
        const LfFonts::Font& df = (LfText::width(LfFonts::Med, details) <= 416) ? LfFonts::Med : LfFonts::Small;
        LfText::draw(epd, df, 32, 358, details, Epd75b::BLACK);
        LfText::draw(epd, LfFonts::Med, 32, 394, "Повторим попытку автоматически.", Epd75b::BLACK);

        epd.drawLine(32, 726, 448, 726, Epd75b::BLACK);
        LfText::draw(epd, LfFonts::Small, 32, 758, "Сменили Wi-Fi? Выключите и включите питание", Epd75b::BLACK);
    } while (epd.nextPage());

    epd.hibernate();
}

} // namespace AppDisplay
