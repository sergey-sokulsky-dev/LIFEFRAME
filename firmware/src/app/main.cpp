#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <time.h>

#include "common/github_ota.h"
#include "app_config.h"
#include "app_display.h"
#include "app_web.h"
#include "battery_monitor.h"
#include "board_pins.h"
#include "calendar.h"
#include "common/storage.h"
#include "common/timezones.h"
#include "sun.h"

namespace {

constexpr uint32_t kWifiTimeoutMs = 15000;
constexpr uint32_t kRouterBootWaitMs = 3UL * 60UL * 1000UL; // роутеру после отключения света нужно время
constexpr uint32_t kNtpTimeoutMs = 15000;
constexpr uint32_t kBiosHoldMs = 3000;
constexpr uint32_t kCheckIntervalMs = 5UL * 60UL * 1000UL; // проверка смены дня и Wi-Fi каждые 5 мин
constexpr uint32_t kEcoStudioWindowMs = 5UL * 60UL * 1000UL; // окно Live Studio на АКБ перед Эко-сном
constexpr uint64_t kEcoProbeIntervalSec = 10ULL; // тихий опрос USB (>= 4.12 В) каждые 10 с без Wi-Fi
constexpr uint32_t kMaxSaverWindowMs = 2UL * 60UL * 1000UL; // максимум экономии: окно короче
constexpr uint64_t kMaxSaverProbeSec = 60ULL;                // и USB проверяется реже
constexpr uint16_t kEcoUsbWakeMv = BatteryMonitor::kUsbMv; // подключён USB-C: просыпаемся и не спим
// Работа годами: раз в неделю плата перезапускается, чтобы не копились сбои Wi-Fi и фрагментация памяти.
constexpr uint32_t kMaintenanceRebootMs = 7UL * 24UL * 60UL * 60UL * 1000UL;
constexpr uint32_t kMaintenanceIdleMs = 10UL * 60UL * 1000UL; // не во время работы в студии
constexpr uint32_t kStableRunMs = 10UL * 60UL * 1000UL; // столько без сбоя: приложение здорово
constexpr uint32_t kMinFreeHeap = 30000;                      // меньше — перезапуск без ожидания недели
constexpr uint32_t kWdtTimeoutMs = 60000; // Аппаратный Watchdog: 60 с (с запасом под E-Paper ~15 с)

// Хранится в LP SRAM (переживает Deep Sleep без износа Flash)
RTC_DATA_ATTR bool rtcEcoArmed = false;
RTC_DATA_ATTR int64_t rtcNextDailyEpoch = 0;
RTC_DATA_ATTR uint8_t rtcFailedSyncs = 0; // неудачи обновления подряд во сне
RTC_DATA_ATTR uint8_t rtcEcoMode = 1; // с каким режимом экономии заснули
RTC_DATA_ATTR bool rtcLowBattery = false;  // на экране просьба зарядить
RTC_DATA_ATTR bool rtcChargerSeen = false; // кабель подключили, но заряд ещё мал
RTC_DATA_ATTR uint16_t rtcLowestMv = 0;    // самое низкое напряжение с начала разряда
constexpr uint64_t kLowProbeSec = 30ULL;   // как часто искать зарядку

void initWatchdog() {
    esp_task_wdt_config_t cfg = {
        .timeout_ms = kWdtTimeoutMs,
        .idle_core_mask = 0,
        .trigger_panic = true,
    };
    esp_task_wdt_reconfigure(&cfg);
    esp_task_wdt_add(nullptr);
}

void feedWatchdog() {
    esp_task_wdt_reset();
}

unsigned long bootBtnPressedAt = 0;
unsigned long lastCheckMs = 0;
unsigned long studioActiveUntilMs = 0;
bool timeSynced = false;
bool pendingManualRefresh = false;
bool webStarted = false;
bool errorOnScreen = false;

Storage::LifeConfig lifeConfig{};
Calendar::LifeStats lastStats{};

void rebootToBios() {
    const esp_partition_t* factory = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr
    );
    if (factory) {
        esp_ota_set_boot_partition(factory);
    }
    Serial.println("APP: rebooting into BIOS (factory)...");
    // BIOS при старте считает зажатый BOOT просьбой стереть настройки,
    // поэтому перезагружаемся только после того, как кнопку отпустили.
    while (digitalRead(BoardPins::BOOT_BTN) == LOW) {
        feedWatchdog();
        digitalWrite(BoardPins::USER_LED, (millis() / 150) % 2 ? HIGH : LOW);
        delay(20);
    }
    delay(300);
    ESP.restart();
}

