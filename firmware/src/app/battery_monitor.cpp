#include "battery_monitor.h"

#include <Arduino.h>
#include <algorithm>

#include "board_pins.h"

namespace {

// На плате SEENGREAT ESP32-C6 делитель BAT_ADC = 1:2 (GPIO 0).
constexpr uint32_t kDividerMultiplier = 2;
// Калибровочный коэффициент в промилле (1000 = 1.000).
constexpr uint32_t kCalibrationPermille = 1000;

constexpr uint16_t kMinBatteryMv = 3000;
constexpr uint16_t kMaxBatteryMv = 4400;
constexpr uint16_t kMaxNoiseSpreadMv = 260;

// Пороги откалиброваны по реальной плате SEENGREAT + Li-Po 503450:
// на USB-C: ~4.14–4.20 В; сразу после отключения USB-C: <= 4.10 В (скачок -40..-50 мВ).
constexpr uint16_t kChargingHighMv = 4180; // явная фаза CV зарядки ETA9185
constexpr uint16_t kFullUsbMv      = 4135; // стабильно >= 4.135 В -> USB-C / Полный
constexpr uint16_t kLowMv          = 3660;
constexpr uint16_t kCriticalMv     = 3540;
constexpr int16_t  kChargeStepMv   = 8;    // мгновенный скачок вверх при втыкании USB-C
constexpr int16_t  kTrendRiseMv    = 6;    // рост за 20 с -> зарядка
constexpr int16_t  kUnplugDropMv   = -12;  // просадка при выдёргивании USB-C -> разряд

// Полезная ёмкость 503450 ~900 мАч / ~90 мА (Wi-Fi 24/7) ≈ 600 мин (10 ч) при 100%.
constexpr uint16_t kFullRuntimeMin = 600;

constexpr uint32_t kCacheTtlMs = 4000;
constexpr uint8_t  kSamples = 16;
constexpr uint8_t  kTrimEdge = 3;

struct VoltagePoint {
    uint16_t millivolts;
    uint8_t percent;
};

// 14-точечная кривая разряда 1S Li-Po 1000mAh 503450 при нагрузке ~0.09C (~90 мА).
// Откалибрована под реальное напряжение полного заряда на плате SEENGREAT (4.10 В = 100%).
constexpr VoltagePoint kCurve503450[] = {
    {3300, 0},   {3450, 2},   {3540, 5},   {3620, 10},
    {3670, 16},  {3710, 25},  {3750, 35},  {3790, 46},
    {3830, 56},  {3880, 67},  {3940, 77},  {4000, 86},
    {4050, 94},  {4100, 100}
};

uint8_t estimatePercent(uint16_t millivolts) {
    if (millivolts <= kCurve503450[0].millivolts) return 0;
    constexpr size_t kLast = sizeof(kCurve503450) / sizeof(kCurve503450[0]) - 1;
    if (millivolts >= kCurve503450[kLast].millivolts) return 100;

    for (size_t i = 1; i <= kLast; ++i) {
        if (millivolts <= kCurve503450[i].millivolts) {
            const uint32_t lowMv = kCurve503450[i - 1].millivolts;
            const uint32_t highMv = kCurve503450[i].millivolts;
            const uint32_t lowPct = kCurve503450[i - 1].percent;
            const uint32_t highPct = kCurve503450[i].percent;
            return static_cast<uint8_t>(
                lowPct + (static_cast<uint32_t>(millivolts - lowMv) * (highPct - lowPct)) / (highMv - lowMv)
            );
        }
    }
    return 100;
}

bool adcInitialized = false;
bool hasSmoothed = false;
bool chargingLatched = false;
bool unpluggedLatched = false;
uint8_t risingCount = 0;
uint32_t smoothedMv = 0;
uint16_t prevMeasuredMv = 0;
uint16_t trendRefMv = 0;
uint8_t lastReportedPct = 255;
unsigned long lastTrendAtMs = 0;
unsigned long lastReadAtMs = 0;
BatteryMonitor::Status cachedStatus{};

} // namespace

