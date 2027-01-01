#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VENV_DIR="${ROOT_DIR}/.venv"
PIO_CORE_DIR="${ROOT_DIR}/.platformio"
DIST_DIR="${ROOT_DIR}/dist"

echo "=== LIFEFRAME: сборка приложения APP (.bin для OTA) ==="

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

APP_VERSION="$(sed -n 's/^app=//p' "${ROOT_DIR}/VERSION" | tr -d '[:space:]')"
export PLATFORMIO_CORE_DIR="${PIO_CORE_DIR}"

# 2. Очищаем старые .bin в dist/ и собираем [env:app]
if [[ -d "${DIST_DIR}" ]]; then
  echo "Удаляем старую сборку в dist/..."
  rm -rf "${DIST_DIR}"
fi
rm -f "${ROOT_DIR}/firmware/.pio/build/app/firmware.bin"

echo "Собираем LIFEFRAME APP v${APP_VERSION}..."
"${VENV_PIO}" run -d "${ROOT_DIR}/firmware" -e app

SRC_BIN="${ROOT_DIR}/firmware/.pio/build/app/firmware.bin"
if [[ ! -f "${SRC_BIN}" ]]; then
  echo "Ошибка: не найден собранный файл ${SRC_BIN}"
  exit 1
fi

# 3. Копируем готовый .bin в dist/
mkdir -p "${DIST_DIR}"
OUT_VER="${DIST_DIR}/lifeframe-app-v${APP_VERSION}.bin"
OUT_LATEST="${DIST_DIR}/lifeframe-app-latest.bin"

cp -f "${SRC_BIN}" "${OUT_VER}"
cp -f "${SRC_BIN}" "${OUT_LATEST}"

BIN_SIZE="$(wc -c < "${OUT_VER}" | tr -d '[:space:]')"

echo ""
echo "=== Готово! ==="
echo "Файл версии: ${OUT_VER}"
echo "Последний:   ${OUT_LATEST}"
echo "Размер:      ${BIN_SIZE} байт"
echo "Загрузите этот .bin через веб-панель BIOS или прямо из Live Studio (http://lifeframe.local)."