// Режим по питанию и заряду: см. BatteryMonitor::autoMode.
uint8_t effectiveMode() {
    return BatteryMonitor::autoMode(BatteryMonitor::read(), rtcEcoMode == 2);
}

uint32_t studioWindowMs(uint8_t mode) {
    return mode == 2 ? kMaxSaverWindowMs : kEcoStudioWindowMs;
}

uint64_t probeIntervalSec() {
    return rtcEcoMode == 2 ? kMaxSaverProbeSec : kEcoProbeIntervalSec;
}

String formatYmd(const struct tm& t) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    return String(buf);
}

// Где стоит устройство: по интернету, а без него главный город выбранного пояса.
void place(float& lat, float& lon) {
    lat = lifeConfig.latitude;
    lon = lifeConfig.longitude;
    if (lat >= -90.0f && lat <= 90.0f && lon >= -180.0f && lon <= 180.0f) {
        return;
    }
    const TimeZones::Zone* zone = TimeZones::byPosix(lifeConfig.tz.c_str());
    lat = zone ? zone->latitude : 52.52f;
    lon = zone ? zone->longitude : 13.41f;
}

// Тёмный фон: от заката до восхода.
bool isDarkNow() {
    float lat, lon;
    place(lat, lon);
    return Sun::isBelowHorizon(time(nullptr), lat, lon);
}

// Метка того, что должно быть на экране. Сменилась — пора перерисовать.
// Обычно это день (начинается в выбранный час) и фон (ночью с буквой n),
// в максимальной экономии — только неделя жизни.
String screenStamp(uint8_t mode) {
    const time_t shifted = time(nullptr) - static_cast<time_t>(lifeConfig.refreshHour) * 3600;
    struct tm t{};
    localtime_r(&shifted, &t);
    if (mode != 2) {
        return formatYmd(t) + (isDarkNow() ? "n" : "");
    }
    const Calendar::Date birth = {lifeConfig.birthYear, lifeConfig.birthMonth, lifeConfig.birthDay};
    const Calendar::Date day = {t.tm_year + 1900, t.tm_mon + 1, t.tm_mday};
    return "w" + String(Calendar::calculate(birth, day).weeksLived);
}

void scheduleNextDailyEpoch() {
    const time_t nowEpoch = time(nullptr);
    struct tm nowTm{};
    if (getLocalTime(&nowTm, 100) && (nowTm.tm_year + 1900) >= 2024 && nowEpoch > 1700000000) {
        const int64_t secToday = static_cast<int64_t>(nowTm.tm_hour) * 3600LL +
                                 static_cast<int64_t>(nowTm.tm_min) * 60LL +
                                 static_cast<int64_t>(nowTm.tm_sec);
        // Следующий раз — в выбранный час, на закате или на восходе (с запасом 2 минуты).
        int64_t wait = static_cast<int64_t>(lifeConfig.refreshHour) * 3600LL + 120LL - secToday;
        if (wait <= 0LL) wait += 86400LL;
        if (rtcEcoMode != 2) { // в максимальной экономии фон не переключается
            float lat, lon;
            place(lat, lon);
            const long sun = Sun::secondsUntilChange(nowEpoch, lat, lon);
            if (sun > 0 && sun + 120 < wait) wait = sun + 120;
        }
        rtcNextDailyEpoch = static_cast<int64_t>(nowEpoch) + wait;
    } else {
        rtcNextDailyEpoch = static_cast<int64_t>(nowEpoch) + 12LL * 3600LL;
    }
}

void enterEcoDeepSleep(bool computeNextDaily) {
    if (computeNextDaily) {
        scheduleNextDailyEpoch();
    }
    rtcEcoArmed = true;

    digitalWrite(BoardPins::USER_LED, LOW);
    if (WiFi.getMode() != WIFI_OFF) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
    }

    esp_sleep_enable_timer_wakeup(probeIntervalSec() * 1000000ULL);
    esp_deep_sleep_start();
}

