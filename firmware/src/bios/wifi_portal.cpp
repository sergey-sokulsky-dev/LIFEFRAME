#include "wifi_portal.h"

#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_task_wdt.h>

#include "app_config.h"
#include "bios_display.h"
#include "common/device_auth.h"
#include "common/github_ota.h"
#include "common/storage.h"
#include "common/timezones.h"
#include "common/web_theme.h"

namespace {

constexpr uint16_t kDnsPort = 53;
constexpr uint16_t kHttpPort = 80;

DNSServer dnsServer;
WebServer server(kHttpPort);

bool apModeActive = false;
bool displayEnabled = true;
bool setupFinished = false;
bool pendingFinishSetup = false;
unsigned long finishSetupAtMs = 0;
String connectedSsid;
String connectedIp;

// Состояние ручной OTA-загрузки .bin в раздел ota_0
esp_ota_handle_t otaHandle = 0;
const esp_partition_t* otaPartition = nullptr;
bool otaInProgress = false;
bool otaSuccess = false;
size_t otaBytesWritten = 0;
int otaHttpStatus = 400;
String otaError;

bool hasValidAppInOta0() {
    const esp_partition_t* part = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr
    );
    // Во время обновления BIOS в ota_0 лежит не приложение.
    if (!part || Storage::hasBiosStage()) {
        return false;
    }
    esp_app_desc_t desc;
    return esp_ota_get_partition_description(part, &desc) == ESP_OK;
}

String htmlEscape(const String& input) {
    String out;
    out.reserve(input.length() + 16);
    for (size_t i = 0; i < input.length(); ++i) {
        char c = input[i];
        switch (c) {
            case '&':  out += "&amp;";  break;
            case '<':  out += "&lt;";   break;
            case '>':  out += "&gt;";   break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&#39;";  break;
            default:   out += c;        break;
        }
    }
    return out;
}

