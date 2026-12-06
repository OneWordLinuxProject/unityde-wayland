#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

export UNITY_GSETTINGS_SCHEMA_DIR="${ROOT_DIR}/settings-indicators/schemas"
export UNITY_SHELL_ASSETS_DIR="${ROOT_DIR}/unity-shell/assets"
export BAMF_EXTRA_APPLICATIONS_DIR="${ROOT_DIR}/settings-indicators/data"
export UNITY_LOCALE_DIR="${ROOT_DIR}/settings-indicators/build/locale"
export XDG_CURRENT_DESKTOP="Unity:Unity7"
export GTK_MODULES="${GTK_MODULES:-appmenu-gtk-module}"

# Safety: default to nested Wayland mode when running inside an existing Wayland/X11 desktop
if [[ -z "${WLR_BACKENDS:-}" ]]; then
  if [[ -n "${WAYLAND_DISPLAY:-}" ]]; then
    export WLR_BACKENDS=wayland
  elif [[ -n "${DISPLAY:-}" ]]; then
    export WLR_BACKENDS=x11
  fi
fi

USER_STARTUP=""
EXTRA_ARGS=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --startup)
      USER_STARTUP="${2:-}"
      shift 2
      ;;
    *)
      EXTRA_ARGS+=("$1")
      shift
      ;;
  esac
done

DAEMON_CMD="${ROOT_DIR}/bamf-wayland/build/bamfdaemon-wayland >/tmp/unity7_bamf.log 2>&1 & \
BAMF_PID=\$!; \
${ROOT_DIR}/settings-indicators/build/unity-panel-service-wayland >/tmp/unity7_panel.log 2>&1 & \
PANEL_PID=\$!; \
trap 'kill \$BAMF_PID \$PANEL_PID 2>/dev/null || true' EXIT"

if [[ -n "${USER_STARTUP}" ]]; then
  COMBINED_STARTUP="${DAEMON_CMD}; sleep 0.25; ${USER_STARTUP}"
else
  COMBINED_STARTUP="${DAEMON_CMD}; wait"
fi

exec "${ROOT_DIR}/compositor-core/build/unity7-compositor" \
  --startup "${COMBINED_STARTUP}" \
  "${EXTRA_ARGS[@]}"