// Аккумулятор почти пуст и кабель не подключён.
bool batteryEmpty(uint16_t mv) {
    if (mv >= BatteryMonitor::kEmptyMv + BatteryMonitor::kPlugRiseMv) {
        rtcChargerSeen = false; // заряда снова достаточно
        return false;
    }
    if (mv == 0 || (mv > BatteryMonitor::kEmptyMv && !rtcChargerSeen)) {
        return false;
    }
    if (rtcChargerSeen && mv >= rtcLowestMv + BatteryMonitor::kPlugRiseMv / 2) {
        return false; // напряжение держится выше прежнего: идёт зарядка
    }
    rtcChargerSeen = false;
    return mv <= BatteryMonitor::kEmptyMv;
}

// Сон без Wi-Fi и экрана: только ждём зарядку.
void sleepLowBattery() {
    rtcLowBattery = true;
    digitalWrite(BoardPins::USER_LED, LOW);
    esp_sleep_enable_timer_wakeup(kLowProbeSec * 1000000ULL);
    esp_deep_sleep_start();
}

void pollBootButton() {
    if (digitalRead(BoardPins::BOOT_BTN) == LOW) {
        if (bootBtnPressedAt == 0) {
            bootBtnPressedAt = millis();
        } else if (millis() - bootBtnPressedAt >= kBiosHoldMs) {
            digitalWrite(BoardPins::USER_LED, HIGH);
            rebootToBios();
        }
    } else {
        bootBtnPressedAt = 0;
    }
}

// Три сбоя подряд уже после удачного старта: уходим в BIOS, он поставит исправленный выпуск.
void guardAgainstCrashLoop() {
    const esp_reset_reason_t reason = esp_reset_reason();
    const bool crashed = reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT
        || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
    const uint8_t count = crashed ? Storage::loadCounter(Storage::kAppCrashes) + 1 : 0;
    if (count < 3) {
        Storage::saveCounter(Storage::kAppCrashes, count);
        return;
    }
    Storage::saveCounter(Storage::kAppCrashes, 0);
    Storage::saveCounter(Storage::kAppBroken, 1);
    rebootToBios();
}

// Новое приложение запустилось: закрываем запрос на обновление.
void finishAutoUpdate() {
    Storage::UpdateState st;
    Storage::loadUpdateState(st);
    // Эта версия работает: прежняя пометка «плохая» (например, из-за выключенного питания) не нужна.
    if (st.bad == AppConfig::APP_VERSION_STR) {
        st.bad = "";
        Storage::saveUpdateState(st);
    }
    Storage::saveSecondChance("");
    if (st.pending.length() == 0) {
        return;
    }
    if (!GithubOta::isNewerVersion(st.pending, AppConfig::APP_VERSION_STR)) {
        Storage::saveCounter(Storage::kUpdateFailed, 0); // обновление удалось
    }
    // Если BIOS записал файл, а версия всё ещё старая, такой выпуск повторно не ставим.
    if (st.installed && GithubOta::isNewerVersion(st.pending, AppConfig::APP_VERSION_STR)) {
        st.bad = st.pending;
    }
    st.pending = "";
    st.installed = false;
    Storage::saveUpdateState(st);
}

bool ensureWifiConnected() {
    if (WiFi.status() == WL_CONNECTED) {
        return true;
    }

    Storage::WifiCredentials creds;
    if (!Storage::loadWifi(creds)) {
        Serial.println("APP: no Wi-Fi credentials in NVS.");
        return false;
    }

    Serial.printf("APP: connecting to Wi-Fi '%s'...\n", creds.ssid.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(creds.ssid.c_str(), creds.password.c_str());

    unsigned long startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < kWifiTimeoutMs) {
        feedWatchdog();
        pollBootButton();
        delay(100);
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("APP: Wi-Fi connected, IP = %s\n", WiFi.localIP().toString().c_str());
        return true;
    }

    Serial.println("APP: Wi-Fi connection timed out.");
    return false;
}

// Число из ответа: "latitude":52.52. Нет такого ключа: kNoPlace.
float jsonNumber(const String& body, const char* key) {
    const int at = body.indexOf(key);
    return at < 0 ? Storage::kNoPlace : static_cast<float>(atof(body.c_str() + at + strlen(key)));
}

