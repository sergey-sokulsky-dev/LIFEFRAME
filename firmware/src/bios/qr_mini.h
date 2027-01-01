#pragma once

#include <stdint.h>
#include <string.h>

// Минимальный автономный генератор QR-кода (Версия 3, 29x29 модулей, Byte mode, ECC-L).
// Вмещает до 53 байт (строка "WIFI:T:WPA;S:LIFEFRAME-Setup;P:LF-XXXXXXXX;;" = 44 байта).
namespace QrMini {

constexpr int SIZE = 29;

namespace detail {

inline uint8_t gfMul(uint8_t x, uint8_t y) {
    uint8_t r = 0;
    for (int i = 0; i < 8; ++i) {
        if (y & 1) r ^= x;
        bool hi = (x & 0x80) != 0;
        x <<= 1;
        if (hi) x ^= 0x1D; // примитивный полином 0x11D
        y >>= 1;
    }
    return r;
}

inline void rsComputeRemainder(const uint8_t* data, int dataLen, uint8_t* ecc, int eccLen) {
    if (eccLen < 1 || eccLen > 15) return;
    // Полином-генератор для 15 ECC байт вычисляется динамически
    uint8_t gen[16] = {0};
    gen[0] = 1;
    uint8_t root = 1;
    for (int i = 0; i < eccLen; ++i) {
        for (int j = eccLen; j > 0; --j) {
            gen[j] = gen[j - 1] ^ gfMul(gen[j], root);
        }
        gen[0] = gfMul(gen[0], root);
        root = gfMul(root, 2);
    }
    // gen[0..eccLen] хранит коэффициенты от младшего к старшему; переворачиваем логику при делении
    memset(ecc, 0, static_cast<size_t>(eccLen));
    for (int i = 0; i < dataLen; ++i) {
        uint8_t factor = data[i] ^ ecc[0];
        memmove(ecc, ecc + 1, static_cast<size_t>(eccLen - 1));
        ecc[eccLen - 1] = 0;
        for (int j = 0; j < eccLen; ++j) {
            ecc[j] ^= gfMul(gen[eccLen - 1 - j], factor);
        }
    }
}

inline void setModule(uint8_t grid[SIZE][SIZE], uint8_t isFunc[SIZE][SIZE], int x, int y, bool dark, bool func) {
    if (x < 0 || x >= SIZE || y < 0 || y >= SIZE) return;
    grid[y][x] = dark ? 1 : 0;
    if (func) isFunc[y][x] = 1;
}

inline void drawFinder(uint8_t grid[SIZE][SIZE], uint8_t isFunc[SIZE][SIZE], int ox, int oy) {
    for (int dy = -1; dy <= 7; ++dy) {
        for (int dx = -1; dx <= 7; ++dx) {
            int x = ox + dx, y = oy + dy;
            if (x < 0 || x >= SIZE || y < 0 || y >= SIZE) continue;
            bool dark = (dx >= 0 && dx <= 6 && dy >= 0 && dy <= 6) &&
                        (dx == 0 || dx == 6 || dy == 0 || dy == 6 || (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4));
            setModule(grid, isFunc, x, y, dark, true);
        }
    }
}

inline void drawAlignment(uint8_t grid[SIZE][SIZE], uint8_t isFunc[SIZE][SIZE], int cx, int cy) {
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            int dist = (dx < 0 ? -dx : dx);
            int dyAbs = (dy < 0 ? -dy : dy);
            if (dyAbs > dist) dist = dyAbs;
            setModule(grid, isFunc, cx + dx, cy + dy, dist != 1, true);
        }
    }
}

