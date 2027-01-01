#!/usr/bin/env bash
# Печатает раздел CHANGELOG.md для тега выпуска: это и есть описание выпуска на GitHub.
#   v0.1.1       → раздел "## [0.1.1]"
#   bios-v0.1.1  → раздел "## [BIOS 0.1.1]"
set -euo pipefail
tag="${1:?нужен тег, например v0.1.0}"
file="${2:-CHANGELOG.md}"
case "${tag}" in
  bios-v*) key="BIOS ${tag#bios-v}" ;;
  v*)      key="${tag#v}" ;;
  *)       echo "Непонятный тег: ${tag}" >&2; exit 1 ;;
esac
notes="$(awk -v head="## [${key}]" '
  index($0, head) == 1 { found = 1; next }
  found && (/^## / || /^---[ \t\r]*$/) { exit }
  found && (started || NF) { started = 1; print }
' "${file}")"
[[ -n "${notes}" ]] || { echo "В ${file} нет раздела \"## [${key}]\"" >&2; exit 1; }
printf '%s\n' "${notes}"