// Место и часовой пояс по адресу в интернете. Пояс принимается, только если город есть в списке
// прошивки; иначе остаётся прежний, и в студии его можно выбрать самому.
void detectLocation() {
    if (WiFi.status() != WL_CONNECTED) {
        return;
    }
    HTTPClient http;
    http.setConnectTimeout(4000);
    http.setTimeout(4000);
    const TimeZones::Zone* zone = nullptr;
    float lat = Storage::kNoPlace, lon = Storage::kNoPlace;
    feedWatchdog();
    if (http.begin("http://ipwho.is/?fields=success,latitude,longitude,timezone.id")) {
        if (http.GET() == HTTP_CODE_OK) {
            String body = http.getString();
            body.replace("\\", ""); // "Europe\/Berlin" -> "Europe/Berlin"
            lat = jsonNumber(body, "\"latitude\":");
            lon = jsonNumber(body, "\"longitude\":");
            const int key = body.indexOf("\"id\":\"");
            const int end = key < 0 ? -1 : body.indexOf('"', key + 6);
            if (end > key) {
                zone = TimeZones::fromIana(body.substring(key + 6, end).c_str());
            }
        }
        http.end();
    }
    feedWatchdog();

    Storage::LifeConfig next = lifeConfig;
    next.tzAuto = zone != nullptr;
    if (zone) next.tz = zone->posix;
    if (lat >= -90.0f && lat <= 90.0f && lon >= -180.0f && lon <= 180.0f) {
        next.latitude = lat;
        next.longitude = lon;
    }
    // Адрес в интернете меняется, а устройство стоит: мелкие сдвиги не записываем.
    if (next.tzAuto == lifeConfig.tzAuto && next.tz == lifeConfig.tz
        && fabsf(next.latitude - lifeConfig.latitude) < 0.5f
        && fabsf(next.longitude - lifeConfig.longitude) < 0.5f) {
        return;
    }
    lifeConfig = next;
    Storage::saveLocation(lifeConfig);
    setenv("TZ", lifeConfig.tz.c_str(), 1);
    tzset();
}

bool syncTimeLocal(struct tm& outTm) {
    configTzTime(lifeConfig.tz.c_str(), "de.pool.ntp.org", "pool.ntp.org", "time.nist.gov");

    unsigned long startMs = millis();
    while ((millis() - startMs) < kNtpTimeoutMs) {
        feedWatchdog();
        if (getLocalTime(&outTm, 250) && (outTm.tm_year + 1900) >= 2024) {
            timeSynced = true;
            return true;
        }
        pollBootButton();
    }
    return false;
}

void renderGridNow(const struct tm& nowTm, bool forceRender) {
    const uint8_t mode = effectiveMode();
    const String stamp = screenStamp(mode);
    String lastRendered;
    Storage::loadLastRenderDate(lastRendered);

    Calendar::Date birth = {lifeConfig.birthYear, lifeConfig.birthMonth, lifeConfig.birthDay};
    Calendar::Date today = {nowTm.tm_year + 1900, nowTm.tm_mon + 1, nowTm.tm_mday};
    lastStats = Calendar::calculate(birth, today);

    AppWeb::updateState(lastStats, lifeConfig);

    if (!forceRender && lastRendered == stamp) {
        Serial.printf("APP: grid already up-to-date (%s).\n", stamp.c_str());
        return;
    }

    Serial.printf("APP: rendering grid (%s) -> age=%d, lived=%d\n",
                  stamp.c_str(), lastStats.ageYears, lastStats.weeksLived);

    Storage::LifeConfig view = lifeConfig;
    view.powerMode = mode; // ниже 30% квадраты дней не рисуются
    view.darkTheme = mode != 2 && isDarkNow();
    AppDisplay::drawCalendar(lastStats, view, BatteryMonitor::read(true));
    feedWatchdog();
    Storage::saveLastRenderDate(stamp);
    Serial.println("APP: E-Paper updated and hibernated.");
}

void showErrorOnce(const char* title, const char* details) {
    // E-Paper держит картинку сам: если календарь уже нарисован, не затираем его ошибкой.
    // BIOS сбрасывает дату отрисовки, когда рисует свой экран.
    String lastRendered;
    if (Storage::loadLastRenderDate(lastRendered)) {
        Serial.printf("APP: %s - keeping the calendar on screen (%s).\n", title, lastRendered.c_str());
        return;
    }
    if (!errorOnScreen) {
        errorOnScreen = true;
        AppDisplay::drawError(title, details);
    }
}

