#include "epd75b.h"

#include <Arduino.h>
#include <SPI.h>
#include <string.h>

#include "board_pins.h"

/*
 * Порядок команд контроллера взят из примера epd7in5b_V2 компании Waveshare:
 * https://github.com/waveshareteam/e-Paper
 *
 * Copyright (C) Waveshare
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

namespace {
const SPISettings kSpi(4000000, MSBFIRST, SPI_MODE0);
constexpr uint32_t kBusyTimeoutMs = 40000; // трёхцветная перерисовка идёт 15–20 с
} // namespace

uint8_t Epd75b::plane_[Epd75b::PLANE_BYTES];

Epd75b::Epd75b() : Adafruit_GFX(PANEL_W, PANEL_H) {}

void Epd75b::begin() {
    pinMode(BoardPins::EPD_CS, OUTPUT);
    pinMode(BoardPins::EPD_DC, OUTPUT);
    pinMode(BoardPins::EPD_RST, OUTPUT);
    pinMode(BoardPins::EPD_BUSY, INPUT);
    digitalWrite(BoardPins::EPD_CS, HIGH);
    digitalWrite(BoardPins::EPD_RST, HIGH);
    SPI.begin(BoardPins::EPD_CLK, -1, BoardPins::EPD_MOSI, BoardPins::EPD_CS);
}

// Бит в текущем слое. Чёрный слой: 1 — белое. Красный слой: 1 — красное.
bool Epd75b::bitFor(uint16_t color) const {
    return redPass_ ? color == RED : color != BLACK;
}

void Epd75b::drawPixel(int16_t x, int16_t y, uint16_t color) {
    if (x < 0 || y < 0 || x >= width() || y >= height()) return;
    int16_t px = x, py = y;
    switch (getRotation()) {
        case 1: px = PANEL_W - 1 - y; py = x; break;
        case 2: px = PANEL_W - 1 - x; py = PANEL_H - 1 - y; break;
        case 3: px = y; py = PANEL_H - 1 - x; break;
        default: break;
    }
    uint8_t& byte = plane_[static_cast<size_t>(py) * (PANEL_W / 8) + px / 8];
    const uint8_t mask = 0x80 >> (px & 7);
    if (bitFor(color)) byte |= mask;
    else byte &= ~mask;
}

void Epd75b::fillScreen(uint16_t color) {
    memset(plane_, bitFor(color) ? 0xFF : 0x00, PLANE_BYTES);
}

void Epd75b::firstPage() {
    redPass_ = false;
    fillScreen(WHITE);
}

bool Epd75b::nextPage() {
    if (!awake_) wake();
    command(redPass_ ? 0x13 : 0x10);
    data(plane_, PLANE_BYTES);
    if (!redPass_) {
        redPass_ = true;
        fillScreen(WHITE);
        return true;
    }
    redPass_ = false;
    command(0x12); // перерисовать
    delay(100);
    waitIdle();
    return false;
}

void Epd75b::wake() {
    timedOut_ = false;
    digitalWrite(BoardPins::EPD_RST, HIGH);
    delay(200);
    digitalWrite(BoardPins::EPD_RST, LOW);
    delay(2);
    digitalWrite(BoardPins::EPD_RST, HIGH);
    delay(200);

    command(0x01); data(0x07); data(0x07); data(0x3F); data(0x3F); // питание
    command(0x04);                                                 // включить
    delay(100);
    waitIdle();
    command(0x00); data(0x0F);                                     // трёхцветный режим
    command(0x61); data(0x03); data(0x20); data(0x01); data(0xE0); // 800x480
    command(0x15); data(0x00);
    command(0x50); data(0x11); data(0x07);                         // края и цвета
    command(0x60); data(0x22);
    command(0x65); data(0x00); data(0x00); data(0x00); data(0x00);
    awake_ = true;
}

void Epd75b::hibernate() {
    if (!awake_) return;
    command(0x02); // выключить питание панели
    waitIdle();
    command(0x07); // глубокий сон, разбудит только сброс
    data(0xA5);
    awake_ = false;
}

void Epd75b::command(uint8_t value) {
    SPI.beginTransaction(kSpi);
    digitalWrite(BoardPins::EPD_DC, LOW);
    digitalWrite(BoardPins::EPD_CS, LOW);
    SPI.transfer(value);
    digitalWrite(BoardPins::EPD_CS, HIGH);
    digitalWrite(BoardPins::EPD_DC, HIGH);
    SPI.endTransaction();
}

void Epd75b::data(uint8_t value) {
    data(&value, 1);
}

void Epd75b::data(const uint8_t* values, size_t count) {
    SPI.beginTransaction(kSpi);
    digitalWrite(BoardPins::EPD_CS, LOW);
    SPI.writeBytes(values, count);
    digitalWrite(BoardPins::EPD_CS, HIGH);
    SPI.endTransaction();
}

// BUSY в нуле — панель занята.
void Epd75b::waitIdle() {
    if (timedOut_) return;
    const uint32_t start = millis();
    do {
        command(0x71);
        delay(10);
        if (millis() - start > kBusyTimeoutMs) {
            timedOut_ = true;
            Serial.println("[EPD] panel does not respond");
            return;
        }
    } while (digitalRead(BoardPins::EPD_BUSY) == LOW);
}
