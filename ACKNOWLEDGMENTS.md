# 🙏 Благодарности (Acknowledgments)

<p align="center"><img src="docs/line.svg" width="100%" alt=""></p>

<p align="center"><a href="docs/CONCEPT.md#чего-ожидать"><img src="docs/beta.svg" alt="Public Beta" height="28"></a></p>

> **Сверху прожитое, снизу эта неделя. Клетка — это неделя, квадрат — это день.**

*Ни одна строка не пишется в одиночку. В этих есть чужие идеи, чья-то помощь и открытый код, написанный незнакомыми людьми. Эта страница о них.*

> [← На главную](README.md) · [`docs/TECH_STACK.md`](docs/TECH_STACK.md) · [`docs/CONCEPT.md`](docs/CONCEPT.md#письмо-от-автора)

**LIFEFRAME** не появился бы без идей, инструментов и открытых библиотек, созданных другими людьми. Спасибо каждому из них:

---

## ✨ Идея и вдохновение
* Мысль смотреть на жизнь по неделям я узнал из эссе Тима Урбана [*«Your Life in Weeks»*](https://waitbutwhy.com/2014/05/life-weeks.html). То, как устроен экран LIFEFRAME, придумал сам.

## 🔤 Типографика и алгоритмы
* **Mozilla / Carrois — [Fira Sans](https://github.com/mozilla/Fira)** *(SIL Open Font License 1.1)* — за чёткий и выразительный шрифт с отличной кириллицей, из которого собраны растровые шрифты экрана (`tools/make_fonts.py`).
* **Howard Hinnant** — за лаконичный и точный григорианский алгоритм `days_from_civil`, лежащий в основе [`calendar.cpp`](firmware/src/app/calendar.cpp).

## 🛠 Железо, библиотеки и инструменты
* **[Waveshare](https://github.com/waveshareteam/e-Paper)** — за пример работы с панелью `7.5″ (B)`, по которому написан драйвер `common/epd75b`.
* **Adafruit (`Adafruit GFX Library`)** — за рисование фигур.
* Тексты лицензий: [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md).
* **Espressif Systems**, **Arduino-ESP32** и сообщество **[pioarduino](https://github.com/pioarduino/platform-espressif32)** — за поддержку RISC-V чипа `ESP32-C6` в PlatformIO.
* **Nabu Casa ([ESP Web Tools](https://esphome.github.io/esp-web-tools/))** — за возможность прошивать BIOS в один клик прямо из браузера без установки Python и PlatformIO.
* **PlatformIO**, **esptool** и **GitHub Actions / Pages** — за воспроизводимую сборку, автотесты и хостинг сайта.

## 🤖 Помощь в разработке
* **ИИ-помощник** — за помощь в разработке: от отладки прошивки и безопасности до документации и сайта.

---

<p align="center">
  <img src="docs/heart.svg" width="32" alt="♥"><br>
  <em>Спасибо всем, кто делится знаниями и делает технологии доступнее.</em><br>
  <sub><b>Sergey Sokulsky</b></sub>
</p>
