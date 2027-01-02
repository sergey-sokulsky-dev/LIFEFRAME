#pragma once

#include <Arduino.h>
#include <WebServer.h>

namespace DeviceAuth {

constexpr const char* ADMIN_USER = "admin";

// Возвращает случайный WPA2-код платы (формат LF-XXXXXXXX, хранится в NVS)
// для первичной точки доступа LIFEFRAME-Setup.
String getDevicePasscode();

// Проверяет, что в пароле не меньше 8 символов UTF-8.
bool isAdminPasswordLongEnough(const String& password);

// Сохраняет только хеш (MD5 от «admin:LIFEFRAME:пароль»).
bool setAdminPassword(const String& password);

// Если в NVS лежит пароль открытым текстом, заменяет его на хеш.
void migrateAdminPassword();

// Возвращает случайный CSRF-токен текущей сессии загрузки устройства.
const String& getCsrfToken();

// Проверяет CSRF-токен в заголовке X-CSRF-Token или параметре csrf_token за постоянное время (без отправки ответа).
bool isCsrfValid(WebServer& server);

// Проверяет CSRF-токен в заголовке X-CSRF-Token или параметре csrf_token.
// При несовпадении отправляет HTTP 403 и возвращает false.
bool verifyCsrf(WebServer& server);

// Сколько секунд ещё заблокирован вход для адреса этого клиента (0 — не заблокирован).
uint32_t getLockoutRemainingSeconds(WebServer& server);

// Проверяет вход (HTTP Digest) без отправки ответа (для потоковых upload-обработчиков).
// Три неверные попытки с одного адреса блокируют этот адрес на 30 минут.
bool isAuthenticated(WebServer& server);

// Требует вход по HTTP Digest: пароль не передаётся по сети открытым текстом.
// При блокировке отправляет 429 Too Many Requests; иначе при отсутствии авторизации — 401.
bool requireAuth(WebServer& server);

// Отправляет 429 (если заблокирован) или 401 Digest challenge без повторного учёта ошибки.
void sendAuthChallenge(WebServer& server);

// Время (millis) последнего успешного входа, 0 — входа не было.
uint32_t lastAuthMs();

} // namespace DeviceAuth
