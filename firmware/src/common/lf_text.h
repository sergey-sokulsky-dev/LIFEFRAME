#pragma once
// Вывод UTF-8 текста (латиница + кириллица) шрифтами lf_fonts.h на любой Adafruit_GFX.
#include <Adafruit_GFX.h>
#include "lf_fonts.h"

namespace LfText {

inline uint16_t nextCode(const char*& p) {
    const uint8_t a = static_cast<uint8_t>(*p++);
    if (a < 0x80) return a;
    if ((a & 0xC0) == 0x80 || a >= 0xF8) return '?';
    const int extra = (a & 0xE0) == 0xC0 ? 1 : ((a & 0xF0) == 0xE0 ? 2 : 3);
    uint32_t code = a & (0x3F >> extra);
    for (int i = 0; i < extra; ++i) {
        const uint8_t b = static_cast<uint8_t>(*p);
        if ((b & 0xC0) != 0x80) return '?';
        ++p;
        code = (code << 6) | (b & 0x3F);
    }
    return code > 0xFFFF ? '?' : static_cast<uint16_t>(code);
}

// Двоичный поиск; неизвестный символ заменяется на '?'.
inline const LfFonts::Glyph* find(const LfFonts::Font& f, uint16_t code) {
    int lo = 0, hi = f.count - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const uint16_t c = f.glyphs[mid].code;
        if (c == code) return &f.glyphs[mid];
        if (c < code) lo = mid + 1; else hi = mid - 1;
    }
    return code == '?' ? nullptr : find(f, '?');
}

inline int width(const LfFonts::Font& f, const char* text) {
    int w = 0;
    while (*text) {
        if (const LfFonts::Glyph* g = find(f, nextCode(text))) w += g->adv;
    }
    return w;
}

// x, baseline — левая точка базовой линии. Возвращает ширину строки.
inline int draw(Adafruit_GFX& gfx, const LfFonts::Font& f, int x, int baseline,
                const char* text, uint16_t color) {
    const int start = x;
    while (*text) {
        const LfFonts::Glyph* g = find(f, nextCode(text));
        if (!g) continue;
        const uint8_t* bits = f.bits + g->offset;
        int bit = 0;
        for (int row = 0; row < g->h; ++row) {
            for (int col = 0; col < g->w; ++col, ++bit) {
                if (bits[bit >> 3] & (0x80 >> (bit & 7))) {
                    gfx.drawPixel(x + g->dx + col, baseline + g->dy + row, color);
                }
            }
        }
        x += g->adv;
    }
    return x - start;
}

inline void drawRight(Adafruit_GFX& gfx, const LfFonts::Font& f, int right, int baseline,
                      const char* text, uint16_t color) {
    draw(gfx, f, right - width(f, text), baseline, text, color);
}

inline void drawCenter(Adafruit_GFX& gfx, const LfFonts::Font& f, int center, int baseline,
                       const char* text, uint16_t color) {
    draw(gfx, f, center - width(f, text) / 2, baseline, text, color);
}

} // namespace LfText