// Общий адаптивный стиль BIOS: полноценный десктоп (>=900px) + нативный мобильный режим (<900px).
const char kBiosExtraCss[] PROGMEM = R"css(
.shell{max-width:1120px}
.shell.setup-shell{max-width:960px}
.shell.narrow{max-width:520px}
.topbar{display:flex;align-items:center;justify-content:space-between;gap:14px;background:var(--red);color:#0e0e0d;border-radius:22px;padding:18px 22px;margin-bottom:18px}
.topbar-brand h1{margin:0;font-size:28px;line-height:1;font-weight:900;letter-spacing:-.02em}
.topbar-meta{display:flex;align-items:center;gap:8px;margin-top:6px;font-size:13px;font-weight:700}
.online-dot{display:inline-block;width:8px;height:8px;border-radius:50%;background:#0e0e0d;box-shadow:0 0 0 3px rgba(14,14,13,.22);transition:background .25s}
.online-dot.warn{background:#e0261c;box-shadow:0 0 0 3px rgba(224,38,28,.35)}
.btn-top-boot{width:auto;margin:0;padding:11px 18px;border-radius:12px;background:#0e0e0d;color:var(--ink);font-size:14px;white-space:nowrap}
.bios-grid{display:grid;grid-template-columns:1.15fr 1fr;gap:18px;align-items:start}
.setup-grid{display:grid;grid-template-columns:1.15fr 1fr;gap:18px;align-items:start}
.col{display:flex;flex-direction:column;gap:0}
.meter{height:5px;border-radius:99px;background:rgba(239,238,232,.1);overflow:hidden;margin-top:7px}
.meter i{display:block;height:100%;border-radius:99px;background:var(--ink);transition:width .35s}
.dropzone{display:block;margin-top:10px;padding:18px 14px;border:2px dashed var(--line);border-radius:14px;background:var(--night);text-align:center;cursor:pointer;transition:border-color .2s,background .2s}
.dropzone.over{border-color:var(--ink);background:#0e0e0d}
.dropzone strong{display:block;font-size:14px;color:var(--ink)}
.dropzone span{display:block;margin-top:4px;font-size:12px;color:var(--muted)}
.ota-prog{display:none;margin-top:10px}
.ota-prog .meter{height:8px;margin-top:4px}
.ota-prog .meter i{background:var(--ink)}
.pw-wrap{position:relative}
.pw-wrap input{padding-right:44px}
.pw-eye{position:absolute;right:6px;top:50%;transform:translateY(-50%);width:34px;height:34px;margin:0;padding:0;border-radius:9px;background:transparent;color:var(--muted);font-size:16px}
.tile strong{font-variant-numeric:tabular-nums}
.copy-row{display:flex;align-items:center;justify-content:space-between;gap:8px}
.btn-mini{width:auto;margin:0;padding:5px 10px;border-radius:8px;background:rgba(14,14,13,.22);color:inherit;font-size:12px;font-weight:700}
.acc{border:1px solid var(--line);border-radius:12px;background:var(--night);margin-top:8px;overflow:hidden}
.acc summary{padding:11px 13px;font-weight:700;font-size:13px;cursor:pointer;list-style:none;display:flex;justify-content:space-between;align-items:center}
.acc summary::-webkit-details-marker{display:none}
.acc summary::after{content:'▸';color:var(--muted);transition:transform .2s}
.acc[open] summary::after{transform:rotate(90deg);color:var(--ink)}
.acc .acc-body{padding:0 13px 12px;font-size:13px;color:var(--muted);line-height:1.5}
.acc code{background:#2b2b29;color:var(--ink);padding:1px 5px;border-radius:5px;font-size:12px}
.doc-links{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}
.doc-links a{flex:1;min-width:120px;margin:0;padding:9px 10px;font-size:12px}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.m-nav{display:none}
@media(max-width:899px){
  body{padding:10px 10px calc(24px + env(safe-area-inset-bottom))}
  body.has-mnav{padding-bottom:calc(86px + env(safe-area-inset-bottom))}
  .topbar{padding:12px 14px;border-radius:16px;margin-bottom:12px}
  .topbar-brand h1{font-size:21px}
  .topbar-meta{font-size:12px;margin-top:3px}
  .btn-top-boot{padding:9px 13px;font-size:13px;border-radius:10px}
  .bios-grid,.setup-grid,.grid2{display:block}
  .card{padding:15px;border-radius:16px;margin-bottom:12px}
  .card h2{font-size:17px}
  input[type=text],input[type=password],input:not([type]),input[type=file]{font-size:16px;min-height:46px}
  .net{min-height:46px;font-size:15px}
  .m-pane{display:none}
  body[data-tab="status"] .m-pane[data-pane="status"],
  body[data-tab="ota"]    .m-pane[data-pane="ota"],
  body[data-tab="sys"]    .m-pane[data-pane="sys"],
  body[data-tab="docs"]   .m-pane[data-pane="docs"]{display:block}
  .m-nav{display:grid;grid-template-columns:repeat(4,1fr);gap:4px;position:fixed;left:0;right:0;bottom:0;z-index:80;padding:8px 8px calc(8px + env(safe-area-inset-bottom));background:rgba(14,14,13,.92);backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px);border-top:1px solid var(--line)}
  .m-nav button{margin:0;padding:7px 4px;border-radius:12px;background:transparent;color:var(--muted);font:700 11px/1.2 system-ui,sans-serif;display:flex;flex-direction:column;align-items:center;gap:3px}
  .m-nav button .ico{font-size:18px;line-height:1}
  .m-nav button[aria-selected="true"]{background:#2b2b29;color:var(--ink)}
}
)css";

// Начало страницы: общий стиль и шапка. Страница закрывается строкой kPageEnd.
String renderPageHead(const char* title,
                      const String& status,
                      const char* shellClass = "shell narrow",
                      const char* bodyAttrs = "",
                      const String& topActionHtml = "") {
    String html = F("<!DOCTYPE html><html lang='ru'><head><meta charset='utf-8'>"
                    "<meta name='viewport' content='width=device-width,initial-scale=1,viewport-fit=cover'><title>");
    html += title;
    html += F("</title><style>" LF_WEB_CSS);
    html += FPSTR(kBiosExtraCss);
    html += F(LF_WEB_SKIN "</style></head><body ");
    html += bodyAttrs;
    html += F("><div class='");
    html += shellClass;
    html += F("'><header class='topbar'><div class='topbar-brand'><h1>LIFEFRAME</h1>"
              "<div class='topbar-meta'><i id='net-dot' class='online-dot' aria-hidden='true'></i><span>");
    html += status;
    html += F(" &middot; BIOS ");
    html += AppConfig::BIOS_VERSION_STR;
    html += F("</span></div></div>");
    if (topActionHtml.length() > 0) {
        html += topActionHtml;
    }
    html += F("</header>");
    return html;
}

const char kPageEnd[] = "</div></body></html>";

String jsonEscape(const String& in) {
    String out;
    out.reserve(in.length() + 8);
    for (size_t i = 0; i < in.length(); ++i) {
        const char c = in[i];
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<uint8_t>(c) >= 0x20) out += c;
                break;
        }
    }
    return out;
}

// Страница ошибки обновления (GitHub или ручная загрузка). message должен быть предварительно экранирован через htmlEscape().
void sendErrorPage(const String& message, int httpStatus = 400) {
    String html = renderPageHead("LIFEFRAME BIOS — ошибка", "Обновление не удалось");
    html += F("<div class='card'><div class='err'>");
    html += message;
    html += F("</div><p class='sub'>BIOS не изменился.</p>"
              "<a class='btn' href='/'>Назад в BIOS</a></div>");
    html += kPageEnd;
    server.send(httpStatus, "text/html; charset=utf-8", html);
}

String scanNetworksHtml() {
    int count = WiFi.scanNetworks(false, false);
    if (count <= 0) {
        return F("<p class='sub'>Сети не найдены. Введите название вручную.</p>");
    }

    String html = F("<div class='nets'>");
    int shown = 0;
    for (int i = 0; i < count && shown < 12; ++i) {
        String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) {
            continue;
        }
        String esc = htmlEscape(ssid);
        html += F("<button type='button' class='net' onclick=\"document.getElementById('ssid').value=this.dataset.ssid;document.getElementById('pass').focus()\" data-ssid='");
        html += esc;
        html += F("'><span>");
        html += esc;
        html += F("</span><span class='rssi'>");
        html += String(WiFi.RSSI(i));
        html += F(" дБм</span></button>");
        ++shown;
    }
    html += F("</div>");
    WiFi.scanDelete();
    return html;
}

// Дата из поля <input type='date'>: ГГГГ-ММ-ДД.
bool parseBirthDate(const String& value, int& year, int& month, int& day) {
    if (sscanf(value.c_str(), "%d-%d-%d", &year, &month, &day) != 3) {
        return false;
    }
    if (year < 1900 || year > 2100 || month < 1 || month > 12 || day < 1) {
        return false;
    }
    const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return day <= days[month - 1] + (month == 2 && leap ? 1 : 0);
}

void sendSetupPage(const String& errorMsg = "") {
    String html = renderPageHead("LIFEFRAME BIOS — настройка Wi-Fi", "Настройка Wi-Fi", "shell setup-shell");

    if (errorMsg.length() > 0) {
        html += F("<div class='err'>");
        html += htmlEscape(errorMsg);
        html += F("</div>");
    }

    html += F("<p class='sub'><strong>Сверху прожитое, снизу эта неделя.</strong> Клетка — это неделя, квадрат — это день. Вы не тратите жизнь, вы её пишете.</p>");
    html += F("<form method='POST' action='/save'><input type='hidden' name='csrf_token' value='");
    html += DeviceAuth::getCsrfToken();
    html += F("'><div class='setup-grid'><div class='card'><h2><span class='step'>1</span>Выберите свою сеть</h2>"
              "<p class='sub'>Выберите домашнюю сеть из списка. Подходят только сети 2.4 ГГц.</p>");
    html += scanNetworksHtml();
    html += F(
        "<label for='ssid'>Название сети</label>"
        "<input id='ssid' name='ssid' required placeholder='Нажмите на сеть выше или введите'>"
        "<label for='pass'>Пароль Wi-Fi</label>"
        "<div class='pw-wrap'><input id='pass' name='pass' type='password'><button type='button' class='pw-eye' onclick=\"togglePw('pass',this)\" aria-label='Показать пароль'>👁</button></div>"
        "<a class='btn btn-sec' href='/'>Обновить список сетей</a>"
        "</div>"
        "<div class='card'><h2><span class='step'>2</span>Придумайте пароль устройства</h2>"
        "<p class='sub'>Это новый пароль, не от Wi-Fi. С ним вы будете открывать панель устройства. Логин: admin. Запишите его.</p>"
        "<label for='admpass'>Новый пароль, не меньше 8 символов</label>"
        "<div class='pw-wrap'><input id='admpass' name='admpass' type='password' minlength='8' required><button type='button' class='pw-eye' onclick=\"togglePw('admpass',this)\" aria-label='Показать пароль'>👁</button></div>"
    );
    if (!Storage::hasBirthDate()) {
        html += F("<label for='birth'>Дата рождения: с неё начинается сетка жизни</label>"
                  "<input id='birth' name='birth' type='date' min='1900-01-01' max='2100-12-31' required>"
                  "<input type='hidden' id='tz' name='tz'>");
    }
    html += F(
        "<button type='submit'>Подключить и сохранить</button>"
        "</div></div></form>"
        "<script>var z=document.getElementById('tz');if(z){var m={"
    );
    // Пояс берём из телефона по названию города.
    for (const TimeZones::Zone& zone : TimeZones::ALL) {
        html += String("'") + zone.posix + "':'" + zone.cities + "',";
    }
    html += F(
        "};var c=(Intl.DateTimeFormat().resolvedOptions().timeZone||'').split('/').pop();for(var k in m)if(m[k].split(' ').indexOf(c)>=0)z.value=k;}</script>"
        "<script>function togglePw(id,b){var e=document.getElementById(id);e.type=e.type==='password'?'text':'password';b.style.color=e.type==='text'?'var(--ink)':'var(--muted)';}</script>"
    );
    html += kPageEnd;
    server.send(200, "text/html; charset=utf-8", html);
}

// Плитка «подпись + значение» на странице статуса.
void addTile(String& html, const char* color, const char* label, const String& value, const char* id = "") {
    html += F("<div class='tile ");
    html += color;
    html += F("'><span>");
    html += label;
    html += F("</span><strong id='");
    html += id;
    html += F("'>");
    html += value;
    html += F("</strong></div>");
}

bool isOtaRolledBack() {
    const esp_partition_t* part = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr
    );
    if (!part) return false;
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    if (esp_ota_get_state_partition(part, &state) != ESP_OK) return false;
    return state == ESP_OTA_IMG_INVALID || state == ESP_OTA_IMG_ABORTED;
}

void sendStatusPage() {
    const bool appInstalled = hasValidAppInOta0();
    String topAction;
    if (appInstalled) {
        topAction = F("<form method='POST' action='/boot-app' style='margin:0'><input type='hidden' name='csrf_token' value='");
        topAction += DeviceAuth::getCsrfToken();
        topAction += F("'><button class='btn-top-boot' type='submit'>Запустить</button></form>");
    }
    String html = renderPageHead("LIFEFRAME BIOS — статус", "Устройство в сети", "shell", "class='has-mnav' data-tab='status'", topAction);

    if (isOtaRolledBack()) {
        html += F("<div class='err'><strong>Автоматический откат в BIOS:</strong> новое приложение в <code>ota_0</code> не подтвердило запуск и было отклонено. Установите рабочую версию приложения.</div>");
    }

    String appState = F("не установлено");
    String installedVer;
    if (appInstalled) {
        appState = Storage::loadInstalledAppVersion(installedVer) ? "v" + htmlEscape(installedVer)
                                                                  : String("установлено");
    }

    html += F("<div class='bios-grid'><div class='col'>"
              "<div class='card m-pane' data-pane='status'><h2>Приложение</h2><div class='tiles'>");
    addTile(html, appInstalled ? "lime" : "red", "Установлено", appState);
    addTile(html, "paper", "Контроллер", String(ESP.getChipModel()) + " · " + String(ESP.getCpuFreqMHz()) + " МГц");
    addTile(html, "", "Флеш-память", String(ESP.getFlashChipSize() / (1024 * 1024)) + " МБ");
    addTile(html, "", "Версия BIOS", String("v") + AppConfig::BIOS_VERSION_STR);
    html += F("</div>");
    if (appInstalled) {
        html += F("<form method='POST' action='/boot-app'><input type='hidden' name='csrf_token' value='");
        html += DeviceAuth::getCsrfToken();
        html += F("'><button type='submit'>Запустить сетку жизни</button></form>");
    }
    html += F("</div>");

    html += F("<div class='card m-pane' data-pane='ota'><h2>Обновление с GitHub</h2><p id='gh-info' class='sub'>Репозиторий: ");
    html += AppConfig::GITHUB_REPO;
    html += F(
        "</p>"
        "<button id='btn-gh-check' type='button' class='btn-sec' onclick='checkGithub(true)'>Проверить обновления на GitHub</button>"
        "<form id='gh-install-form' method='POST' action='/api/github/install' style='display:none' "
        "onsubmit=\"window._otaBusy=true;var b=document.getElementById('btn-gh-install');b.disabled=true;b.textContent='Скачивание и проверка SHA-256...';\">"
        "<input type='hidden' name='csrf_token' value='"
    );
    html += DeviceAuth::getCsrfToken();
    html += F(
        "'><button id='btn-gh-install' type='submit'>Установить по Wi-Fi</button>"
        "<button id='btn-gh-bios' type='submit' class='btn-sec' formaction='/api/github/install-bios'>Обновить BIOS</button>"
        "</form></div>"
        "<div class='card m-pane' data-pane='ota'><h2>Установка из файла</h2>"
        "<form id='ota-form' method='POST' action='/update?csrf_token="
    );
    html += DeviceAuth::getCsrfToken();
    html += F(
        "' enctype='multipart/form-data' onsubmit='return uploadBin(event)'>"
        "<label id='dropzone' class='dropzone' for='fw'>"
        "<strong id='fw-name'>Нажмите или перетащите .bin сюда</strong>"
        "<span id='fw-meta'>lifeframe-app-v….bin, до 2.37 МБ</span>"
        "</label>"
        "<input id='fw' name='firmware' type='file' accept='.bin' required hidden onchange='onPickBin()'>"
        "<div id='ota-prog' class='ota-prog'><span id='ota-pct' class='sub'>Загрузка: 0%</span><div class='meter'><i id='ota-bar' style='width:0%'></i></div></div>"
        "<button id='btn-ota' type='submit'>Загрузить и установить</button>"
        "</form></div>"
        "</div><div class='col'>"
        "<div class='card m-pane' data-pane='status'><h2>Сеть</h2><div class='tiles'>"
    );
    addTile(html, "cyan wide", "Сеть Wi-Fi", htmlEscape(WiFi.SSID()));
    html += F("<div class='tile wide'><span>Локальный адрес</span><div class='copy-row'><strong>http://");
    html += WiFi.localIP().toString();
    html += F("</strong><button type='button' class='btn-mini' onclick=\"copyText('http://");
    html += WiFi.localIP().toString();
    html += F("',this)\">Копировать</button></div></div>"
              "<div class='tile wide'><span>Адрес по имени</span><div class='copy-row'><strong>http://");
    const String host = Storage::loadHostname();
    html += host;
    html += F(".local</strong><button type='button' class='btn-mini' onclick=\"copyText('http://");
    html += host;
    html += F(".local',this)\">Копировать</button></div></div>"
              "</div></div>"
              "<div class='card m-pane' data-pane='sys'><h2>Ресурсы и управление</h2><div class='tiles'>"
              "<div class='tile'><span>Сигнал Wi-Fi</span><strong id='val-rssi'>");
    html += String(WiFi.RSSI()) + " дБм";
    html += F("</strong><div class='meter'><i id='bar-rssi' style='width:65%'></i></div></div>"
              "<div class='tile'><span>Свободная память</span><strong id='val-ram'>");
    html += String(ESP.getFreeHeap() / 1024) + " КБ";
    html += F("</strong><div class='meter'><i id='bar-ram' style='width:55%'></i></div></div>");
    addTile(html, "wide", "Время работы", String(millis() / 1000) + " с", "val-uptime");
    html += F(
        "</div><div class='grid2'>"
        "<form method='POST' action='/reboot'><input type='hidden' name='csrf_token' value='"
    );
    html += DeviceAuth::getCsrfToken();
    html += F(
        "'><button class='btn-sec' type='submit'>Перезагрузить</button></form>"
        "<form method='POST' action='/reset' onsubmit=\"return confirm('Стереть Wi-Fi и пароль устройства?')\">"
        "<input type='hidden' name='csrf_token' value='"
    );
    html += DeviceAuth::getCsrfToken();
    html += F(
        "'><button class='btn-danger' type='submit'>Сбросить Wi-Fi</button></form>"
        "</div></div>"
        "<div class='card m-pane' data-pane='docs'><h2>Памятка LIFEFRAME</h2>"
        "<p class='sub'>Всё главное о вашем экране простыми словами.</p>"
    );
    html += F(LF_WEB_MEMO);
    html += F(
        "<div class='doc-links'>"
        "<a class='btn btn-sec' href='https://github.com/sergey-sokulsky-dev/LIFEFRAME/blob/main/README.md' target='_blank' rel='noopener'>О проекте</a>"
        "<a class='btn btn-sec' href='https://github.com/"
    );
    html += AppConfig::GITHUB_REPO;
    html += F(
        "/blob/main/docs/TROUBLESHOOTING.md' target='_blank' rel='noopener'>Если что-то не так</a>"
        "</div></div></div></div>"
        "<nav class='m-nav' aria-label='Навигация BIOS'>"
        "<button type='button' data-tab-btn='status' aria-selected='true' onclick=\"setTab('status')\"><span class='ico'>🚀</span><span>Статус</span></button>"
        "<button type='button' data-tab-btn='ota' aria-selected='false' onclick=\"setTab('ota')\"><span class='ico'>⬇️</span><span>Прошивка</span></button>"
        "<button type='button' data-tab-btn='sys' aria-selected='false' onclick=\"setTab('sys')\"><span class='ico'>⚙️</span><span>Система</span></button>"
        "<button type='button' data-tab-btn='docs' aria-selected='false' onclick=\"setTab('docs')\"><span class='ico'>📖</span><span>Справка</span></button>"
        "</nav>"
        "<script>"
        "function copyText(txt,btn){"
        "if(navigator.clipboard){navigator.clipboard.writeText(txt).catch(function(){});}"
        "var old=btn.textContent;btn.textContent='Скопировано ✓';setTimeout(function(){btn.textContent=old;},1600);"
        "}"
        "function setTab(t){"
        "document.body.dataset.tab=t;"
        "document.querySelectorAll('.m-nav button[data-tab-btn]').forEach(function(b){"
        "b.setAttribute('aria-selected',String(b.dataset.tabBtn===t));"
        "});"
        "window.scrollTo({top:0,behavior:'smooth'});"
        "}"
        "function fmtUptime(s){"
        "var d=Math.floor(s/86400),h=Math.floor((s%86400)/3600),m=Math.floor((s%3600)/60),r=s%60;"
        "if(d>0)return d+' д '+h+' ч';if(h>0)return h+' ч '+(m<10?'0':'')+m+' м';"
        "if(m>0)return m+' м '+(r<10?'0':'')+r+' с';return r+' с';"
        "}"
        "function rssiMeta(dbm){"
        "if(dbm>=-58)return{l:'Отличный',p:100};if(dbm>=-70)return{l:'Хороший',p:75};"
        "if(dbm>=-80)return{l:'Средний',p:48};return{l:'Слабый',p:22};"
        "}"
        "function onPickBin(){"
        "var f=document.getElementById('fw').files[0];"
        "if(!f)return;"
        "document.getElementById('fw-name').textContent=f.name;"
        "var kb=Math.round(f.size/1024);"
        "var ok=/\\.bin$/i.test(f.name)&&f.size>1024&&f.size<=2490368;"
        "document.getElementById('fw-meta').textContent=ok?('Готов к прошивке · '+kb+' КБ'):('Проверьте файл: нужен .bin до 2432 КБ ('+kb+' КБ)');"
        "}"
        "(function(){var dz=document.getElementById('dropzone'),inp=document.getElementById('fw');"
        "if(!dz||!inp)return;"
        "['dragenter','dragover'].forEach(function(ev){dz.addEventListener(ev,function(e){e.preventDefault();dz.classList.add('over');});});"
        "['dragleave','drop'].forEach(function(ev){dz.addEventListener(ev,function(e){e.preventDefault();dz.classList.remove('over');});});"
        "dz.addEventListener('drop',function(e){if(e.dataTransfer&&e.dataTransfer.files.length){inp.files=e.dataTransfer.files;onPickBin();}});"
        "})();"
        "function uploadBin(e){"
        "var f=document.getElementById('fw').files[0];"
        "if(!f)return false;"
        "if(!/\\.bin$/i.test(f.name)){alert('Выберите файл прошивки с расширением .bin');return false;}"
        "if(f.size>2490368){alert('Файл слишком большой для раздела ota_0 (макс. 2.37 МБ).');return false;}"
        "e.preventDefault();window._otaBusy=true;"
        "var b=document.getElementById('btn-ota'),pr=document.getElementById('ota-prog'),pc=document.getElementById('ota-pct'),bar=document.getElementById('ota-bar');"
        "b.disabled=true;b.textContent='Прошивка...';pr.style.display='block';"
        "var fd=new FormData(document.getElementById('ota-form'));"
        "var xhr=new XMLHttpRequest();"
        "xhr.open('POST',document.getElementById('ota-form').action,true);"
        "xhr.upload.onprogress=function(ev){if(ev.lengthComputable){var p=Math.round(ev.loaded/ev.total*100);bar.style.width=p+'%';pc.textContent=p<100?('Загрузка: '+p+'%'):'Запись во Flash и проверка...';}};"
        "xhr.onload=function(){document.open();document.write(xhr.responseText);document.close();};"
        "xhr.onerror=function(){window._otaBusy=false;b.disabled=false;b.textContent='Загрузить и установить';pc.textContent='Ошибка соединения при загрузке.';};"
        "xhr.send(fd);return false;"
        "}"
        "function checkGithub(manual){"
        "var b=document.getElementById('btn-gh-check'),info=document.getElementById('gh-info'),"
        "frm=document.getElementById('gh-install-form'),ib=document.getElementById('btn-gh-install');"
        "if(manual){b.disabled=true;b.textContent='Проверяем GitHub...';}"
        "fetch('/api/github/check').then(function(r){return r.json();}).then(function(d){"
        "if(!d.ok){if(manual)info.textContent='Ошибка: '+(d.error||'неизвестно');frm.style.display='none';}"
        "else{"
        "var sz=d.size?(' ('+Math.round(d.size/1024)+' КБ)'):'';"
        "var app=!d.current||d.current!==d.version&&d.update_available;"
        "info.style.whiteSpace='pre-line';"
        "info.textContent='Приложение: у вас '+(d.current?'v'+d.current:'нет')+', в выпуске v'+d.version+sz+(app?' — новое':' — актуально')"
        "+'\\nBIOS: у вас v'+d.bios_current+', в выпуске '+(d.bios_version?'v'+d.bios_version+(d.bios_available?' — новый':' — актуально'):'нет');"
        "ib.textContent=d.update_available?'Обновить по Wi-Fi':'Переустановить приложение';"
        "var bb=document.getElementById('btn-gh-bios');"
        "bb.style.display=d.bios_version?'block':'none';"
        "bb.textContent=d.bios_available?'Обновить BIOS':'Переустановить BIOS';"
        "frm.style.display='block';"
        "}"
        "}).catch(function(){if(manual)info.textContent='Не удалось связаться с устройством.';})"
        ".finally(function(){if(manual){b.disabled=false;b.textContent='Проверить обновления на GitHub';}});"
        "}"
        "setTimeout(function(){checkGithub(false);},2000);"
        "setInterval(function(){"
        "if(window._otaBusy)return;"
        "fetch('/api/status').then(function(r){return r.json();}).then(function(d){"
        "var dot=document.getElementById('net-dot');if(dot)dot.classList.remove('warn');"
        "var rm=rssiMeta(d.rssi);"
        "var r=document.getElementById('val-rssi');if(r)r.textContent=rm.l+' ('+d.rssi+' дБм)';"
        "var br=document.getElementById('bar-rssi');if(br)br.style.width=rm.p+'%';"
        "var m=document.getElementById('val-ram');if(m)m.textContent=d.free_ram_kb+' КБ';"
        "var bm=document.getElementById('bar-ram');if(bm)bm.style.width=Math.min(100,Math.round(d.free_ram_kb/320*100))+'%';"
        "var u=document.getElementById('val-uptime');if(u)u.textContent=fmtUptime(d.uptime_s);"
        "}).catch(function(){var dot=document.getElementById('net-dot');if(dot)dot.classList.add('warn');});"
        "},2000);"
        "</script>"
    );
    html += kPageEnd;
    server.send(200, "text/html; charset=utf-8", html);
}

void sendRebootRedirectPage(const char* pageTitle,
                            const char* badgeText,
                            const char* heading,
                            const String& message);

void handleApiGithubCheck() {
    if (!DeviceAuth::requireAuth(server)) {
        return;
    }
    GithubOta::ReleaseInfo rel;
    String curVer;
    Storage::loadInstalledAppVersion(curVer);

    String json = "{";
    if (GithubOta::fetchLatestRelease(rel)) {
        bool avail = !hasValidAppInOta0() || curVer.length() == 0 || GithubOta::isNewerVersion(rel.version, curVer)
            || GithubOta::isNewBios(rel);
        json += "\"ok\":true,";
        json += "\"version\":\"" + jsonEscape(rel.version) + "\",";
        json += "\"size\":" + String(rel.size) + ",";
        json += "\"current\":\"" + jsonEscape(curVer) + "\",";
        json += "\"update_available\":" + String(avail ? "true" : "false") + ",";
        json += "\"bios_version\":\"" + jsonEscape(rel.biosVersion) + "\",";
        json += "\"bios_current\":\"" + String(AppConfig::BIOS_VERSION_STR) + "\",";
        json += "\"bios_available\":" + String(GithubOta::isNewBios(rel) ? "true" : "false");
    } else {
        json += "\"ok\":false,\"error\":\"" + jsonEscape(rel.error) + "\"";
    }
    json += "}";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json; charset=utf-8", json);
}

void handleApiGithubInstall() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    GithubOta::ReleaseInfo rel;
    String err;
    if (!GithubOta::fetchLatestRelease(rel)) {
        err = rel.error;
    } else if (GithubOta::isNewBios(rel)) {
        // После перезагрузки BIOS сначала обновит себя, потом поставит приложение.
        Storage::saveBiosRequest(rel.biosVersion);
        sendRebootRedirectPage("LIFEFRAME BIOS — обновление", "ОБНОВЛЕНИЕ", "Обновляем BIOS и приложение",
                               F("Это займёт несколько минут. Не отключайте питание."));
        delay(1000);
        ESP.restart();
    } else {
        GithubOta::installFromRelease(rel, err);
    }

    if (err.length() > 0) {
        sendErrorPage(htmlEscape(err));
        return;
    }

    String msg = F("Версия <strong>v");
    msg += htmlEscape(rel.version);
    msg += F("</strong> скачана с GitHub, проверена по SHA-256 и записана в <strong>ota_0</strong>. Переход на <strong>/</strong> произойдёт автоматически.");
    sendRebootRedirectPage("LIFEFRAME BIOS — Обновление установлено", "УСТАНОВЛЕНО", "Прошивка обновлена", msg);
    delay(1000);
    ESP.restart();
}

