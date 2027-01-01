#pragma once

#include <stdint.h>

namespace BatteryMonitor {

enum class State : uint8_t {
    Unavailable = 0, // батарея не подключена / шум на пине
    Charging,        // напряжение растёт (подключён USB-C / идёт зарядка)
    Full,            // >= 4.10 В стабильно (USB-C или 100% заряд)
    Discharging,     // нормальная работа от Li-Po 503450
    Low,             // <= 15% (<= 3.66 В)
    Critical         // <= 5%  (<= 3.54 В)
};

struct Status {
    bool available = false;
    uint16_t millivolts = 0;
    uint8_t percent = 0;
    uint16_t estMinutes = 0; // примерный остаток работы для 1000mAh 503450 (~90 мА Wi-Fi)
    State state = State::Unavailable;
    bool charging = false;
    bool low = false;
    bool critical = false;
};

// Точная оценка заряда Li-Po 3.7V 1000mAh 503450 под нагрузкой Wi-Fi (~90 мА):
// trimmed mean (16 замеров), EMA, детектор подключения USB/зарядки и гистерезис разряда.
Status read(bool forceFresh = false);

// Режим выбирается сам: 0 = кабель, всегда на связи; 1 = сон, экран раз в день;
// 2 = заряда мало, экран раз в неделю. wasMax не даёт режимам мигать на границе.
constexpr uint16_t kUsbMv = 4120;     // >= 4.12 В считаем, что подключён USB-C
constexpr uint8_t  kSaveBelow = 30;   // ниже этого заряда экономим сильнее
constexpr uint8_t  kRecoverAt = 40;   // и возвращаемся, только когда снова столько

inline uint8_t autoMode(const Status& s, bool wasMax) {
    if (!s.available || s.millivolts >= kUsbMv) return 0;
    return s.percent < (wasMax ? kRecoverAt : kSaveBelow) ? 2 : 1;
}

// Около 10%: экран просит зарядить. Подключение кабеля видно по росту напряжения:
// у разряженного аккумулятора до порога USB (kUsbMv) оно доходит не сразу.
constexpr uint16_t kEmptyMv = 3620;
constexpr uint16_t kPlugRiseMv = 80;

// Быстрый замер напряжения (мВ) при пробуждении из Эко-сна (~16 мс, без Wi-Fi).
uint16_t quickReadMv();

const char* stateCode(State s);
const char* stateLabel(State s);

} // namespace BatteryMonitor
