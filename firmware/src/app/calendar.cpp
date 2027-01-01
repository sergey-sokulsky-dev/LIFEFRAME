#include "calendar.h"

#include <cstdint>

namespace {

// Точный перевод календарной даты (Григорианский календарь с учётом високосных лет)
// в количество дней с 1970-01-01 (алгоритм Howard Hinnant).
int64_t daysFromCivil(int y, int m, int d) {
    if (m < 1) m = 1;
    if (m > 12) m = 12;
    if (d < 1) d = 1;
    if (d > 31) d = 31;
    y -= (m <= 2) ? 1 : 0;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + static_cast<unsigned>(d) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

int clampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

} // namespace

namespace Calendar {

LifeStats calculate(const Date& birth, const Date& today) {
    LifeStats stats{};
    stats.birth = birth;
    stats.today = today;

    const int64_t birthDays = daysFromCivil(birth.year, birth.month, birth.day);
    const int64_t todayDays = daysFromCivil(today.year, today.month, today.day);

    int age = today.year - birth.year;
    if (today.month < birth.month || (today.month == birth.month && today.day < birth.day)) {
        --age;
    }
    if (age < 0) age = 0;

    const int64_t lastBirthday = daysFromCivil(birth.year + age, birth.month, birth.day);
    const int64_t nextBirthday = daysFromCivil(birth.year + age + 1, birth.month, birth.day);
    int64_t daysSinceBirthday = todayDays - lastBirthday;
    if (daysSinceBirthday < 0) daysSinceBirthday = 0;

    const int64_t yearLen = (nextBirthday > lastBirthday) ? (nextBirthday - lastBirthday) : 365;
    float yearPct = (100.0f * static_cast<float>(daysSinceBirthday)) / static_cast<float>(yearLen);
    if (yearPct < 0.0f) yearPct = 0.0f;
    if (yearPct > 100.0f) yearPct = 100.0f;

    stats.ageYears            = age;
    stats.currentCol          = clampInt(static_cast<int>(daysSinceBirthday / 7), 0, WEEKS_PER_ROW - 1);
    stats.yearProgressPercent = yearPct;
    // Квадраты это обычная неделя: 0 = понедельник. 1970-01-01 был четвергом.
    stats.weekDay = static_cast<int>(((todayDays + 3) % 7 + 7) % 7);

    // Год жизни это ровно 52 клетки от дня рождения: клетка не зависит от дня недели.
    stats.weeksLived = todayDays < birthDays ? 0 : age * WEEKS_PER_ROW + stats.currentCol;

    return stats;
}

} // namespace Calendar