namespace BatteryMonitor {

const char* stateCode(State s) {
    switch (s) {
        case State::Charging:    return "charging";
        case State::Full:        return "full";
        case State::Discharging: return "discharging";
        case State::Low:         return "low";
        case State::Critical:    return "critical";
        default:                 return "usb";
    }
}

const char* stateLabel(State s) {
    switch (s) {
        case State::Charging:    return "зарядка";
        case State::Full:        return "заряжен (USB)";
        case State::Discharging: return "от АКБ";
        case State::Low:         return "низкий";
        case State::Critical:    return "критический";
        default:                 return "от USB-C";
    }
}

Status read(bool forceFresh) {
    const unsigned long nowMs = millis();
    if (!forceFresh && lastReadAtMs != 0 && (nowMs - lastReadAtMs) < kCacheTtlMs) {
        return cachedStatus;
    }

    if (!adcInitialized) {
        pinMode(BoardPins::BAT_ADC, INPUT);
        analogSetPinAttenuation(BoardPins::BAT_ADC, ADC_11db);
        adcInitialized = true;
    }

    uint16_t raw[kSamples];
    for (uint8_t i = 0; i < kSamples; ++i) {
        raw[i] = static_cast<uint16_t>(analogReadMilliVolts(BoardPins::BAT_ADC));
        delay(2);
    }

    std::sort(raw, raw + kSamples);
    const uint16_t spreadMv = raw[kSamples - 1] - raw[0];

    uint32_t trimmedSum = 0;
    for (uint8_t i = kTrimEdge; i < kSamples - kTrimEdge; ++i) {
        trimmedSum += raw[i];
    }
    const uint32_t rawAvgMv = trimmedSum / (kSamples - 2 * kTrimEdge);
    const uint32_t measuredMv = (rawAvgMv * kDividerMultiplier * kCalibrationPermille) / 1000UL;

    Status result{};
    if (spreadMv > kMaxNoiseSpreadMv || measuredMv < kMinBatteryMv || measuredMv > kMaxBatteryMv) {
        hasSmoothed = false;
        chargingLatched = false;
        unpluggedLatched = false;
        risingCount = 0;
        prevMeasuredMv = 0;
        trendRefMv = 0;
        lastReportedPct = 255;
        cachedStatus = result;
        lastReadAtMs = nowMs;
        return result;
    }

    const int32_t stepDelta = (prevMeasuredMv > 0)
                                  ? (static_cast<int32_t>(measuredMv) - static_cast<int32_t>(prevMeasuredMv))
                                  : 0;
    prevMeasuredMv = static_cast<uint16_t>(measuredMv);

    // При резком подключении/отключении USB реагируем сразу, иначе плавный EMA 70/30.
    if (!hasSmoothed || abs(static_cast<int32_t>(measuredMv) - static_cast<int32_t>(smoothedMv)) >= 40) {
        smoothedMv = measuredMv;
        hasSmoothed = true;
    } else {
        smoothedMv = (smoothedMv * 7UL + measuredMv * 3UL + 5UL) / 10UL;
    }

    result.available = true;
    result.millivolts = static_cast<uint16_t>(smoothedMv);

    // Детектор зарядки / отключения USB:
    // - скачок >= +8 мВ: дважды подряд (защита от случайного шума на АКБ) -> зарядка;
    // - просадка <= -12 мВ ниже kFullUsbMv -> разряд от АКБ;
    // - при >= kChargingHighMv (>= 4.18 В) всегда сбрасываем unpluggedLatched.
    if (result.millivolts >= kChargingHighMv) {
        unpluggedLatched = false;
    }
    if (stepDelta >= kChargeStepMv) {
        if (risingCount < 255) ++risingCount;
        if (risingCount >= 2 || result.millivolts >= kFullUsbMv) {
            chargingLatched = true;
            unpluggedLatched = false;
        }
    } else if (stepDelta <= kUnplugDropMv) {
        risingCount = 0;
        if (result.millivolts < kChargingHighMv) {
            chargingLatched = false;
            if (result.millivolts < kFullUsbMv) {
                unpluggedLatched = true;
            }
        }
    } else if (stepDelta < 0) {
        risingCount = 0;
    }

    if (trendRefMv == 0) {
        trendRefMv = result.millivolts;
        lastTrendAtMs = nowMs;
    } else if ((nowMs - lastTrendAtMs) >= 20000UL) {
        const int32_t trendDelta = static_cast<int32_t>(result.millivolts) - static_cast<int32_t>(trendRefMv);
        if (trendDelta >= kTrendRiseMv) {
            chargingLatched = true;
            unpluggedLatched = false;
        } else if (trendDelta <= -kTrendRiseMv) {
            chargingLatched = false;
            unpluggedLatched = true;
        }
        trendRefMv = result.millivolts;
        lastTrendAtMs = nowMs;
    }

    uint8_t pct = estimatePercent(result.millivolts);

    // Классификация состояния
    if (!unpluggedLatched && (result.millivolts >= kChargingHighMv || (chargingLatched && result.millivolts >= 3650))) {
        result.state = (result.millivolts >= kFullUsbMv && stepDelta <= 0 && !chargingLatched)
                           ? State::Full
                           : State::Charging;
        result.charging = (result.state == State::Charging);
    } else if (!unpluggedLatched && result.millivolts >= kFullUsbMv) {
        result.state = State::Full;
    } else if (result.millivolts <= kCriticalMv || pct <= 5) {
        result.state = State::Critical;
        result.low = true;
        result.critical = true;
    } else if (result.millivolts <= kLowMv || pct <= 15) {
        result.state = State::Low;
        result.low = true;
    } else {
        result.state = State::Discharging;
    }

    // Гистерезис разряда: при работе от АКБ процент не «отпрыгивает» вверх на 1-2% из-за шума.
    if (lastReportedPct <= 100 && !result.charging && result.state != State::Full) {
        if (pct > lastReportedPct && pct <= lastReportedPct + 2) {
            pct = lastReportedPct;
        }
    }
    lastReportedPct = pct;

    result.percent = pct;
    result.estMinutes = static_cast<uint16_t>((static_cast<uint32_t>(pct) * kFullRuntimeMin) / 100UL);

    cachedStatus = result;
    lastReadAtMs = nowMs;
    return result;
}

uint16_t quickReadMv() {
    pinMode(BoardPins::BAT_ADC, INPUT);
    analogSetPinAttenuation(BoardPins::BAT_ADC, ADC_11db);

    constexpr uint8_t kQuickN = 8;
    uint16_t raw[kQuickN];
    for (uint8_t i = 0; i < kQuickN; ++i) {
        raw[i] = static_cast<uint16_t>(analogReadMilliVolts(BoardPins::BAT_ADC));
        delay(1);
    }
    std::sort(raw, raw + kQuickN);
    const uint16_t spreadMv = raw[kQuickN - 1] - raw[0];
    if (spreadMv > kMaxNoiseSpreadMv) {
        return 0;
    }
    uint32_t sum = 0;
    for (uint8_t i = 2; i < kQuickN - 2; ++i) {
        sum += raw[i];
    }
    const uint32_t avgMv = sum / (kQuickN - 4);
    const uint32_t mv = (avgMv * kDividerMultiplier * kCalibrationPermille) / 1000UL;
    if (mv < kMinBatteryMv || mv > kMaxBatteryMv) {
        return 0;
    }
    return static_cast<uint16_t>(mv);
}

} // namespace BatteryMonitor
