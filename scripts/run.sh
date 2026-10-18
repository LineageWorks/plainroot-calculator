#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
DESKTOP_DIR="${PLAINROOT_DESKTOP_ROOT:-$(cd -- "$PROJECT_DIR/../plainroot-desktop" && pwd -P)}"
BUILD_DIR="${PLAINROOT_CALCULATOR_BUILD_DIR:-$PROJECT_DIR/build}"
LOCALE="${1:-system}"
if (($#)); then shift; fi
APP="$BUILD_DIR/plainroot-calculator"
LOCALE_DIR="$BUILD_DIR/po"

if [[ ! -x "$APP" ]]; then
  printf 'error: application is not built; run just build-calculator first\n' >&2
  exit 1
fi

shopt -s nullglob
library_dirs=("$DESKTOP_DIR"/build/plainroot-*)
library_path="$(IFS=:; printf '%s' "${library_dirs[*]}")"
export LD_LIBRARY_PATH="$library_path${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

case "$LOCALE" in
  system)
    export PLAINROOT_I18N_LOCALE_DIR="$LOCALE_DIR"
    exec "$APP" "$@"
    ;;
  en) selected_locale="en_US.utf8" ;;
  de) selected_locale="de_DE.utf8" ;;
  ru) selected_locale="ru_RU.utf8" ;;
  ar) selected_locale="ar_EG.utf8" ;;
  he) selected_locale="he_IL.utf8" ;;
  *)
    printf "error: unsupported locale '%s' (choose system, en, de, ru, ar, or he)\n" \
      "$LOCALE" >&2
    exit 2
    ;;
esac
exec env -u LC_ALL -u LANGUAGE LC_MESSAGES="$selected_locale" \
  PLAINROOT_I18N_LOCALE_DIR="$LOCALE_DIR" "$APP" "$@"
