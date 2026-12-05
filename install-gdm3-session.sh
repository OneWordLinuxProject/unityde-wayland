#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="/usr/local"
DESTDIR=""
DRY_RUN=0
UNINSTALL=0

usage() {
  cat <<EOF
Usage: $0 [--dry-run] [--prefix /usr/local] [--destdir <dir>] [--uninstall]

Installs Ubuntu Unity 7.4.5 (Wayland) session binaries, GSettings schemas,
Turkish locale catalog, shell assets, desktop launcher, and GDM3 Wayland session.
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --dry-run|-n)
      DRY_RUN=1
      shift
      ;;
    --prefix)
      PREFIX="${2:?Missing argument for --prefix}"
      shift 2
      ;;
    --destdir)
      DESTDIR="${2:?Missing argument for --destdir}"
      shift 2
      ;;
    --uninstall)
      UNINSTALL=1
      shift
      ;;
    --help|-h)
      usage
      exit 0
      ;;
    *)
      echo "[ERROR] Unknown option: $1" >&2
      usage >&2
      exit 1
      ;;
  esac
done

run_cmd() {
  if [[ "${DRY_RUN}" -eq 1 ]]; then
    echo "[DRY-RUN] $*"
  else
    echo "[EXEC] $*"
    "$@"
  fi
}

BIN_DIR="${DESTDIR}${PREFIX}/bin"
SHARE_DIR="${DESTDIR}${PREFIX}/share/unity7-wayland"
SCHEMA_OUT="${SHARE_DIR}/schemas"
SYS_SCHEMA_DIR="${DESTDIR}/usr/share/glib-2.0/schemas"
ASSETS_OUT="${SHARE_DIR}/assets"
LOCALE_OUT="${DESTDIR}${PREFIX}/share/locale/tr/LC_MESSAGES"
APPS_OUT="${DESTDIR}${PREFIX}/share/applications"
WAYLAND_SESSIONS_OUT="${DESTDIR}/usr/share/wayland-sessions"

if [[ "${DRY_RUN}" -eq 0 && -z "${DESTDIR}" && "${EUID}" -ne 0 ]]; then
  echo "[ERROR] Root privileges are required to install into ${PREFIX} and /usr/share/wayland-sessions." >&2
  echo "Run: sudo $0" >&2
  exit 1
fi

if [[ "${UNINSTALL}" -eq 1 ]]; then
  run_cmd rm -f \
    "${BIN_DIR}/unity7-compositor" \
    "${BIN_DIR}/bamfdaemon-wayland" \
    "${BIN_DIR}/unity-panel-service-wayland" \
    "${BIN_DIR}/unity-wayland-settings" \
    "${BIN_DIR}/unity7-wayland-session" \
    "${APPS_OUT}/unity-wayland-settings.desktop" \
    "${LOCALE_OUT}/unity7-wayland.mo" \
    "${WAYLAND_SESSIONS_OUT}/unity7-wayland.desktop" \
    "${SYS_SCHEMA_DIR}/com.canonical.Unity.gschema.xml" \
    "${SYS_SCHEMA_DIR}/org.compiz.unityshell.gschema.xml"
  run_cmd rm -rf "${SHARE_DIR}"
  if [[ -d "${SYS_SCHEMA_DIR}" ]] && command -v glib-compile-schemas >/dev/null 2>&1; then
    run_cmd glib-compile-schemas "${SYS_SCHEMA_DIR}"
  fi
  echo "[OK] Unity 7 Wayland GDM3 session uninstalled."
  exit 0
fi

# Verify build artifacts exist before installing
REQUIRED_FILES=(
  "${ROOT_DIR}/compositor-core/build/unity7-compositor"
  "${ROOT_DIR}/bamf-wayland/build/bamfdaemon-wayland"
  "${ROOT_DIR}/settings-indicators/build/unity-panel-service-wayland"
  "${ROOT_DIR}/settings-indicators/build/unity-wayland-settings"
  "${ROOT_DIR}/settings-indicators/build/locale/tr/LC_MESSAGES/unity7-wayland.mo"
  "${ROOT_DIR}/settings-indicators/schemas/com.canonical.Unity.gschema.xml"
  "${ROOT_DIR}/settings-indicators/schemas/org.compiz.unityshell.gschema.xml"
  "${ROOT_DIR}/settings-indicators/data/unity-wayland-settings.desktop"
  "${ROOT_DIR}/session/unity7-wayland-session"
  "${ROOT_DIR}/session/unity7-wayland.desktop"
)

