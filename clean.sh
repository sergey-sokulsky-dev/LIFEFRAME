#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo "=== LIFEFRAME: очистка локальных файлов ==="

TARGETS=(
  ".venv"
  ".platformio"
  ".vscode"
  ".clangd"
  ".cache"
  "dist"
  "site/firmware"
  "compile_commands.json"
  "firmware/.pio"
  "firmware/.vscode"
  "firmware/.cache"
  "firmware/.gitignore"
  "firmware/compile_commands.json"
  "firmware/.compile_commands_bios.json"
  "firmware/.compile_commands_app.json"
)

removed_count=0

for target in "${TARGETS[@]}"; do
  path="${ROOT_DIR}/${target}"
  if [[ -e "${path}" || -L "${path}" ]]; then
    echo "Удаляем ${target}..."
    rm -rf "${path}"
    ((removed_count += 1))
  fi
done

# Удаляем .DS_Store и __pycache__ везде, кроме .git
ds_files="$(find "${ROOT_DIR}" -path "${ROOT_DIR}/.git" -prune -o -name ".DS_Store" -type f -print 2>/dev/null || true)"
if [[ -n "${ds_files}" ]]; then
  echo "Удаляем .DS_Store..."
  find "${ROOT_DIR}" -path "${ROOT_DIR}/.git" -prune -o -name ".DS_Store" -type f -exec rm -f {} + 2>/dev/null || true
  ((removed_count += 1))
fi

pycache_dirs="$(find "${ROOT_DIR}" -path "${ROOT_DIR}/.git" -prune -o -name "__pycache__" -type d -print 2>/dev/null || true)"
if [[ -n "${pycache_dirs}" ]]; then
  echo "Удаляем __pycache__..."
  find "${ROOT_DIR}" -path "${ROOT_DIR}/.git" -prune -o -name "__pycache__" -type d -exec rm -rf {} + 2>/dev/null || true
  ((removed_count += 1))
fi

if [[ ${removed_count} -eq 0 ]]; then
  echo "Уже чисто — удалять нечего."
fi

if command -v git >/dev/null 2>&1 && [[ -d "${ROOT_DIR}/.git" ]]; then
  echo "=== Статус для Git: ==="
  git -C "${ROOT_DIR}" status -s
fi

echo "=== Готово ==="
