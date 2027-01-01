#pragma once

namespace BiosDisplay {

// Инициализирует SPI и 3-цветный E-Paper дисплей 480x800 (портрет).
void init();

// Показывает экран настройки Wi-Fi (AP SSID + WPA2 пароль + IP адрес веб-интерфейса).
void showSetupMode(const char* apSsid, const char* apPass, const char* apIp, const char* note = nullptr);

// Показывает экран успешного подключения к Wi-Fi и локальный IP для браузера.
void showConnected(const char* ssid, const char* ip);

} // namespace BiosDisplay
