#pragma once

#include <functional>
#include "calendar.h"
#include "common/storage.h"

namespace AppWeb {

// Запускает mDNS (http://lifeframe.local) и веб-редактор LIFEFRAME с живым превью E-Paper.
void start(const Calendar::LifeStats& initialStats,
           const Storage::LifeConfig& initialConfig,
           std::function<void(const Storage::LifeConfig&)> onConfigChanged,
           std::function<void()> onRefreshRequest,
           std::function<void()> onEnterBiosRequest);

// Обновляет статистику и конфигурацию, отображаемые в веб-интерфейсе.
void updateState(const Calendar::LifeStats& stats, const Storage::LifeConfig& cfg);

// Обрабатывает входящие HTTP-запросы (вызывается в loop()).
void handleClient();

// millis() последнего действия пользователя в Live Studio (фоновый опрос статуса не считается).
unsigned long lastActivityMs();

} // namespace AppWeb
