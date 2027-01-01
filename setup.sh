#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VENV_DIR="${ROOT_DIR}/.venv"
PIO_CORE_DIR="${ROOT_DIR}/.platformio"

# Задаём локальный PIO Core сразу, чтобы pio ни разу не обращался к ~/.platformio
mkdir -p "${PIO_CORE_DIR}"
export PLATFORMIO_CORE_DIR="${PIO_CORE_DIR}"

echo "=== LIFEFRAME: развёртывание локального окружения ==="
echo "Папка проекта: ${ROOT_DIR}"

# 1. Находим Python 3 (python3 на macOS/Linux, python на Windows)
PYTHON_BIN=""
if command -v python3 >/dev/null 2>&1 && python3 -c "import sys; sys.exit(0 if sys.version_info.major == 3 else 1)" >/dev/null 2>&1; then
  PYTHON_BIN="python3"
elif command -v python >/dev/null 2>&1 && python -c "import sys; sys.exit(0 if sys.version_info.major == 3 else 1)" >/dev/null 2>&1; then
  PYTHON_BIN="python"
else
  echo "Ошибка: Python 3 не найден. Установите Python 3 и повторите запуск."
  exit 1
fi

# 2. Создаём виртуальное окружение .venv внутри проекта
if [[ ! -d "${VENV_DIR}" ]]; then
  echo "Создаём .venv..."
  if ! "${PYTHON_BIN}" -m venv "${VENV_DIR}"; then
    echo "Ошибка: не удалось создать .venv (на Linux может потребоваться пакет python3-venv)."
    exit 1
  fi
else
  echo "Окружение .venv уже существует."
fi

# Выбираем путь к python/pip внутри .venv (учитывая macOS/Linux и Git Bash на Windows)
if [[ -x "${VENV_DIR}/bin/python" ]]; then
  VENV_PYTHON="${VENV_DIR}/bin/python"
  VENV_PIO="${VENV_DIR}/bin/pio"
elif [[ -x "${VENV_DIR}/Scripts/python.exe" ]]; then
  VENV_PYTHON="${VENV_DIR}/Scripts/python.exe"
  VENV_PIO="${VENV_DIR}/Scripts/pio.exe"
else
  echo "Ошибка: не найден python внутри ${VENV_DIR}."
  exit 1
fi

# 3. Устанавливаем PlatformIO строго внутрь .venv
if [[ ! -x "${VENV_PIO}" ]]; then
  echo "Устанавливаем PlatformIO в .venv..."
  "${VENV_PYTHON}" -m pip install --upgrade pip
  "${VENV_PYTHON}" -m pip install platformio==6.2.0
fi

PIO_VERSION="$("${VENV_PIO}" --version)"
echo "Локальный PIO Core: ${PLATFORMIO_CORE_DIR}"
echo "Версия PlatformIO:  ${PIO_VERSION}"

# 4. Проверяем наличие ключевых файлов проекта и предзагружаем зависимости
REQUIRED_FILES=(
  "VERSION"
  "firmware/platformio.ini"
  "Makefile"
)

for rel_path in "${REQUIRED_FILES[@]}"; do
  if [[ ! -f "${ROOT_DIR}/${rel_path}" ]]; then
    echo "Ошибка: не найден файл ${rel_path}. Убедитесь, что репозиторий склонирован полностью."
    exit 1
  fi
done

echo "Все ключевые файлы проекта на месте. Предзагружаем платформу ESP32-C6 и библиотеки..."
"${VENV_PIO}" pkg install -d "${ROOT_DIR}/firmware"


echo "Генерируем индекс для редактора (compile_commands.json, .vscode, .clangd)..."
"${VENV_PIO}" run -d "${ROOT_DIR}/firmware" -e bios -t compiledb
mv -f "${ROOT_DIR}/firmware/compile_commands.json" "${ROOT_DIR}/firmware/.compile_commands_bios.json"
"${VENV_PIO}" run -d "${ROOT_DIR}/firmware" -e app -t compiledb
mv -f "${ROOT_DIR}/firmware/compile_commands.json" "${ROOT_DIR}/firmware/.compile_commands_app.json"
"${VENV_PYTHON}" -c '
import json, sys
seen = {}
for p in sys.argv[1:-1]:
    with open(p, "r", encoding="utf-8") as f:
        for entry in json.load(f):
            seen[entry["file"]] = entry