// Сеть пропала (сменили роутер или пароль), но часы платы ещё идут: календарь не замирает.
bool renderFromClock(bool forceRender) {
    struct tm nowTm{};
    if (!getLocalTime(&nowTm, 100) || (nowTm.tm_year + 1900) < 2024) {
        return false;
    }
    errorOnScreen = false;
    renderGridNow(nowTm, forceRender);
    return true;
}

bool syncAndUpdate(bool forceRender, bool forceNtp = false) {
    struct tm nowTm{};
    if (!forceNtp && timeSynced && getLocalTime(&nowTm, 100) && (nowTm.tm_year + 1900) >= 2024) {
        const bool hadError = errorOnScreen;
        errorOnScreen = false;
        renderGridNow(nowTm, forceRender || hadError);
        return true;
    }

    if (!ensureWifiConnected()) {
        if (!renderFromClock(forceRender || errorOnScreen)) {
            showErrorOnce("ОШИБКА WI-FI", "Не удалось подключиться к сохранённому Wi-Fi.");
        }
        return false;
    }

    detectLocation();

    if (!syncTimeLocal(nowTm)) {
        Serial.println("APP: NTP time sync failed.");
        showErrorOnce("ОШИБКА ВРЕМЕНИ", "Сервер точного времени NTP недоступен.");
        return false;
    }

    const bool hadError = errorOnScreen;
    errorOnScreen = false;
    renderGridNow(nowTm, forceRender || hadError);
    return true;
}

// Утром и вечером меняется только фон: хватает часов платы, Wi-Fi не нужен.
bool onlyThemeChanged() {
    String last;
    if (effectiveMode() == 2 || !Storage::loadLastRenderDate(last) || last.length() < 10) {
        return false;
    }
    const String stamp = screenStamp(1);
    return last != stamp && last.substring(0, 10) == stamp.substring(0, 10);
}

// Сколько дней прошло с даты "ГГГГ-ММ-ДД" (большое число, если даты нет).
long daysSince(const String& ymd, const struct tm& now) {
    int y = 0, m = 0, d = 0;
    if (sscanf(ymd.c_str(), "%d-%d-%d", &y, &m, &d) != 3) {
        return 100000;
    }
    struct tm then{};
    then.tm_year = y - 1900;
    then.tm_mon = m - 1;
    then.tm_mday = d;
    then.tm_hour = 12;
    then.tm_isdst = -1;
    struct tm today = now;
    today.tm_hour = 12;
    today.tm_min = 0;
    today.tm_sec = 0;
    today.tm_isdst = -1;
    return static_cast<long>((difftime(mktime(&today), mktime(&then)) + 43200) / 86400);
}

// Новый BIOS ставит старый BIOS: приложение только заказывает версию и уходит в него.
void updateBios(const GithubOta::ReleaseInfo& rel) {
    if (Storage::biosSupportsAutoUpdate() && GithubOta::isNewBios(rel)) {
        Storage::saveBiosRequest(rel.biosVersion);
        rebootToBios();
    }
}

// Раз в день, неделю или месяц: если вышла новая версия, просим BIOS установить её.
void maybeAutoUpdate() {
    if (!timeSynced || WiFi.status() != WL_CONNECTED) {
        return;
    }
    struct tm nowTm{};
    if (!getLocalTime(&nowTm, 100)) {
        return;
    }
    const String today = formatYmd(nowTm);
    const long passed = daysSince(Storage::loadUpdateCheckDate(), nowTm);
    // После неудачной установки не ждём неделю или месяц: проверяем на следующий день.
    const long period = Storage::loadCounter(Storage::kUpdateFailed) ? 1 : lifeConfig.updateDays;
    if (passed >= 0 && passed < period) {
        return;
    }
    // На почти разряженном аккумуляторе обновление не начинаем.
    const BatteryMonitor::Status bat = BatteryMonitor::read();
    if (bat.available && bat.millivolts < kEcoUsbWakeMv && bat.percent < 50) {
        return;
    }
    Storage::saveUpdateCheckDate(today);

    feedWatchdog();
    GithubOta::ReleaseInfo rel;
    const bool fetched = GithubOta::fetchLatestRelease(rel);
    feedWatchdog();
    if (!fetched) {
        return;
    }
    updateBios(rel);
    feedWatchdog();
    if (!Storage::biosSupportsAutoUpdate()
        || !GithubOta::isNewerVersion(rel.version, AppConfig::APP_VERSION_STR)) {
        return;
    }
    Storage::UpdateState st;
    Storage::loadUpdateState(st);
    if (rel.version == st.bad) {
        return;
    }
    Serial.printf("APP: auto update to v%s -> BIOS\n", rel.version.c_str());
    st.pending = rel.version;
    st.installed = false;
    Storage::saveUpdateState(st);
    rebootToBios();
}

