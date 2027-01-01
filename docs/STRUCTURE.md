# 🗂 Структура проекта LIFEFRAME

<p align="center"><img src="line.svg" width="100%" alt=""></p>

<p align="center"><a href="CONCEPT.md#чего-ожидать"><img src="beta.svg" alt="Public Beta" height="28"></a></p>

> **Сверху прожитое, снизу эта неделя. Клетка — это неделя, квадрат — это день.**

*Большое складывается из малого, как лист из недель. Эта карта показывает, где что лежит.*

![Architecture](https://img.shields.io/badge/Architecture-BIOS_%2B_App_OTA-0e0e0d?style=for-the-badge)
![Files](https://img.shields.io/badge/Docs-Guides-e0261c?style=for-the-badge)

> [← На главную](../README.md) · [`BIOS.md`](BIOS.md) · [`APP.md`](APP.md) · [`HARDWARE.md`](HARDWARE.md) · [`MANIFEST.md`](MANIFEST.md)

> [!TIP]
> **С чего начать:** `./setup.sh` → `./flash_bios.sh` → настройка с телефона. Приложение установится само; свою сборку (`./build_app.sh`) можно загрузить на `http://lifeframe.local`.

---

<details>
<summary><b>📑 Содержание</b></summary>

- [Как ориентироваться в проекте](#как-ориентироваться-в-проекте)
- [📁 Дерево репозитория](#-дерево-репозитория)
- [🧠 Архитектура взаимодействия](#-архитектура-взаимодействия)
- [📦 Назначение разделов](#-назначение-разделов)
- [🔑 Ключевые файлы подробнее](#-ключевые-файлы-подробнее)
- [🔄 Путь одного изменения](#-путь-одного-изменения)

</details>

## Как ориентироваться в проекте

* Хотите **пользоваться** устройством — читайте `docs/USER_GUIDE.md`.
* Хотите **собрать** — `docs/HARDWARE.md`, затем `docs/BIOS.md`.
* Хотите **изменить картинку на экране** — файл `firmware/src/app/app_display.cpp`.
* Хотите **изменить расчёты** — `firmware/src/app/calendar.cpp`.
* Хотите **изменить, когда экран темнеет** — `firmware/src/app/sun.h`.
* Хотите **изменить Live Studio** — `firmware/src/app/app_web.cpp`.
* Хотите **изменить сайт** — `site/index.html` (разметка), `site/app.css` (вид) и `site/app.js` (поведение).

Превью в Live Studio и на сайте повторяет отрисовку экрана функцией `drawPoster` на JavaScript (`tools/poster.js`), её копии лежат в `app_web.cpp` и `site/poster.js`. Если меняете макет в `app_display.cpp`, поправьте их все, иначе превью разойдётся с экраном.

---

## 📁 Дерево репозитория

```text
LIFEFRAME/
├── .github/
│   ├── ISSUE_TEMPLATE/        # Шаблоны Issues (хочу такой, баг, идея, сборка)
│   ├── PULL_REQUEST_TEMPLATE.md
│   └── workflows/
│       └── lifeframe.yml      # Всё делает GitHub: тесты, сборка, выпуск, сайт
├── .gitignore
├── LICENSE                    # Открытый код для проверки; запрет изменений и продажи
├── THIRD_PARTY_LICENSES.md    # Лицензии шрифтов, библиотек и стороннего кода
├── README.md                  # Главная страница проекта
├── CODE_OF_CONDUCT.md         # Кодекс поведения сообщества
├── ACKNOWLEDGMENTS.md         # Благодарности (авторы идей, шрифтов и библиотек)
├── CONTRIBUTING.md            # Как помочь проекту
├── SECURITY.md                # Политика безопасности и приватности
├── VERSION                    # Версии приложения и BIOS (app=, bios=)
├── CHANGELOG.md               # История изменений
├── setup.sh                   # Развёртывание .venv + .platformio + IDE
├── flash_bios.sh              # Прошивка BIOS в factory (0x10000)
├── build_app.sh               # Сборка .bin для OTA в dist/
├── clean.sh                   # Очистка временных папок перед Git
├── Makefile                   # Единые команды make
├── cad/
│   ├── README.md              # Описание 3D-печатного корпуса epaper_case_75
│   └── 0.1.0/                 # Версия v0.1.0:
│       ├── epaper_case_75+Drawing.f3z # Архив Autodesk Fusion (модель + чертёж)
│       ├── epaper_case_75.f3d # Исходник модели Autodesk Fusion
│       ├── Body1.stl          # Основной корпус
│       ├── Body13.stl         # Задняя крышка
│       └── Body22.stl         # Внутренний каркас-органайзер
├── tools/
│   ├── make_fonts.py          # Генератор шрифтов экрана из Fira Sans
│   ├── poster.js              # Отрисовка экрана на JavaScript для превью
│   └── release_notes.sh       # Извлечение описания выпуска из CHANGELOG.md
├── docs/
│   ├── README.md              # Центр документации
│   ├── DESIGN.md              # Дизайн-система
│   ├── DEVELOPMENT.md         # Сборка и проверка
│   ├── GLOSSARY.md            # Словарь
│   ├── API.md                 # Справочник HTTP REST API (BIOS + App)
│   ├── APP.md                 # Основное приложение и Live Studio
│   ├── ASSEMBLY.md            # Пошаговая физическая сборка железа
│   ├── BIOS.md                # Ядро BIOS и Flash
│   ├── CONCEPT.md             # Идея, ритуалы, письмо, чего ожидать
│   ├── HELP.md                # Помощь и поддержка проекта
│   ├── FAQ.md                 # Частые вопросы пользователей
│   ├── HARDWARE.md            # Контроллер, E-Paper, S1/S2 и GPIO
│   ├── MANIFEST.md            # Спецификация manifest.json и GitHub OTA
│   ├── ROADMAP.md             # Этапы разработки
│   ├── STRUCTURE.md           # Этот файл
│   ├── TECH_STACK.md          # Полный список всех технологий проекта
│   ├── TROUBLESHOOTING.md     # Диагностика и решение проблем
│   ├── USER_GUIDE.md          # Пошаговое руководство пользователя
│   └── screen.png, *.svg      # Картинка экрана и значки для README
├── site/
│   ├── index.html             # Главная страница для GitHub Pages
│   ├── app.css, app.js        # Вид и поведение главной страницы
│   ├── poster.js              # Отрисовка экрана для примерки на сайте
│   ├── book.html, book.js, book.css  # Книга о неделях и внимании
│   ├── privacy.html           # Приватность
│   ├── license.html           # Текст лицензии
│   ├── 404.html               # Страница «не найдено»
│   ├── pages.css              # Стиль служебных страниц
│   ├── book-life.js           # Книга: жизнь в клетках, крупный текст, стрелки
│   ├── favicon.svg            # Значок вкладки
│   ├── video.mp4, video.jpg   # Ролик на 36 секунд и его обложка
│   ├── video-demo.mp4, .jpg   # Демонстрация: сборка и запуск, 2 мин 40 с
│   ├── photo/                 # 3D-визуализации устройства для сайта и README
│   ├── og.jpg                 # Картинка, которую показывают ссылки на сайт
│   └── robots.txt, sitemap.xml
└── firmware/
    ├── platformio.ini         # Конфигурация [env:bios] и [env:app]
    ├── partitions.csv         # Разметка 4 МБ Flash
    ├── scripts/
    │   ├── version.py         # Читает VERSION и передаёт версии в сборку
    │   └── bios_guard.py      # Проверка размера factory и защита от Upload в ota_0
    ├── test/
    │   └── test_calendar.cpp  # Автотесты календаря (make test)
    ├── include/
    │   ├── board_pins.h       # Распиновка SEENGREAT ESP32-C6
    │   └── app_config.h       # APP_NAME, GITHUB_REPO; версии берутся из VERSION
    └── src/
        ├── common/            # Общие модули (storage, device_auth, github_ota, github_ca, epd75b, lf_fonts, lf_text, timezones, web_theme)
        ├── bios/              # BIOS (main, bios_display, wifi_portal, qr_mini)
        └── app/               # Приложение LIFEFRAME (main, calendar, sun, battery_monitor, app_display, app_web)
```

---

## 🧠 Архитектура взаимодействия

```mermaid
%%{init: {"theme":"base","themeVariables":{"fontSize":"15px","primaryColor":"#efeee8","primaryTextColor":"#0e0e0d","primaryBorderColor":"#92918e","lineColor":"#92918e","textColor":"#0e0e0d","edgeLabelBackground":"#efeee8","clusterBkg":"transparent","clusterBorder":"#92918e","titleColor":"#92918e"},"flowchart":{"curve":"basis","nodeSpacing":36,"rankSpacing":48}}}%%
flowchart TB
    subgraph BIOS["BIOS · firmware/src/bios"]
        direction LR
        BM["<b>main</b><br/>старт, кнопка BOOT"]
        BW["<b>wifi_portal</b><br/>настройка, установка"]
        BD["<b>bios_display</b><br/>статус и QR"]
    end

    subgraph APP["App · firmware/src/app"]
        direction LR
        AM["<b>main</b><br/>время, сон, watchdog"]
        AW["<b>app_web</b><br/>Live Studio"]
        AD["<b>app_display</b><br/>сетка жизни"]
        CA["<b>calendar</b><br/>счёт недель"]
        SU["<b>sun</b><br/>закат и восход"]
        BA["<b>battery_monitor</b><br/>заряд"]
    end

    subgraph COMMON["Общий код · firmware/src/common"]
        direction LR
        ST[("<b>storage</b><br/>NVS")]
        AU["<b>device_auth</b><br/>вход и блокировка"]
        OT["<b>github_ota</b><br/>HTTPS, SHA-256"]
    end

    BIOS ==> COMMON
    APP ==> COMMON

    class BM,BW,BD bios
    class AM,AW,AD,CA,BA app
    class ST,AU,OT step
    classDef bios fill:#0e0e0d,stroke:#92918e,stroke-width:2px,color:#efeee8
    classDef app fill:#e0261c,stroke:#e0261c,stroke-width:2px,color:#efeee8
    classDef step fill:#efeee8,stroke:#92918e,color:#0e0e0d
    classDef ask fill:#efeee8,stroke:#e0261c,stroke-width:2px,color:#0e0e0d
```

---

## 📦 Назначение разделов

### Корень и автоматизация
* **`.github/workflows/lifeframe.yml`** — тесты, сборка обеих прошивок, выпуск при новом номере в `VERSION` и публикация сайта.
* **`setup.sh`, `flash_bios.sh`, `build_app.sh`, `clean.sh`, `Makefile`** — полный цикл сборки, прошивки BIOS (`factory`) и упаковки `.bin` для OTA (`ota_0`).
* **`VERSION`, `CHANGELOG.md`, `LICENSE`** — версионирование и лицензия проекта.

### Временные локальные папки *(создаются автоматически, в Git не попадают)*
* **`.venv/`**, **`.platformio/`**, **`firmware/.pio/`**, **`dist/`**, **`.vscode/`**, **`.clangd`**, **`compile_commands.json`**, **`.cache/`** — полностью удаляются скриптом `./clean.sh`.

---

## 🔑 Ключевые файлы подробнее

| Файл | За что отвечает |
| :--- | :--- |
| `common/epd75b.*` | Драйвер трёхцветного экрана 7.5″ |
| `common/lf_text.h`, `common/lf_fonts.h` | Текст с кириллицей на E-Paper |
| `common/web_theme.h` | Общее оформление веб-страниц BIOS и App |
| `common/storage.*` | Чтение и запись настроек в `NVS` |
| `common/device_auth.*` | Пароль, вход в панель, блокировка |
| `common/github_ota.*` | Чтение манифеста, скачивание и проверка файла |
| `bios/wifi_portal.*` | Настройка Wi-Fi, панель BIOS, загрузка `.bin` |
| `bios/bios_display.*` | Экраны настройки и статуса |
| `bios/qr_mini.h` | Генерация QR-кода без сторонних библиотек |
| `app/main.cpp` | Запуск, время, ежедневное обновление |
| `app/calendar.*` | Возраст, положение красной клетки и день |
| `app/sun.h` | Закат и восход для места, где стоит устройство |
| `app/app_display.*` | Отрисовка сетки на E-Paper |
| `app/app_web.*` | Live Studio и её HTTP-маршруты |

---

## 🔄 Путь одного изменения

| Хотите изменить | Где править | Что проверить |
| :--- | :--- | :--- |
| Макет экрана | `app_display.cpp`, `tools/poster.js` и копии в `app_web.cpp` и `site/poster.js` | превью совпадает с экраном |
| Подсчёт недель | `calendar.cpp` и `tools/poster.js` | клетки совпадают с экраном |
| Шрифт | `tools/make_fonts.py`, затем новый `lf_fonts.h` | кириллица читается |
| Стиль страниц устройства | `common/web_theme.h` | обе прошивки собираются |
| Тексты документации | `docs/` | ссылки открываются |

---

<p align="center">
  <img src="heart.svg" width="32" alt="♥"><br>
  <em>Добро пожаловать внутрь проекта.</em><br>
  <sub><b>С любовью, Сергей</b></sub>
</p>

---

<div align="center">

[← MANIFEST](MANIFEST.md) · [📚 Все документы](README.md) · [TECH_STACK →](TECH_STACK.md)

</div>