// Только BIOS: можно поставить и ту же версию заново. Приложение после этого скачается снова.
void handleApiBiosInstall() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    GithubOta::ReleaseInfo rel;
    if (!GithubOta::fetchLatestRelease(rel) || rel.biosVersion.length() == 0) {
        sendErrorPage(htmlEscape(rel.error.length() > 0 ? rel.error : String("В выпуске нет BIOS.")));
        return;
    }
    Storage::saveBiosBad(""); // человек просит сам: пробуем даже то, что раньше не запустилось
    Storage::saveBiosRequest(rel.biosVersion);
    sendRebootRedirectPage("LIFEFRAME BIOS — обновление BIOS", "ОБНОВЛЕНИЕ", "Обновляем BIOS",
                           F("Это займёт несколько минут. Не отключайте питание."));
    delay(1000);
    ESP.restart();
}

void handleApiStatus() {
    if (!DeviceAuth::requireAuth(server)) {
        return;
    }
    String json = "{";
    json += "\"mode\":\"bios\",";
    json += "\"csrf\":\"" + DeviceAuth::getCsrfToken() + "\",";
    json += "\"rssi\":" + String(WiFi.RSSI()) + ",";
    json += "\"free_ram_kb\":" + String(ESP.getFreeHeap() / 1024) + ",";
    json += "\"uptime_s\":" + String(millis() / 1000);
    json += "}";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

void handleSaveWifi() {
    // В домашней сети (STA) смена Wi-Fi/пароля требует авторизации; в режиме
    // точки доступа LIFEFRAME-Setup доступ защищён WPA2-паролем LF-XXXXXXXX.
    if (!apModeActive && !DeviceAuth::requireAuth(server)) {
        return;
    }
    if (!DeviceAuth::verifyCsrf(server)) {
        return;
    }
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    String admPass = server.arg("admpass");
    ssid.trim();

    if (ssid.length() == 0 || ssid.length() > 32) {
        sendSetupPage("Имя сети Wi-Fi (SSID) должно быть от 1 до 32 символов.");
        return;
    }
    if (pass.length() > 63) {
        sendSetupPage("Пароль Wi-Fi не должен превышать 63 символа.");
        return;
    }
    if (!DeviceAuth::isAdminPasswordLongEnough(admPass)) {
        sendSetupPage("Пароль администратора должен быть не короче 8 символов.");
        return;
    }

    int year = 0, month = 0, day = 0;
    const bool hasBirth = parseBirthDate(server.arg("birth"), year, month, day);
    if (server.arg("birth").length() > 0 && !hasBirth) {
        sendSetupPage("Проверьте дату рождения.");
        return;
    }

    Serial.printf("BIOS: testing Wi-Fi connection to '%s'...\n", ssid.c_str());
    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());

    unsigned long startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < 15000) {
        if (apModeActive) {
            dnsServer.processNextRequest();
        }
        delay(200);
    }

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("BIOS: Wi-Fi connection failed.");
        WiFi.disconnect(false);
        sendSetupPage("Не удалось подключиться к «" + ssid + "». Проверьте пароль и попробуйте снова.");
        return;
    }

    Storage::saveWifi(ssid, pass);
    DeviceAuth::setAdminPassword(admPass);
    if (hasBirth) {
        Storage::LifeConfig life;
        Storage::loadLifeConfig(life);
        life.birthYear = year;
        life.birthMonth = month;
        life.birthDay = day;
        if (TimeZones::isKnown(server.arg("tz").c_str())) {
            life.tz = server.arg("tz");
        }
        Storage::saveLifeConfig(life);
    }
    connectedSsid = ssid;
    connectedIp = WiFi.localIP().toString();
    Serial.printf("BIOS: connected! IP = %s\n", connectedIp.c_str());

    String html = renderPageHead("LIFEFRAME BIOS — подключено", "Wi-Fi сохранён");
    html += F("<div class='card'><h2>Подключено к «");
    html += htmlEscape(connectedSsid);
    html += F("»</h2><p class='sub'>Вернитесь в домашний Wi-Fi и откройте один из адресов.</p><div class='tiles' style='grid-template-columns:1fr'>");
    html += F("<div class='tile lime'><span>Адрес</span><strong>");
    html += Storage::loadHostname();
    html += F(".local</strong></div>");
    html += F("<div class='tile cyan'><span>Или по IP</span><strong>");
    html += connectedIp;
    html += F("</strong></div></div><p class='sub' style='margin-top:12px'>Временная сеть сейчас отключится. Дальше всё само: сетка жизни появится на экране через несколько минут.</p></div>");
    html += kPageEnd;
    server.send(200, "text/html; charset=utf-8", html);

    pendingFinishSetup = true;
    finishSetupAtMs = millis() + 1500;
}