// Только при живом Wi-Fi: после перезапуска время берётся из сети заново.
void maintenanceReboot() {
    const bool weekPassed = millis() >= kMaintenanceRebootMs;
    const bool memoryLow = ESP.getFreeHeap() < kMinFreeHeap;
    if (!(weekPassed || memoryLow) || WiFi.status() != WL_CONNECTED
        || millis() - AppWeb::lastActivityMs() < kMaintenanceIdleMs) {
        return;
    }
    Serial.println("APP: maintenance reboot.");
    Serial.flush();
    ESP.restart();
}

void startWebIfReady() {
    if (webStarted || WiFi.status() != WL_CONNECTED) {
        return;
    }
    webStarted = true;
    AppWeb::start(
        lastStats,
        lifeConfig,
        [](const Storage::LifeConfig& newCfg) {
            const bool tzChanged = (newCfg.tz != lifeConfig.tz);
            lifeConfig = newCfg;
            if (tzChanged) {
                setenv("TZ", lifeConfig.tz.c_str(), 1);
                tzset();
            }
            studioActiveUntilMs = millis() + kEcoStudioWindowMs;
            rtcEcoArmed = false;
            pendingManualRefresh = true;
        },
        []() { pendingManualRefresh = true; },
        []() { rebootToBios(); }
    );
}

// Кнопка BOOT спрятана в корпусе, поэтому есть путь без неё: если после включения питания
// сети нет 3 минуты, открываем настройку Wi-Fi. Без людей BIOS через 10 минут вернётся сам.
// Возвращает true, если сеть появилась во время ожидания.
bool waitForWifiOrOpenSetup() {
    if (esp_reset_reason() != ESP_RST_POWERON || WiFi.status() == WL_CONNECTED) {
        return false;
    }
    const unsigned long startMs = millis();
    while (!ensureWifiConnected()) {
        if (millis() - startMs >= kRouterBootWaitMs) {
            rebootToBios();
            return false;
        }
        feedWatchdog();
        pollBootButton();
        delay(1000);
    }
    return true;
}

} // namespace

// Arduino по умолчанию подтверждает новую прошивку ещё до setup(), и откат не срабатывает.
// Откладываем: esp_ota_mark_app_valid_cancel_rollback() вызывается в конце setup().
extern "C" bool verifyRollbackLater() {
    return true;
}