for f in "${REQUIRED_FILES[@]}"; do
  if [[ ! -e "${f}" ]]; then
    echo "[ERROR] Missing required build artifact: ${f}" >&2
    exit 1
  fi
done

run_cmd install -d -m 0755 \
  "${BIN_DIR}" \
  "${SCHEMA_OUT}" \
  "${SYS_SCHEMA_DIR}" \
  "${ASSETS_OUT}" \
  "${ASSETS_OUT}/window_controls" \
  "${LOCALE_OUT}" \
  "${APPS_OUT}" \
  "${WAYLAND_SESSIONS_OUT}"

# 1. Install binaries & session launcher
run_cmd install -m 0755 "${ROOT_DIR}/compositor-core/build/unity7-compositor" "${BIN_DIR}/unity7-compositor"
run_cmd install -m 0755 "${ROOT_DIR}/bamf-wayland/build/bamfdaemon-wayland" "${BIN_DIR}/bamfdaemon-wayland"
run_cmd install -m 0755 "${ROOT_DIR}/settings-indicators/build/unity-panel-service-wayland" "${BIN_DIR}/unity-panel-service-wayland"
run_cmd install -m 0755 "${ROOT_DIR}/settings-indicators/build/unity-wayland-settings" "${BIN_DIR}/unity-wayland-settings"
run_cmd install -m 0755 "${ROOT_DIR}/session/unity7-wayland-session" "${BIN_DIR}/unity7-wayland-session"

# 2. Install & compile GSettings schemas (isolated + system glib-2.0 schemas)
run_cmd install -m 0644 "${ROOT_DIR}/settings-indicators/schemas/com.canonical.Unity.gschema.xml" "${SCHEMA_OUT}/"
run_cmd install -m 0644 "${ROOT_DIR}/settings-indicators/schemas/org.compiz.unityshell.gschema.xml" "${SCHEMA_OUT}/"
run_cmd glib-compile-schemas --strict "${SCHEMA_OUT}"

run_cmd install -m 0644 "${ROOT_DIR}/settings-indicators/schemas/com.canonical.Unity.gschema.xml" "${SYS_SCHEMA_DIR}/"
run_cmd install -m 0644 "${ROOT_DIR}/settings-indicators/schemas/org.compiz.unityshell.gschema.xml" "${SYS_SCHEMA_DIR}/"
if [[ -z "${DESTDIR}" ]]; then
  run_cmd glib-compile-schemas "${SYS_SCHEMA_DIR}"
else
  run_cmd glib-compile-schemas --strict "${SYS_SCHEMA_DIR}"
fi

# 3. Install Unity 7.4.5 visual assets & window controls
for asset in "${ROOT_DIR}/unity-shell/assets/"*; do
  if [[ -f "${asset}" ]]; then
    run_cmd install -m 0644 "${asset}" "${ASSETS_OUT}/"
  fi
done
for wc in "${ROOT_DIR}/unity-shell/assets/window_controls/"*; do
  if [[ -f "${wc}" ]]; then
    run_cmd install -m 0644 "${wc}" "${ASSETS_OUT}/window_controls/"
  fi
done

# 4. Install Turkish Gettext catalog (.mo)
run_cmd install -m 0644 \
  "${ROOT_DIR}/settings-indicators/build/locale/tr/LC_MESSAGES/unity7-wayland.mo" \
  "${LOCALE_OUT}/unity7-wayland.mo"

# 5. Install desktop entry & GDM3 Wayland session entry
run_cmd install -m 0644 "${ROOT_DIR}/settings-indicators/data/unity-wayland-settings.desktop" "${APPS_OUT}/unity-wayland-settings.desktop"
run_cmd install -m 0644 "${ROOT_DIR}/session/unity7-wayland.desktop" "${WAYLAND_SESSIONS_OUT}/unity7-wayland.desktop"

if [[ "${DRY_RUN}" -eq 1 ]]; then
  echo "[PASS] Dry-run verified successfully. To install into GDM3, run:"
  echo "  sudo ${ROOT_DIR}/install-gdm3-session.sh"
else
  echo "[PASS] Ubuntu Unity 7 (Wayland) installed successfully."
fi