void handleReboot() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    sendRebootRedirectPage(
        "LIFEFRAME BIOS — Перезагрузка",
        "ПЕРЕЗАГРУЗКА",
        "Перезагружаем устройство",
        F("Настройки Wi-Fi и прошивка сохранены. Страница обновится автоматически.")
    );
    delay(600);
    ESP.restart();
}

void handleResetWifi() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    server.send(200, "text/plain; charset=utf-8", "Wi-Fi и пароль сброшены. Перезагрузка в LIFEFRAME-Setup...");
    delay(400);
    Storage::clearWifi();
    Storage::clearAdminPass();
    Storage::clearApPasscode();
    ESP.restart();
}

void sendRebootRedirectPage(const char* pageTitle,
                            const char* badgeText,
                            const char* heading,
                            const String& message) {
    String html = renderPageHead(pageTitle, badgeText);
    html += F("<div class='card'><h2>");
    html += heading;
    html += F("</h2><p>");
    html += message;
    html += F("</p><p class='sub' id='redir-status'>Перезагрузка, экран обновляется около 20 секунд…</p>"
              "<a class='btn btn-sec' href='/'>Открыть сейчас</a></div>");
    html += F(
        "<script>"
        "var sec=0,st=document.getElementById('redir-status');"
        "setTimeout(function poll(){"
        "sec+=2;"
        "if(st)st.textContent='Ожидание запуска LIFEFRAME ('+sec+' с)...';"
        "fetch('/api/status',{cache:'no-store'}).then(function(r){"
        "if(r.ok||r.status===401){window.location.replace('/');}"
        "else{setTimeout(poll,2000);}"
        "}).catch(function(){setTimeout(poll,2000);});"
        "},4000);"
        "</script></div></body></html>"
    );
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/html; charset=utf-8", html);
}