inline void drawFormatBits(uint8_t grid[SIZE][SIZE], uint8_t isFunc[SIZE][SIZE], int mask) {
    // ECC Level L = 01 (2 бита) + mask (3 бита)
    int data = (1 << 3) | (mask & 7);
    int rem = data;
    for (int i = 0; i < 10; ++i) {
        rem = (rem << 1) ^ (((rem >> 9) & 1) * 0x537);
    }
    int bits = ((data << 10) | rem) ^ 0x5412;

    for (int i = 0; i <= 5; ++i) setModule(grid, isFunc, 8, i, ((bits >> i) & 1) != 0, true);
    setModule(grid, isFunc, 8, 7, ((bits >> 6) & 1) != 0, true);
    setModule(grid, isFunc, 8, 8, ((bits >> 7) & 1) != 0, true);
    setModule(grid, isFunc, 7, 8, ((bits >> 8) & 1) != 0, true);
    for (int i = 9; i < 15; ++i) setModule(grid, isFunc, 14 - i, 8, ((bits >> i) & 1) != 0, true);

    for (int i = 0; i < 8; ++i) setModule(grid, isFunc, SIZE - 1 - i, 8, ((bits >> i) & 1) != 0, true);
    for (int i = 8; i < 15; ++i) setModule(grid, isFunc, 8, SIZE - 15 + i, ((bits >> i) & 1) != 0, true);
    setModule(grid, isFunc, 8, SIZE - 8, true, true); // Dark module
}

} // namespace detail

// Генерирует матрицу QR Version 3 (29x29). Возвращает false, если строка длиннее 53 байт.
inline bool encode(const char* text, uint8_t outModules[SIZE][SIZE]) {
    if (!text) return false;
    const int len = static_cast<int>(strlen(text));
    if (len > 53) return false;

    // 1. Формируем 55 байт данных (440 бит) в Byte mode
    uint8_t data[55] = {0};
    int bitPos = 0;
    auto pushBits = [&](uint32_t val, int nBits) {
        for (int i = nBits - 1; i >= 0; --i) {
            if ((val >> i) & 1U) {
                data[bitPos >> 3] |= static_cast<uint8_t>(1U << (7 - (bitPos & 7)));
            }
            ++bitPos;
        }
    };
    pushBits(0b0100, 4); // Byte mode
    pushBits(static_cast<uint32_t>(len), 8);
    for (int i = 0; i < len; ++i) {
        pushBits(static_cast<uint8_t>(text[i]), 8);
    }
    // Terminator (до 4 нулей) и выравнивание до байта
    int remBits = 55 * 8 - bitPos;
    if (remBits > 4) remBits = 4;
    pushBits(0, remBits);
    while (bitPos & 7) ++bitPos;
    // Паддинг 0xEC, 0x11
    int byteIdx = bitPos >> 3;
    for (int pad = 0; byteIdx < 55; ++byteIdx, ++pad) {
        data[byteIdx] = (pad & 1) ? 0x11 : 0xEC;
    }

    // 2. Вычисляем 15 байт Reed-Solomon ECC
    uint8_t ecc[15] = {0};
    detail::rsComputeRemainder(data, 55, ecc, 15);

    uint8_t codewords[70];
    memcpy(codewords, data, 55);
    memcpy(codewords + 55, ecc, 15);

    // 3. Рисуем функциональные паттерны
    uint8_t isFunc[SIZE][SIZE] = {{0}};
    memset(outModules, 0, SIZE * SIZE);

    detail::drawFinder(outModules, isFunc, 0, 0);
    detail::drawFinder(outModules, isFunc, SIZE - 7, 0);
    detail::drawFinder(outModules, isFunc, 0, SIZE - 7);
    detail::drawAlignment(outModules, isFunc, 22, 22);

    for (int i = 8; i < SIZE - 8; ++i) {
        bool dark = (i & 1) == 0;
        detail::setModule(outModules, isFunc, i, 6, dark, true);
        detail::setModule(outModules, isFunc, 6, i, dark, true);
    }
    // Маска 0 (i + j) % 2 == 0
    constexpr int kMask = 0;
    detail::drawFormatBits(outModules, isFunc, kMask);

    // 4. Размещаем 70*8 = 560 бит (567 доступных модулей, последние 7 = 0)
    int bitIdx = 0;
    for (int right = SIZE - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vert = 0; vert < SIZE; ++vert) {
            for (int j = 0; j < 2; ++j) {
                int x = right - j;
                bool upward = ((right + 1) & 2) == 0;
                int y = upward ? (SIZE - 1 - vert) : vert;
                if (isFunc[y][x]) continue;
                bool bit = false;
                if (bitIdx < 70 * 8) {
                    bit = ((codewords[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1) != 0;
                    ++bitIdx;
                }
                if (((x + y) & 1) == 0) bit = !bit; // Маска 0
                outModules[y][x] = bit ? 1 : 0;
            }
        }
    }
    return true;
}

} // namespace QrMini
