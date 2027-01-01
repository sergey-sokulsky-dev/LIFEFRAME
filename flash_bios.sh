#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VENV_DIR="${ROOT_DIR}/.venv"
PIO_CORE_DIR="${ROOT_DIR}/.platformio"

MODE=""
for arg in "$@"; do
  case "${arg}" in
    --clean)
      MODE="clean"
      ;;
    --keep)
      MODE="keep"
      ;;
    -h|--help)
      echo "Использование: ./flash_bios.sh [--keep | --clean]"
      echo "  (без флагов) — интерактивный выбор режима внутри скрипта"
      echo "  --keep       — обновить BIOS в factory (0x10000), сохранив Wi-Fi и Admin Password в NVS"
      echo "  --clean      — полная очистка Flash (удаляет Wi-Fi, Admin Password и ota_0) + чистая установка BIOS"
      exit 0
      ;;
    *)
      echo "Неизвестный аргумент: ${arg}"
      echo "Используйте --keep, --clean или --help."
      exit 1
      ;;
  esac
done

echo "=== LIFEFRAME: сборка и прошивка BIOS (factory) ==="

if [[ -z "${MODE}" ]]; then
  echo ""
  echo "Выберите режим прошивки BIOS:"
  echo "  1) Быстрая прошивка (сохраняет Wi-Fi и Admin Password в NVS) [по умолчанию]"
  echo "  2) Чистая заводская прошивка (стирает всё: Wi-Fi, Admin Password, NVS, ota_0)"
  read -r -p "Ваш выбор [1/2]: " choice
  case "${choice:-1}" in
    1) MODE="keep" ;;
    2) MODE="clean" ;;
    *)
      echo "Неверный выбор: ${choice}. Введите 1 или 2."
      exit 1
      ;;
  esac
fi

# 1. Если окружение ещё не развёрнуто — запускаем setup.sh автоматически
if [[ ! -x "${VENV_DIR}/bin/pio" && ! -x "${VENV_DIR}/Scripts/pio.exe" ]]; then
  echo "Локальное окружение не найдено. Запускаем setup.sh..."
  "${ROOT_DIR}/setup.sh"
fi

if [[ -x "${VENV_DIR}/bin/pio" ]]; then
  VENV_PIO="${VENV_DIR}/bin/pio"
else
  VENV_PIO="${VENV_DIR}/Scripts/pio.exe"
fi

if [[ -x "${PIO_CORE_DIR}/penv/bin/esptool" ]]; then
  ESPTOOL="${PIO_CORE_DIR}/penv/bin/esptool"
elif [[ -x "${PIO_CORE_DIR}/penv/Scripts/esptool.exe" ]]; then
  ESPTOOL="${PIO_CORE_DIR}/penv/Scripts/esptool.exe"
else
  echo "Ошибка: esptool не найден в ${PIO_CORE_DIR}/penv."
  exit 1
fi

BIOS_VERSION="$(sed -n 's/^bios=//p' "${ROOT_DIR}/VERSION" | tr -d '[:space:]')"
export PLATFORMIO_CORE_DIR="${PIO_CORE_DIR}"

# 2. Собираем BIOS ([env:bios])
echo "Собираем BIOS v${BIOS_VERSION}..."
"${VENV_PIO}" run -d "${ROOT_DIR}/firmware" -e bios

BUILD_DIR="${ROOT_DIR}/firmware/.pio/build/bios"

# 3. Прошивка за один вызов esptool (без повторного переподключения к USB-Serial)
if [[ "${MODE}" == "clean" ]]; then
  echo "Режим 2 (чистая установка): стираем весь Flash и прошиваем BIOS в factory (0x10000)..."
  "${ESPTOOL}" --chip esp32c6 --baud 460800 write-flash --erase-all \
    0x0000 "${BUILD_DIR}/bootloader.bin" \
    0x8000 "${BUILD_DIR}/partitions.bin" \
    0x10000 "${BUILD_DIR}/firmware.bin"
else
  echo "Режим 1 (быстрая прошивка): сохраняем Wi-Fi в NVS, сбрасываем otadata и прошиваем BIOS в factory (0x10000)..."
  OTADATA_BLANK="${BUILD_DIR}/otadata_blank.bin"
  if [[ -x "${VENV_DIR}/bin/python" ]]; then
    VENV_PYTHON="${VENV_DIR}/bin/python"
  else
    VENV_PYTHON="${VENV_DIR}/Scripts/python.exe"
  fi
  "${VENV_PYTHON}" -c "import sys; open(sys.argv[1], 'wb').write(b'\xff' * 0x2000)" "${OTADATA_BLANK}"
  "${ESPTOOL}" --chip esp32c6 --baud 460800 write-flash \
    0x0000 "${BUILD_DIR}/bootloader.bin" \
    0x8000 "${BUILD_DIR}/partitions.bin" \
    0xe000 "${OTADATA_BLANK}" \
    0x10000 "${BUILD_DIR}/firmware.bin"
fi

echo ""
echo "=== BIOS успешно прошит! ==="
if [[ "${MODE}" == "clean" ]]; then
  echo "Чистая установка завершена. Дальше кабель не нужен:"
  echo "  1. Подключите телефон/ПК к Wi-Fi: LIFEFRAME-Setup (пароль LF-XXXXXXXX указан на экране E-Paper)"
  echo "  2. Откройте в браузере:           http://192.168.4.1"
  echo "  3. Выберите домашний Wi-Fi, введите его пароль и задайте свой Admin Password."
  echo "  4. Дальше веб-панель: http://lifeframe.local (логин admin)."
else
  echo "Wi-Fi и Admin Password в NVS сохранены — плата подключится сама."
  echo "Веб-панель: http://lifeframe.local (логин admin)."
fi