void handleBootApp() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    const esp_partition_t* part = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr
    );
    if (!part || !hasValidAppInOta0()) {
        server.send(400, "text/plain; charset=utf-8", "В разделе ota_0 нет установленного приложения.");
        return;
    }

    esp_err_t err = esp_ota_set_boot_partition(part);
    if (err != ESP_OK) {
        server.send(500, "text/plain; charset=utf-8", "Не удалось переключить загрузку на ota_0.");
        return;
    }

    sendRebootRedirectPage(
        "LIFEFRAME BIOS — Запуск приложения",
        "ЗАПУСК ПРИЛОЖЕНИЯ",
        "Запускаем LIFEFRAME",
        F("Переключаемся на <strong>ota_0</strong>. Страница откроется автоматически.")
    );
    delay(1000);
    ESP.restart();
}

bool hasBinExtension(const String& filename) {
    String lower = filename;
    lower.toLowerCase();
    return lower.endsWith(".bin");
}

void handleOtaUpload() {
    HTTPUpload& upload = server.upload();

    if (upload.status == UPLOAD_FILE_START) {
        if (otaInProgress) {
            esp_ota_abort(otaHandle);
            otaInProgress = false;
        }
        otaSuccess = false;
        otaBytesWritten = 0;
        otaHttpStatus = 400;
        otaError = "";

        if (!DeviceAuth::isAuthenticated(server)) {
            otaHttpStatus = DeviceAuth::getLockoutRemainingSeconds(server) > 0 ? 429 : 401;
            otaError = "Требуется авторизация.";
            return;
        }
        if (!DeviceAuth::isCsrfValid(server)) {
            otaHttpStatus = 403;
            otaError = "Неверный или отсутствующий CSRF-токен.";
            return;
        }

        if (!hasBinExtension(upload.filename)) {
            otaError = "Разрешены только файлы прошивки .bin.";
            Serial.println("BIOS OTA: rejected non-.bin file.");
            return;
        }

        otaPartition = esp_partition_find_first(
            ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr
        );

        if (!otaPartition) {
            otaError = "Раздел ota_0 не найден.";
            Serial.println("BIOS OTA: ota_0 partition not found.");
            return;
        }

        Serial.printf("BIOS OTA: start upload '%s' -> ota_0 (max %lu bytes)\n",
                      upload.filename.c_str(),
                      (unsigned long)otaPartition->size);

        esp_err_t err = esp_ota_begin(otaPartition, OTA_SIZE_UNKNOWN, &otaHandle);
        if (err != ESP_OK) {
            otaError = String("Ошибка esp_ota_begin: ") + esp_err_to_name(err);
            Serial.println("BIOS OTA: " + otaError);
            return;
        }
        otaInProgress = true;
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        esp_task_wdt_reset();
        if (!otaInProgress) {
            return;
        }
        if (otaBytesWritten == 0 && upload.currentSize > 0 && upload.buf[0] != 0xE9) {
            otaError = "Некорректный заголовок прошивки ESP32 (неверный байт 0xE9).";
            Serial.println("BIOS OTA: " + otaError);
            esp_ota_abort(otaHandle);
            otaInProgress = false;
            return;
        }
        if (otaBytesWritten + upload.currentSize > otaPartition->size) {
            otaError = "Размер прошивки превышает раздел ota_0.";
            Serial.println("BIOS OTA: " + otaError);
            esp_ota_abort(otaHandle);
            otaInProgress = false;
            return;
        }
        esp_err_t err = esp_ota_write(otaHandle, upload.buf, upload.currentSize);
        if (err != ESP_OK) {
            otaError = String("Ошибка записи OTA: ") + esp_err_to_name(err);
            Serial.println("BIOS OTA: " + otaError);
            esp_ota_abort(otaHandle);
            otaInProgress = false;
            return;
        }
        otaBytesWritten += upload.currentSize;
    } else if (upload.status == UPLOAD_FILE_END) {
        if (!otaInProgress) {
            return;
        }
        otaInProgress = false;
        if (otaBytesWritten == 0) {
            esp_ota_abort(otaHandle);
            otaError = "Пустой файл прошивки.";
            Serial.println("BIOS OTA: empty file rejected.");
            return;
        }
        esp_err_t err = esp_ota_end(otaHandle);
        if (err != ESP_OK) {
            otaError = String("Повреждённый образ прошивки: ") + esp_err_to_name(err);
            Serial.println("BIOS OTA: " + otaError);
            return;
        }
        err = esp_ota_set_boot_partition(otaPartition);
        if (err != ESP_OK) {
            otaError = String("Не удалось активировать ota_0: ") + esp_err_to_name(err);
            Serial.println("BIOS OTA: " + otaError);
            return;
        }
        otaSuccess = true;
        Storage::clearBiosStage();
        Serial.printf("BIOS OTA: success! Wrote %u bytes to ota_0.\n", (unsigned)otaBytesWritten);
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (otaInProgress) {
            esp_ota_abort(otaHandle);
            otaInProgress = false;
        }
        otaError = "Загрузка прервана.";
        Serial.println("BIOS OTA: upload aborted.");
    }
}

