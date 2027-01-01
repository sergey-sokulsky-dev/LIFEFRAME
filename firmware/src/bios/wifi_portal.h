#pragma once

#include <Arduino.h>
#include "common/storage.h"

namespace WifiPortal {

constexpr const char* AP_SSID = "LIFEFRAME-Setup";
constexpr const char* AP_IP   = "192.168.4.1";

// Возвращает случайный WPA2-пароль точки доступа для данной платы (формат LF-XXXXXXXX, NVS).
String getApPassword();

// Пытается подключиться к сохранённой Wi-Fi сети.
bool connectSaved(const Storage::WifiCredentials& creds, uint32_t timeoutMs = 15000);

// Безопасный режим: портал не трогает экран.
void disableDisplay();

// Запускает точку доступа LIFEFRAME-Setup + Captive Portal + веб-форму настройки Wi-Fi.
void startSetupPortal();

// Запускает веб-интерфейс статуса BIOS в домашней Wi-Fi сети.
void startStatusServer();

// Обрабатывает входящие HTTP и DNS запросы (вызывается в loop()).
void handleClient();

// Есть ли в ota_0 приложение.
bool hasApp();

// Один раз возвращает true после того, как первая настройка сохранена.
bool takeSetupFinished();

// Возвращает true, если устройство сейчас подключено к домашней Wi-Fi сети.
bool isConnected();

} // namespace WifiPortal
