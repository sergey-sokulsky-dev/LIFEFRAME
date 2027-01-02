#pragma once

#include <Arduino.h>

namespace Storage {

struct WifiCredentials {
    String ssid;
    String password;
};

constexpr float kNoPlace = 1000.0f; // место неизвестно: берётся главный город пояса

struct LifeConfig {
    int birthYear = 1996; // до настройки: дата рождения автора
    int birthMonth = 10;
    int birthDay = 25;
    String tz = "CET-1CEST,M3.5.0,M10.5.0/3";
    bool darkTheme = false;   // не настройка: экран сам темнеет вечером после заката (sun.h)
    bool tzAuto = false;      // пояс определён по интернету, а не выбран вручную
    float latitude = kNoPlace;  // где стоит устройство (по интернету), нужно для заката и восхода
    float longitude = kNoPlace;
    uint8_t powerMode = 0;    // не настройка: режим, в котором рисуется экран (BatteryMonitor::autoMode)
    uint8_t refreshHour = 0;  // во сколько часов перерисовывать экран (0..23)
    uint8_t updateDays = 1;   // как часто проверять обновления: 1, 7 или 30 дней
};

// Состояние автообновления: приложение просит, BIOS устанавливает.
struct UpdateState {
    String pending;         // версия, которую нужно установить (пусто = нечего)
    String bad;             // версия, которая не запустилась: повторно не ставим
    bool installed = false; // BIOS записал pending, новое приложение ещё не подтвердило запуск
};

// Имя устройства в сети (http://ИМЯ.local), по умолчанию "lifeframe".
String loadHostname();
bool isValidHostname(const String& name);
bool saveHostname(const String& name);

// Загружает сохранённые учётные данные Wi-Fi из NVS. Возвращает true, если SSID задан.
bool loadWifi(WifiCredentials& out);

// Сохраняет SSID и пароль Wi-Fi в энергонезависимую память NVS.
bool saveWifi(const String& ssid, const String& password);

// Удаляет сохранённые настройки Wi-Fi из NVS.
void clearWifi();

// Читает дату последнего обновления экрана (формат YYYY-MM-DD).
bool loadLastRenderDate(String& outDate);

// Сохраняет дату последнего обновления экрана (формат YYYY-MM-DD).
bool saveLastRenderDate(const String& ymd);

// Сбрасывает сохранённую дату обновления (для принудительной перерисовки).
void clearLastRenderDate();

// Загружает настройки календаря и экрана из NVS (с дефолтными значениями).
void loadLifeConfig(LifeConfig& out);

// Задана ли дата рождения (иначе спрашиваем её при первой настройке).
bool hasBirthDate();

// Сохраняет настройки календаря и экрана в NVS.
bool saveLifeConfig(const LifeConfig& cfg);

// Сохраняет только пояс и место: остальные настройки не трогает.
void saveLocation(const LifeConfig& cfg);

// Читает пользовательский пароль администратора для веб-интерфейса из NVS.
bool loadAdminPass(String& outPass);

// Хеш пароля администратора. Открытый пароль при сохранении удаляется.
bool loadAdminHash(String& outHash);
bool saveAdminHash(const String& hash);

// Удаляет пароль администратора из NVS.
void clearAdminPass();

// Читает/сохраняет/удаляет случайный пароль точки доступа LIFEFRAME-Setup в NVS.
bool loadApPasscode(String& outPass);
bool saveApPasscode(const String& pass);
void clearApPasscode();

// Читает/сохраняет/удаляет версию приложения, установленного в ota_0 (для сравнения с GitHub Releases).
bool loadInstalledAppVersion(String& outVer);
bool saveInstalledAppVersion(const String& ver);
void clearInstalledAppVersion();

// Читает и сохраняет состояние автообновления.
void loadUpdateState(UpdateState& out);
void saveUpdateState(const UpdateState& st);
void clearUpdatePending();

// Счётчики пробного запуска BIOS: неудачи из-за сети и неудачи копирования.
uint8_t loadCounter(const char* key);
void saveCounter(const char* key, uint8_t value);
constexpr const char* kNetTrialFlag = "bios_netflag"; // проба прервана из-за сети, а не сбоя
constexpr const char* kNetTrialCount = "bios_netfail";
constexpr const char* kCopyFailCount = "bios_copyfail";
constexpr const char* kAppCrashes = "app_crash";    // сбои приложения подряд
constexpr const char* kAppBroken = "app_broken";    // приложение падает: BIOS ищет починку
constexpr const char* kUpdateFailed = "upd_failed"; // обновление не вышло: проверить уже завтра

// Версия, которой уже дали второй шанс после отката.
String loadSecondChance();
void saveSecondChance(const String& ver);

// Дата последней проверки обновлений (YYYY-MM-DD): не чаще раза в день.
String loadUpdateCheckDate();
void saveUpdateCheckDate(const String& ymd);

// Версия BIOS в разделе factory. Пустая строка: неизвестна или запись не завершена.
String loadBiosVersion();
void saveBiosVersion(const String& ver);

// Обновление BIOS: приложение заказывает версию, неудачную BIOS запоминает.
String loadBiosRequest();
void saveBiosRequest(const String& ver);
String loadBiosBad();
void saveBiosBad(const String& ver);

// Пока в ota_0 лежит новый BIOS (а не приложение), об этом помнит эта отметка.
struct BiosStage {
    String version; // пусто = в ota_0 приложение
    uint32_t size = 0;
    String sha256;
};
void loadBiosStage(BiosStage& out);
void saveBiosStage(const BiosStage& stage);
bool hasBiosStage();
void clearBiosStage();

// Сколько раз подряд BIOS перезагружался из-за сбоя.
uint8_t loadBiosCrashes();
void saveBiosCrashes(uint8_t count);

// BIOS отмечает в NVS при запуске, что умеет ставить обновления сам.
void markBiosAutoUpdate();
bool biosSupportsAutoUpdate();

} // namespace Storage
