#pragma once

namespace Calendar {

constexpr int WEEKS_PER_ROW = 52;

struct Date {
    int year;
    int month; // 1..12
    int day;   // 1..31
};

struct LifeStats {
    Date birth;
    Date today;
    int ageYears;
    int currentCol; // 0..WEEKS_PER_ROW-1: неделя года жизни
    int weeksLived; // прожитые недели (52 на каждый год жизни)
    int weekDay;             // 0..6: день недели, 0 = понедельник
    float yearProgressPercent; // % прожитого текущего года жизни (от ДР до ДР)
};

// Вычисляет статистику жизни и позицию текущей недели с учётом високосных лет.
LifeStats calculate(const Date& birth, const Date& today);

} // namespace Calendar
