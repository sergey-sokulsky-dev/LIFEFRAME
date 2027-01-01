#pragma once

#include "calendar.h"
#include "common/storage.h"
#include "battery_monitor.h"

namespace AppDisplay {

void init();

// Рисует главный экран «Сетка жизни» и переводит E-Paper в hibernate().
void drawCalendar(const Calendar::LifeStats& stats, const Storage::LifeConfig& cfg,
                  const BatteryMonitor::Status& battery);

// Весь экран: пустая батарейка и просьба зарядить. Картинка держится, даже когда заряд кончится.
void drawLowBattery();

// Рисует экран ошибки (например, нет Wi-Fi или NTP) на 3-цветном E-Paper.
void drawError(const char* title, const char* details);

} // namespace AppDisplay
