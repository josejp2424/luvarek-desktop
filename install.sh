#!/usr/bin/env bash
# Optional installer: luvarek-desktop and luvarek-artwork in one APT transaction.
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
VERSION=$(cat "$ROOT/VERSION")
arch=$(dpkg --print-architecture)
simulate=0
rox=''
usage() { echo 'Usage: ./install.sh [--simulate] [--rox /path/to/rox-filer2-qt.deb]'; }
while (($#)); do
    case $1 in
        --simulate) simulate=1; shift;;
        --rox) [[ $# -ge 2 && -z $rox ]] || { usage >&2; exit 2; }; rox=$2; shift 2;;
        --help|-h) usage; exit 0;;
        *) usage >&2; exit 2;;
    esac
done
if ((!simulate)) && ((EUID != 0)); then
    echo 'Run install.sh as root. No automatic privilege escalation.' >&2; exit 1
fi
file="$ROOT/output/luvarek-desktop_${VERSION}_${arch}.deb"
artwork="$ROOT/output/luvarek-artwork_${VERSION}_all.deb"
for f in "$file" "$artwork"; do
    [[ -f $f ]] || { printf 'Missing package: %s\nRun ./build.sh first.\n' "$f" >&2; exit 1; }
done
[[ $(dpkg-deb -f "$file" Package) == luvarek-desktop && $(dpkg-deb -f "$file" Version) == "$VERSION" && $(dpkg-deb -f "$file" Architecture) == "$arch" ]] || { echo 'Invalid desktop package metadata.' >&2; exit 1; }
[[ $(dpkg-deb -f "$artwork" Package) == luvarek-artwork && $(dpkg-deb -f "$artwork" Version) == "$VERSION" && $(dpkg-deb -f "$artwork" Architecture) == all ]] || { echo 'Invalid artwork package metadata.' >&2; exit 1; }
packages=("$file" "$artwork")
if [[ -n $rox ]]; then
    rox=$(realpath -e -- "$rox")
    [[ -f $rox && $(dpkg-deb -f "$rox" Package) == rox-filer2-qt ]] || { echo 'Invalid ROX package.' >&2; exit 1; }
    roxver=$(dpkg-deb -f "$rox" Version)
    roxarch=$(dpkg-deb -f "$rox" Architecture)
    [[ $roxarch == "$arch" || $roxarch == all ]] && dpkg --compare-versions "$roxver" ge 1.0.12 || { echo 'ROX package must be compatible and at least 1.0.12.' >&2; exit 1; }
    packages+=("$rox")
fi
# APT may remove the obsolete split packages. Never force dependency checks.
# Refuse an unexpected removal in the preflight plan. APT itself will display
# and ask for confirmation of its actual transaction if necessary.
plan=$(LC_ALL=C apt-get --simulate --fix-broken install "${packages[@]}") || { printf '%s\n' "$plan" >&2; exit 1; }
printf '%s\n' "$plan"
while read -r name; do
    case ${name%%:*} in
        luvarek-core|luvarek-wm|luvarek-menu|luvarek-panel|luvarek-session|luvarek-polkit|luvarek-notifications|luvarek-themes) ;;
        *) printf 'Refusing unexpected removal: %s\n' "$name" >&2; exit 1;;
    esac
done < <(awk '/^(Remv|Purg) / {print $2}' <<<"$plan")
((simulate)) && exit 0
apt-get --fix-broken install "${packages[@]}"
printf '\nLUVAREK %s installed. Log out and log in again.\n' "$VERSION"
