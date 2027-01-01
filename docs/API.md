# 📡 Справочник HTTP REST API

<p align="center"><img src="line.svg" width="100%" alt=""></p>

<p align="center"><a href="CONCEPT.md#чего-ожидать"><img src="beta.svg" alt="Public Beta" height="28"></a></p>

> **Сверху прожитое, снизу эта неделя. Клетка — это неделя, квадрат — это день.**

*Чтобы нарисовать ваш лист, плате нужно знать только, когда появилась первая строка. Всё остальное она отсчитывает сама, и разговор об этом не выходит за пределы дома.*

![Auth](https://img.shields.io/badge/Auth-HTTP_Digest_Auth-0e0e0d?style=for-the-badge)
![Lockout](https://img.shields.io/badge/Rate_Limit-3_Errors_%3D_30m_429-e0261c?style=for-the-badge)

> [← На главную](../README.md) · [`BIOS.md`](BIOS.md) · [`APP.md`](APP.md) · [`MANIFEST.md`](MANIFEST.md)

Все эндпоинты устройства работают на порту **`80`** (`http://lifeframe.local` или локальный IP).

---

<details>
<summary><b>📑 Содержание</b></summary>

- [1. Авторизация и коды ответов](#1-авторизация-и-коды-ответов)
- [2. Эндпоинты BIOS (`factory`)](#2-эндпоинты-bios-factory)
- [3. Эндпоинты LIFEFRAME App (`ota_0`)](#3-эндпоинты-lifeframe-app-ota_0)
- [4. Примеры запросов](#4-примеры-запросов)
- [5. Важно помнить](#5-важно-помнить)

</details>

## 1. Авторизация и коды ответов
* В домашней сети (`WIFI_STA`) все маршруты защищены **`HTTP Digest Auth`** (`admin` + ваш Admin Password). Обычный `Basic` не принимается.
* В режиме точки доступа **`LIFEFRAME-Setup`** (`192.168.4.1`) маршруты `/` и `/save` открыты после подключения по WPA2 (`LF-XXXXXXXX`).
* **`401 Unauthorized`** — запрашивает авторизацию.
* **`403 Forbidden`** — отсутствует или неверен `CSRF`-токен (`X-CSRF-Token` / `csrf_token`) на `POST`-запросе.
* **`429 Too Many Requests`** — включается на **30 минут** для адреса, с которого пришли 3 неверных пароля подряд (содержит заголовок `Retry-After`).

---

## 2. Эндпоинты **BIOS** (`factory`)

| Маршрут | Метод | Назначение и ответ |
| :--- | :---: | :--- |
| `/` | `GET` | Страница настройки Wi-Fi (AP) или панель статуса BIOS (STA) |
| `/save` | `POST` | Параметры: `ssid`, `pass`, `admpass` (≥ 8 симв.). Проверяет Wi-Fi (`15 с`) и сохраняет в `NVS` |
| `/api/status` | `GET` | JSON: `{"mode": "bios", "csrf": "...", "rssi": -58, "free_ram_kb": 184, "uptime_s": 42}` |
| `/api/github/check` | `GET` | JSON: `{"ok": true, "version": "0.1.0", "size": 1456256, "current": "0.1.0", "update_available": false}` |
| `/api/github/install` | `POST` | Скачивает `.bin` из `manifest.json`, проверяет `0xE9` + `SHA-256`, пишет в `ota_0` и перезагружает плату |
| `/api/github/install-bios` | `POST` | Поставить BIOS из последнего выпуска (новый или тот же заново), затем приложение |
| `/update` | `POST` | `multipart/form-data` потоковая загрузка `.bin` в `ota_0` |
| `/boot-app` | `POST` | Переключает `otadata` на `ota_0` и перезагружает в App |
| `/reboot` | `POST` | Мягкая перезагрузка устройства без сброса Wi-Fi и настроек |
| `/reset` | `POST` | Очищает Wi-Fi, Admin Password и пароль точки доступа (`ap_pass`) из `NVS` и перезагружает в `LIFEFRAME-Setup` |

---

## 3. Эндпоинты **LIFEFRAME App** (`ota_0`)

| Маршрут | Метод | Назначение и ответ |
| :--- | :---: | :--- |
| `/` | `GET` | Одностраничная **Live Studio** (HTML + `1:1` `<canvas>` превью) |
| `/api/config` | `GET` | JSON текущей конфигурации и даты устройства: `ver`, `ip`, `host`, `by`, `bm`, `bd`, `tz`, `tzauto` (пояс определён сам), `clock` (время известно), `pwr` (режим питания сейчас, только чтение), `hour`, `upd`, `ty`, `tm`, `td` |
| `/api/config` | `POST` | Сохраняет настройки (`by`, `bm`, `bd`, `tz`, `hour`, `upd`; `tz` принимается, только если пояс не определён сам) в `NVS` (с `CSRF`-токеном), применяет `TZ` и перерисовывает E-Paper |
| `/api/config/reset` | `POST` | Сбрасывает настройки экрана до заводских (`LifeConfig{}`), сохраняет Wi-Fi и пароль, перерисовывает E-Paper |
| `/api/time` | `POST` | `epoch`: время в секундах Unix, если NTP недоступен (2025–2100) |
| `/api/status` | `GET` | JSON: `{"mode": "app", "rssi": -61, "battery_available": true, "battery_percent": 94, "battery_mv": 4050, "battery_est_min": 564, "battery_state": "discharging", "battery_label": "от АКБ", "free_ram_kb": 212, "uptime_s": 1205}` |
| `/api/github/check` | `GET` | Проверка новой версии в GitHub Releases (`manifest.json`) |
| `/api/update/install` | `POST` | Установить свежий выпуск сейчас (через BIOS) |
| `/api/host` | `POST` | `name`: новое имя в сети (`a-z`, `0-9`, дефис) |
| `/api/password` | `POST` | `password`: новый пароль (не короче 8 символов); устройство проверяет длину и сохраняет только Digest-хеш |
| `/refresh` | `POST` | Принудительная перерисовка E-Paper (302 редирект на `/`) |
| `/enter-bios` | `POST` | Переключает `otadata` на `factory`, перезагружает в BIOS и автоматически возвращает браузер на `/` |

---

## 4. Примеры запросов

Замените `ПАРОЛЬ` на пароль устройства. Не оставляйте его в скриптах, которые видят другие.

```bash
# состояние устройства
curl --digest -u admin:ПАРОЛЬ http://lifeframe.local/api/status

# текущие настройки приложения
curl --digest -u admin:ПАРОЛЬ http://lifeframe.local/api/config

```

## 5. Важно помнить

> [!CAUTION]
> Связь идёт по обычному HTTP внутри вашей сети. `POST`-запросы защищены `CSRF`-токеном (`X-CSRF-Token` или `csrf_token`), который выдаётся на веб-странице устройства и меняется после перезагрузки. Не пробрасывайте порт 80 в интернет.

* После трёх неверных паролей подряд этот адрес блокируется на 30 минут.
* `POST`-запросы меняют состояние устройства: не повторяйте их без необходимости.
* `free_ram_kb`, `rssi` и `uptime_s` удобны для диагностики.

---

<p align="center">
  <img src="heart.svg" width="32" alt="♥"><br>
  <em>Приятных запросов. Берегите пароль.</em><br>
  <sub><b>С любовью, Сергей</b></sub>
</p>

---

<div align="center">

[← APP](APP.md) · [📚 Все документы](README.md) · [MANIFEST →](MANIFEST.md)

</div>