void setup() {
    pinMode(BoardPins::USER_LED, OUTPUT);
    pinMode(BoardPins::BOOT_BTN, INPUT_PULLUP);

    // Сверхбыстрая проверка Эко-сна (~25 мс, БЕЗ Wi-Fi, БЕЗ дисплея, БЕЗ LED):
    // если напряжение >= 4.12 В (воткнули USB-C) -> сразу просыпаемся в Live Studio;
    // если наступила полночь -> обновляем E-Paper и снова в Эко-сон;
    // иначе мгновенно засыпаем ещё на 10 с.
    const uint32_t wakeCauses = esp_sleep_get_wakeup_causes();
    bool ecoDailyWake = false;
    bool emptyWake = false; // проверка во сне увидела пустой аккумулятор
    const bool timerWake = (wakeCauses & BIT(ESP_SLEEP_WAKEUP_TIMER)) != 0;
    if (rtcLowBattery && timerWake) {
        const uint16_t mv = BatteryMonitor::quickReadMv();
        if (mv != 0 && (rtcLowestMv == 0 || mv < rtcLowestMv)) rtcLowestMv = mv;
        const bool charger = mv >= BatteryMonitor::kEmptyMv + BatteryMonitor::kPlugRiseMv
            || (mv != 0 && mv >= rtcLowestMv + BatteryMonitor::kPlugRiseMv);
        if (!charger) {
            sleepLowBattery();
        }
        rtcChargerSeen = true;
        rtcEcoArmed = false; // обычный запуск: календарь возвращается на экран
    }
    rtcLowBattery = false;

    if (rtcEcoArmed && (wakeCauses & BIT(ESP_SLEEP_WAKEUP_TIMER)) != 0) {
        const uint16_t mv = BatteryMonitor::quickReadMv();
        const int64_t nowEpoch = static_cast<int64_t>(time(nullptr));
        const bool usbConnected = (mv >= kEcoUsbWakeMv);
        const bool dailyDue = (rtcNextDailyEpoch == 0 || nowEpoch >= rtcNextDailyEpoch);

        emptyWake = batteryEmpty(mv);
        if (!usbConnected && !dailyDue && !emptyWake) {
            esp_sleep_enable_timer_wakeup(probeIntervalSec() * 1000000ULL);
            esp_deep_sleep_start();
        }
        ecoDailyWake = (!usbConnected && dailyDue);
    }

    if (ecoDailyWake && rtcEcoMode == 2 && !emptyWake) {
        Storage::loadLifeConfig(lifeConfig);
        setenv("TZ", lifeConfig.tz.c_str(), 1);
        tzset();
        String lastRendered;
        if (Storage::loadLastRenderDate(lastRendered) && lastRendered == screenStamp(2)) {
            enterEcoDeepSleep(true);
        }
    }

    guardAgainstCrashLoop();

    digitalWrite(BoardPins::USER_LED, HIGH);
    initWatchdog();

    Serial.begin(115200);
    delay(600);

    Serial.println();
    Serial.printf("=== %s APP v%s (%s) ===\n",
                  AppConfig::APP_NAME,
                  AppConfig::APP_VERSION_STR,
                  ESP.getChipModel());

    Storage::loadLifeConfig(lifeConfig);
    setenv("TZ", lifeConfig.tz.c_str(), 1);
    tzset();
    // Новая версия может рисовать экран иначе, поэтому забываем дату прошлой отрисовки.
    String previousVersion;
    if (!Storage::loadInstalledAppVersion(previousVersion) || previousVersion != AppConfig::APP_VERSION_STR) {
        Storage::clearLastRenderDate();
    }
    Storage::saveInstalledAppVersion(AppConfig::APP_VERSION_STR);
    Storage::clearBiosStage(); // раз приложение работает, в ota_0 именно оно
    AppDisplay::init();

    // Пустой аккумулятор: предупреждаем и спим. Непроверенную прошивку сначала подтверждаем
    // обычным запуском, иначе сон вызовет откат.
    esp_ota_img_states_t otaState = ESP_OTA_IMG_VALID;
    esp_ota_get_state_partition(esp_ota_get_running_partition(), &otaState);
    const uint16_t bootMv = BatteryMonitor::quickReadMv(); // до Wi-Fi, без нагрузки
    if (otaState != ESP_OTA_IMG_PENDING_VERIFY && (emptyWake || batteryEmpty(bootMv))) {
        Serial.printf("APP: battery %u mV -> charge screen.\n", bootMv);
        AppDisplay::drawLowBattery();
        Storage::clearLastRenderDate(); // после зарядки календарь нарисуется заново
        rtcLowestMv = 0;
        rtcEcoArmed = false;
        feedWatchdog();
        sleepLowBattery();
    }

    if (ecoDailyWake && onlyThemeChanged() && renderFromClock(false)) {
        esp_ota_mark_app_valid_cancel_rollback();
        finishAutoUpdate();
        enterEcoDeepSleep(true);
    }

    if (ecoDailyWake) {
        const bool ok = syncAndUpdate(false);
        esp_ota_mark_app_valid_cancel_rollback();
        finishAutoUpdate();
        if (const uint8_t now = effectiveMode()) {
            rtcEcoMode = now; // заряд мог измениться с прошлого раза
        }
        if (ok) {
            rtcFailedSyncs = 0;
            maybeAutoUpdate();
            Serial.println("APP: Eco daily update done -> returning to Eco Deep Sleep...");
            Serial.flush();
            enterEcoDeepSleep(true);
        }
        // Wi-Fi/NTP недоступны: четыре раза повторяем через 30 минут, потом раз в 6 часов,
        // чтобы выключенный надолго роутер не разряжал аккумулятор.
        if (rtcFailedSyncs < 255) ++rtcFailedSyncs;
        const long retrySec = rtcFailedSyncs <= 4 ? 1800L : 6L * 3600L;
        rtcNextDailyEpoch = static_cast<int64_t>(time(nullptr)) + retrySec;
        float lat, lon;
        place(lat, lon);
        const long sun = Sun::secondsUntilChange(time(nullptr), lat, lon);
        if (rtcEcoMode != 2 && sun > 0 && sun + 120 < retrySec) { // фон меняется и без сети
            rtcNextDailyEpoch = static_cast<int64_t>(time(nullptr)) + sun + 120;
        }
        Serial.printf("APP: Eco daily update failed -> retry in %ld min...\n", retrySec / 60);
        Serial.flush();
        enterEcoDeepSleep(false);
    }

    rtcEcoArmed = false;
    syncAndUpdate(false);

    startWebIfReady();

    esp_ota_mark_app_valid_cancel_rollback();
    finishAutoUpdate();
    feedWatchdog();

    // Только после подтверждения прошивки: иначе переход в BIOS сочтут неудачным обновлением.
    if (waitForWifiOrOpenSetup()) {
        syncAndUpdate(false);
        startWebIfReady();
    }

    lastCheckMs = millis();
    studioActiveUntilMs = millis() + kEcoStudioWindowMs;
    digitalWrite(BoardPins::USER_LED, LOW);
}