with open(sys.argv[-1], "w", encoding="utf-8") as f:
    json.dump(list(seen.values()), f, indent=2)
' "${ROOT_DIR}/firmware/.compile_commands_bios.json" "${ROOT_DIR}/firmware/.compile_commands_app.json" "${ROOT_DIR}/compile_commands.json"
rm -f "${ROOT_DIR}/firmware/.compile_commands_bios.json" "${ROOT_DIR}/firmware/.compile_commands_app.json"

"${VENV_PIO}" project init --ide vscode -d "${ROOT_DIR}/firmware" --silent
rm -f "${ROOT_DIR}/firmware/.gitignore"
mkdir -p "${ROOT_DIR}/.vscode"
mv -f "${ROOT_DIR}/firmware/.vscode/c_cpp_properties.json" "${ROOT_DIR}/.vscode/c_cpp_properties.json"
rm -rf "${ROOT_DIR}/firmware/.vscode"

RISCV_INC="${PIO_CORE_DIR}/packages/toolchain-riscv32-esp/riscv32-esp-elf/include"
CXX_VER_DIR="$(find "${RISCV_INC}/c++" -mindepth 1 -maxdepth 1 -type d 2>/dev/null | sort -V | tail -n 1 || true)"
if [[ -d "${RISCV_INC}" && -n "${CXX_VER_DIR}" ]]; then
  if command -v cygpath >/dev/null 2>&1; then
    CLANGD_CXX_DIR="$(cygpath -m "${CXX_VER_DIR}")"
    CLANGD_RISCV_INC="$(cygpath -m "${RISCV_INC}")"
    CLANGD_FW_INC="$(cygpath -m "${ROOT_DIR}/firmware/include")"
    CLANGD_FW_SRC="$(cygpath -m "${ROOT_DIR}/firmware/src")"
  else
    CLANGD_CXX_DIR="${CXX_VER_DIR}"
    CLANGD_RISCV_INC="${RISCV_INC}"
    CLANGD_FW_INC="${ROOT_DIR}/firmware/include"
    CLANGD_FW_SRC="${ROOT_DIR}/firmware/src"
  fi
  cat > "${ROOT_DIR}/.clangd" <<EOF
CompileFlags:
  Remove:
    - -march=*
    - -fno-tree-switch-conversion
    - -fstrict-volatile-bitfields
    - -fno-jump-tables
    - -std=gnu++26
    - -freorder-blocks
  Add:
    - "--target=riscv32-unknown-elf"
    - "-I${CLANGD_FW_INC}"
    - "-I${CLANGD_FW_SRC}"
    - "-isystem${CLANGD_CXX_DIR}"
    - "-isystem${CLANGD_CXX_DIR}/riscv32-esp-elf"
    - "-isystem${CLANGD_RISCV_INC}"
EOF
fi

# 5. Проверяем подключённую плату (macOS / Linux)
OS_NAME="$(uname -s)"
if [[ "${OS_NAME}" == "Darwin" ]]; then
  shopt -s nullglob
  USB_PORTS=(/dev/cu.usbmodem*)
  shopt -u nullglob
elif [[ "${OS_NAME}" == "Linux" ]]; then
  shopt -s nullglob
  USB_PORTS=(/dev/ttyACM* /dev/ttyUSB*)
  shopt -u nullglob
else
  USB_PORTS=()
fi

if [[ "${OS_NAME}" == "Darwin" || "${OS_NAME}" == "Linux" ]]; then
  if [[ ${#USB_PORTS[@]} -gt 0 ]]; then
    echo "Обнаружены USB-порты для прошивки:"
    for port in "${USB_PORTS[@]}"; do
      echo "  - ${port}"
    done
  else
    echo "Плата ESP32-C6 по USB-C сейчас не обнаружена."
  fi
fi

echo "=== Готово ==="
