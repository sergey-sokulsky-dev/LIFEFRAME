#pragma once
// Где сейчас солнце: от заката до восхода экран тёмный. Формулы NOAA, точность около минуты.
#include <math.h>
#include <time.h>

namespace Sun {

inline bool isBelowHorizon(time_t utc, float latitude, float longitude) {
    struct tm t{};
    gmtime_r(&utc, &t);
    constexpr double kRad = 3.14159265358979323846 / 180.0;
    const double minutes = t.tm_hour * 60 + t.tm_min + t.tm_sec / 60.0;
    const double g = 360.0 * kRad / 365.0 * (t.tm_yday + (minutes / 60.0 - 12.0) / 24.0);
    const double equationOfTime = 229.18 * (0.000075 + 0.001868 * cos(g) - 0.032077 * sin(g)
        - 0.014615 * cos(2 * g) - 0.040849 * sin(2 * g));
    const double declination = 0.006918 - 0.399912 * cos(g) + 0.070257 * sin(g)
        - 0.006758 * cos(2 * g) + 0.000907 * sin(2 * g) - 0.002697 * cos(3 * g) + 0.00148 * sin(3 * g);
    const double hourAngle = ((minutes + equationOfTime + 4.0 * longitude) / 4.0 - 180.0) * kRad;
    const double lat = latitude * kRad;
    const double height = sin(lat) * sin(declination) + cos(lat) * cos(declination) * cos(hourAngle);
    // Восход и закат: верхний край солнца на горизонте с учётом преломления в воздухе.
    return height < sin(-0.833 * kRad);
}

// Через сколько секунд будет закат или восход. 0: в ближайшие сутки не будет (полярные день и ночь).
inline long secondsUntilChange(time_t utc, float latitude, float longitude) {
    const bool now = isBelowHorizon(utc, latitude, longitude);
    for (long coarse = 300; coarse <= 86400; coarse += 300) {
        if (isBelowHorizon(utc + coarse, latitude, longitude) == now) continue;
        for (long fine = coarse - 240; fine < coarse; fine += 60) {
            if (isBelowHorizon(utc + fine, latitude, longitude) != now) return fine;
        }
        return coarse;
    }
    return 0;
}

} // namespace Sun
