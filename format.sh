#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
command -v clang-format >/dev/null || { echo 'Install clang-format' >&2; exit 1; }
case ${1:---check} in
  --check) args=(--dry-run --Werror);;
  --apply) args=(-i);;
  *) echo 'Usage: ./format.sh [--check|--apply]' >&2; exit 1;;
esac
find core wm session run panel menu autostart notifications style tests polkit config compositor systemmonitor settingsd screenshot narrator widgets tools -path polkit/legacy-credits -prune -o \( -name '*.cpp' -o -name '*.hpp' \) -type f -print0 | xargs -0 -r clang-format "${args[@]}"
