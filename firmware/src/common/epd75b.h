#pragma once
// Свой драйвер экрана Waveshare 7.5" e-Paper (B): 800x480, чёрный / белый / красный, UC8179.
// Рисование берёт из Adafruit_GFX. Порядок команд — по примеру Waveshare (см. epd75b.cpp).
#include <Adafruit_GFX.h>

class Epd75b : public Adafruit_GFX {
public:
    static constexpr uint16_t BLACK = 0x0000;
    static constexpr uint16_t WHITE = 0xFFFF;
    static constexpr uint16_t RED = 0xF800;

    Epd75b();

    // Выводы и SPI. Вызывается один раз.
    void begin();

    // Цикл рисования: firstPage(); do { ... } while (nextPage());
    // Тело выполняется дважды: сначала для чёрного слоя, потом для красного.
    // Поэтому в памяти лежит только один слой (48 КБ). Рисовать нужно одно и то же.
    void firstPage();
    bool nextPage();

    // Выключает питание панели и усыпляет контроллер.
    void hibernate();

    void drawPixel(int16_t x, int16_t y, uint16_t color) override;
    void fillScreen(uint16_t color) override;

private:
    static constexpr int16_t PANEL_W = 800;
    static constexpr int16_t PANEL_H = 480;
    static constexpr size_t PLANE_BYTES = PANEL_W / 8 * PANEL_H;

    bool bitFor(uint16_t color) const;
    void wake();
    void command(uint8_t value);
    void data(uint8_t value);
    void data(const uint8_t* values, size_t count);
    void waitIdle();

    static uint8_t plane_[PLANE_BYTES];
    bool redPass_ = false;
    bool awake_ = false;
    bool timedOut_ = false; // панель не отвечает: не ждать её на каждой команде
};