void handleOtaDone() {
    if (!DeviceAuth::requireAuth(server)) {
        return;
    }
    if (!otaInProgress && otaError.length() == 0 && !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    if (!otaSuccess) {
        sendErrorPage(htmlEscape(otaError.length() > 0 ? otaError : String("Неизвестная ошибка загрузки.")), otaHttpStatus);
        return;
    }

    String msg = F("Записано ");
    msg += String(otaBytesWritten / 1024);
    msg += F(" КБ в <strong>ota_0</strong>. Переход на <strong>/</strong> произойдёт автоматически после запуска LIFEFRAME.");
    sendRebootRedirectPage("LIFEFRAME BIOS — Прошивка установлена", "УСТАНОВЛЕНО", "Прошивка установлена", msg);

    delay(1000);
    ESP.restart();
}

bool routesRegistered = false;

void startMdns() {
    MDNS.end();
    const String host = Storage::loadHostname();
    if (MDNS.begin(host.c_str())) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("BIOS: mDNS active -> http://%s.local\n", host.c_str());
    }
}

void ensureRoutesRegistered() {
    if (routesRegistered) {
        return;
    }
    routesRegistered = true;

    server.on("/", HTTP_GET, []() {
        if (apModeActive) {
            sendSetupPage();
        } else {
            if (!DeviceAuth::requireAuth(server)) {
                return;
            }
            sendStatusPage();
        }
    });
    server.on("/api/status", HTTP_GET, handleApiStatus);
    server.on("/api/github/check", HTTP_GET, handleApiGithubCheck);
    server.on("/api/github/install", HTTP_POST, handleApiGithubInstall);
    server.on("/api/github/install-bios", HTTP_POST, handleApiBiosInstall);
    server.on("/save", HTTP_POST, handleSaveWifi);
    server.on("/reboot", HTTP_POST, handleReboot);
    server.on("/reset", HTTP_POST, handleResetWifi);
    server.on("/boot-app", HTTP_POST, handleBootApp);
    server.on("/update", HTTP_POST, handleOtaDone, handleOtaUpload);
    static const char* kCollectHeaders[] = {"X-CSRF-Token", "Authorization"};
    server.collectHeaders(kCollectHeaders, 2);
    server.onNotFound([]() {
        if (apModeActive) {
            server.sendHeader("Location", String("http://") + WifiPortal::AP_IP + "/", true);
        } else {
            server.sendHeader("Location", "/", true);
        }
        server.send(302, "text/plain", "");
    });
    server.begin();
}

} // namespace

