#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
CONSUMERS_ROOT="$(cd -- "$PROJECT_DIR/.." && pwd -P)"
WORKSPACE_SCRIPT="$CONSUMERS_ROOT/scripts/workspace.sh"
RUN_SCRIPT="$CONSUMERS_ROOT/scripts/run-workspace.sh"
LOCALE="${1:-system}"
if (($#)); then shift; fi

if [[ -n "${PLAINROOT_CALCULATOR_BUILD_DIR:-}" ]]; then
  case "$PLAINROOT_CALCULATOR_BUILD_DIR" in
    */plainroot-calculator)
      PLAINROOT_CONSUMERS_BUILD_ROOT="${PLAINROOT_CALCULATOR_BUILD_DIR%/plainroot-calculator}"
      export PLAINROOT_CONSUMERS_BUILD_ROOT
      ;;
    *)
      printf 'error: PLAINROOT_CALCULATOR_BUILD_DIR must end in /plainroot-calculator\n' >&2
      exit 2
      ;;
  esac
fi
[[ -x "$WORKSPACE_SCRIPT" && -x "$RUN_SCRIPT" ]] || {
  printf 'error: Consumers workspace scripts are missing under %s/scripts\n' \
    "$CONSUMERS_ROOT" >&2
  exit 1
}
"$WORKSPACE_SCRIPT" build-if-needed
exec "$RUN_SCRIPT" --locale "$LOCALE" \
  plainroot-calculator/po plainroot-calculator/plainroot-calculator "$@"
