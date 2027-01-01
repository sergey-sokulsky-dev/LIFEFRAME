#include <cassert>
#include <cmath>
#include <cstdio>

#include "calendar.h"
#include "common/timezones.h"
#include "sun.h"

namespace {

void checkInvariants(const Calendar::LifeStats& s) {
    assert(s.weeksLived >= 0);
    assert(s.currentCol >= 0 && s.currentCol < 52);
    assert(s.weekDay >= 0 && s.weekDay <= 6);
    assert(s.yearProgressPercent >= 0.0f && s.yearProgressPercent <= 100.0f);
}

void testStandardReferenceDate() {
    // Эталон: рождение 25.10.1996, сегодня 24.12.2026
    const Calendar::LifeStats s = Calendar::calculate({1996, 10, 25}, {2026, 12, 24});
    checkInvariants(s);
    assert(s.ageYears == 30);
    assert(s.currentCol == 8); // неделя 9 из 52 (индекс 8)
    assert(s.weeksLived == 30 * 52 + 8); // 1568
}

void testAroundBirthday() {
    const Calendar::Date birth{1996, 10, 25};

    // За 1 день до 30-летия (24.10.2026): возраст 29, последняя неделя года
    const Calendar::LifeStats beforeBd = Calendar::calculate(birth, {2026, 10, 24});
    checkInvariants(beforeBd);
    assert(beforeBd.ageYears == 29);
    assert(beforeBd.currentCol == 51);

    // В день 30-летия (25.10.2026): возраст 30, первая неделя года
    const Calendar::LifeStats onBd = Calendar::calculate(birth, {2026, 10, 25});
    checkInvariants(onBd);
    assert(onBd.ageYears == 30);
    assert(onBd.currentCol == 0);
    assert(onBd.weeksLived == 30 * 52);

    // Через 6 дней (31.10.2026): всё ещё первая неделя
    const Calendar::LifeStats day6 = Calendar::calculate(birth, {2026, 10, 31});
    checkInvariants(day6);
    assert(day6.currentCol == 0);
    assert(day6.weekDay == 5); // 31.10.2026: суббота

    // Через 7 дней (01.11.2026): переход на вторую неделю
    const Calendar::LifeStats day7 = Calendar::calculate(birth, {2026, 11, 1});
    checkInvariants(day7);
    assert(day7.currentCol == 1);
    assert(day7.weekDay == 6); // 01.11.2026: воскресенье

    // 01.01.2027: пятница, пятый квадрат, хотя клетка считается от дня рождения
    assert(Calendar::calculate(birth, {2027, 1, 1}).weekDay == 4);
    assert(Calendar::calculate(birth, {2027, 1, 4}).weekDay == 0); // понедельник
}

void testLeapYearFeb29() {
    const Calendar::Date leapBirth{2000, 2, 29};

    // Високосный год, ровно 29 февраля 2024: исполнилось 24 года
    const Calendar::LifeStats onLeap = Calendar::calculate(leapBirth, {2024, 2, 29});
    checkInvariants(onLeap);
    assert(onLeap.ageYears == 24);
    assert(onLeap.currentCol == 0);

    // Невисокосный год, 28 февраля 2025: ещё 24 года (до 1 марта)
    const Calendar::LifeStats feb28 = Calendar::calculate(leapBirth, {2025, 2, 28});
    checkInvariants(feb28);
    assert(feb28.ageYears == 24);
    assert(feb28.currentCol == 51);

    // Невисокосный год, 1 марта 2025: уже 25 лет
    const Calendar::LifeStats mar1 = Calendar::calculate(leapBirth, {2025, 3, 1});
    checkInvariants(mar1);
    assert(mar1.ageYears == 25);
    assert(mar1.currentCol == 0);
}

void testBoundaries() {
    // Сетка не имеет края: недели считаются и после 100 лет
    const Calendar::LifeStats old = Calendar::calculate({1920, 1, 1}, {2026, 1, 1});
    checkInvariants(old);
    assert(old.weeksLived == 106 * 52);

    // Дата до рождения -> 0 прожито
    const Calendar::LifeStats futureBirth = Calendar::calculate({2030, 5, 10}, {2026, 12, 27});
    checkInvariants(futureBirth);
    assert(futureBirth.ageYears == 0);
    assert(futureBirth.weeksLived == 0);
}

} // namespace

int main() {
    testStandardReferenceDate();
    testAroundBirthday();
    testLeapYearFeb29();
    testBoundaries();
    // Берлин. Время UTC: 1 января восход 07:17, закат 15:02; 21 июня восход 02:43, закат 19:33.
    const time_t jan1 = 1798761600, jun21 = 1813536000; // полночь UTC, 2027 год
    const auto dark = [](time_t t) { return Sun::isBelowHorizon(t, 52.52f, 13.41f); };
    const auto at = [](time_t day, int h, int m) { return day + h * 3600 + m * 60; };
    assert(dark(at(jan1, 7, 10)) && !dark(at(jan1, 7, 24)));
    assert(!dark(at(jan1, 14, 55)) && dark(at(jan1, 15, 9)));
    assert(dark(at(jun21, 2, 36)) && !dark(at(jun21, 2, 50)));
    assert(!dark(at(jun21, 19, 26)) && dark(at(jun21, 19, 40)));
    // Тромсё: полярная ночь и полярный день.
    assert(Sun::isBelowHorizon(at(jan1, 11, 0), 69.65f, 18.96f));
    assert(!Sun::isBelowHorizon(at(jun21, 23, 0), 69.65f, 18.96f));
    assert(Sun::secondsUntilChange(at(jun21, 0, 0), 69.65f, 18.96f) == 0);
    const long toSunset = Sun::secondsUntilChange(at(jan1, 12, 0), 52.52f, 13.41f);
    assert(toSunset > 2 * 3600 + 56 * 60 && toSunset < 3 * 3600 + 8 * 60);
    assert(TimeZones::fromIana("Europe/Berlin") == TimeZones::fromIana("Europe/Paris"));
    assert(TimeZones::fromIana("Europe/Kyiv") != nullptr);
    assert(TimeZones::fromIana("Mars/Olympus") == nullptr);
    assert(TimeZones::fromIana("Europe/Ber") == nullptr); // только город целиком
    assert(TimeZones::fromIana("") == nullptr);
    std::puts("CALENDAR_TESTS: ALL PASSED (6 suites)");
    return 0;
}