namespace WifiPortal {

void disableDisplay() {
    displayEnabled = false;
}

String getApPassword() {
    return DeviceAuth::getDevicePasscode();
}

bool connectSaved(const Storage::WifiCredentials& creds, uint32_t timeoutMs) {
    Serial.printf("BIOS: connecting to saved Wi-Fi '%s'...\n", creds.ssid.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(creds.ssid.c_str(), creds.password.c_str());

    unsigned long startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < timeoutMs) {
        delay(250);
    }

    if (WiFi.status() == WL_CONNECTED) {
        connectedSsid = creds.ssid;
        connectedIp = WiFi.localIP().toString();
        Serial.printf("BIOS: connected to '%s', IP = %s\n", connectedSsid.c_str(), connectedIp.c_str());
        return true;
    }

    Serial.println("BIOS: failed to connect to saved Wi-Fi.");
    WiFi.disconnect(true);
    return false;
}

void startSetupPortal() {
    apModeActive = true;
    pendingFinishSetup = false;

    WiFi.mode(WIFI_AP_STA);
    IPAddress apIp(192, 168, 4, 1);
    IPAddress netmask(255, 255, 255, 0);
    String apPass = getApPassword();
    WiFi.softAPConfig(apIp, apIp, netmask);
    WiFi.softAP(AP_SSID, apPass.c_str());

    dnsServer.start(kDnsPort, "*", apIp);
    ensureRoutesRegistered();

    Serial.printf("BIOS: setup portal active -> Wi-Fi '%s' (pass: %s), http://%s\n",
                  AP_SSID, apPass.c_str(), AP_IP);
}

void startStatusServer() {
    apModeActive = false;
    dnsServer.stop();
    startMdns();
    ensureRoutesRegistered();
    Serial.printf("BIOS: status web UI active -> http://%s (http://lifeframe.local)\n",
                  WiFi.localIP().toString().c_str());
}

void handleClient() {
    if (apModeActive) {
        dnsServer.processNextRequest();
    }
    server.handleClient();

    if (pendingFinishSetup && static_cast<long>(millis() - finishSetupAtMs) >= 0) {
        pendingFinishSetup = false;
        setupFinished = true;
        apModeActive = false;
        dnsServer.stop();
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);

        startMdns();
        if (displayEnabled) BiosDisplay::showConnected(connectedSsid.c_str(), connectedIp.c_str());
        ensureRoutesRegistered();
        Serial.printf("BIOS: switched to STA mode -> http://%s (http://lifeframe.local)\n",
                      connectedIp.c_str());
    }
}

bool hasApp() {
    return hasValidAppInOta0();
}

bool takeSetupFinished() {
    const bool finished = setupFinished;
    setupFinished = false;
    return finished;
}

bool isConnected() {
    return WiFi.status() == WL_CONNECTED;
}

} // namespace WifiPortal