void loop() {
    feedWatchdog();
    static bool stable = false;
    if (!stable && millis() >= kStableRunMs) {
        stable = true;
        Storage::saveCounter(Storage::kAppCrashes, 0);
        Storage::saveCounter(Storage::kAppBroken, 0);
    }
    pollBootButton();
    startWebIfReady();
    AppWeb::handleClient();

    if (pendingManualRefresh) {
        pendingManualRefresh = false;
        if (AppWeb::takeManualTimeSet()) {
            timeSynced = true;
        }
        digitalWrite(BoardPins::USER_LED, HIGH);
        syncAndUpdate(true);
        digitalWrite(BoardPins::USER_LED, LOW);
    }

    // Экономия: от сети всегда онлайн; от аккумулятора засыпает после бездействия
    // (5 мин, ниже 30% — 2 мин), а при подключении USB-C просыпается сам.
    const uint8_t mode = effectiveMode();
    if (mode == 0) {
        studioActiveUntilMs = millis() + kEcoStudioWindowMs;
    } else {
        const uint32_t window = studioWindowMs(mode);
        const bool expired = static_cast<long>(millis() - studioActiveUntilMs + (kEcoStudioWindowMs - window)) >= 0;
        if (expired && (millis() - AppWeb::lastActivityMs()) >= window) {
            struct tm nowTm{};
            if (timeSynced && getLocalTime(&nowTm, 100)) {
                renderGridNow(nowTm, false); // перед сном на экране то, что нужно этому режиму
            }
            Serial.printf("APP: power save mode %u -> Deep Sleep...\n", mode);
            Serial.flush();
            rtcEcoMode = mode;
            enterEcoDeepSleep(true);
        }
    }

    if (millis() - lastCheckMs >= kCheckIntervalMs) {
        lastCheckMs = millis();

        if (WiFi.status() != WL_CONNECTED) {
            ensureWifiConnected();
        }

        struct tm nowTm{};
        if (timeSynced && getLocalTime(&nowTm, 100) && (nowTm.tm_year + 1900) >= 2024) {
            String lastRendered;
            Storage::loadLastRenderDate(lastRendered);
            if (lastRendered != screenStamp(effectiveMode())) {
                digitalWrite(BoardPins::USER_LED, HIGH);
                detectLocation(); // вдруг устройство переехало
                getLocalTime(&nowTm, 100);
                renderGridNow(nowTm, false);
                digitalWrite(BoardPins::USER_LED, LOW);
            }
        } else {
            digitalWrite(BoardPins::USER_LED, HIGH);
            syncAndUpdate(false);
            digitalWrite(BoardPins::USER_LED, LOW);
        }

        maybeAutoUpdate();
        maintenanceReboot();
    }

    delay(10);
}
