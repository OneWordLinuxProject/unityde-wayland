<div align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/unity-wayland-logo-dark.png">
    <source media="(prefers-color-scheme: light)" srcset="assets/unity-wayland-logo-light.png">
    <img alt="Unity Wayland Logo" src="assets/unity-wayland-logo-dark.png" width="420">
  </picture>
  <h1>Unity 7.4.5 Wayland Desktop Environment</h1>
  <p><strong>A modern, native Wayland re-implementation of the classic Ubuntu Unity 7.4.5 desktop environment</strong></p>

  <p>
    <img src="https://img.shields.io/badge/Language-C%2B%2B20%20%2F%20C11-blue" alt="C++20 / C11">
    <img src="https://img.shields.io/badge/Compositor-wlroots%200.20-orange" alt="wlroots 0.20">
    <img src="https://img.shields.io/badge/Protocol-Wayland%20%2B%20XWayland-purple" alt="Wayland + XWayland">
    <img src="https://img.shields.io/badge/License-GPLv3-green" alt="GPLv3 License">
  </p>
</div>

> **⚠️ REPORT ANY BUGS — UNDER HEAVY CONSTRUCTION — MAY CONTAIN BUGS**  
> **THIS SOFTWARE COMES WITH ABSOLUTELY NO WARRANTY, BE CAREFUL!**

---

## Overview

**Unity 7.4.5 Wayland** is a clean-room, modular Wayland port of the classic Ubuntu Unity 7.4.5 desktop environment, built with **C++20 / C11**, **wlroots 0.20**, **OpenGL ES 2 / EGL**, **Cairo / Pango**, **GTK3**, and **D-Bus**. It aims to preserve Unity 7's visual design, animations, keyboard shortcuts, Global Menu, HUD, Indicators, and GSettings workflow on modern Wayland systems without Compiz or X11 window manager dependencies.

## Features

- **Wayland Compositor Core (`compositor-core`)**
  - Powered by `wlroots 0.20` (`wlr_scene` graph, DRM/KMS, nested Wayland/X11 backends, XWayland support).
  - **Smart CSD / SSD Decoration Separation:** Negotiates `zxdg-decoration-manager-v1` with Ubuntu Ambiance SSD titlebars by default (preserving native CSD for self-titled UBports/Lomiri apps and decorated XWayland windows) and unconstrains XDG popups to output bounds.
  - **Hardware Input & Display:** Native DRM/KMS + `libinput` (with touchpad tap-to-click and tap-and-drag enabled), `XKB_DEFAULT_LAYOUT` support (defaulting to Turkish Q `tr`), hardware DMA-BUF buffer sharing (`zwp-linux-dmabuf-v1`), and non-lazy XWayland.
  - **Unity Window Management:** Grid snapping (`Ctrl+Alt+Numpad 1–9`), 2×2 Workspace Switcher (**Expo**), Window **Spread**, edge barriers, and maximized window integration into the top panel.
  - Protocol support for `xdg-shell`, `wlr-layer-shell-v1`, `zwlr-foreign-toplevel-management-v1`, `ext-session-lock-v1`, `zxdg-output-manager-v1`, and `zwlr-screencopy-manager-v1` (`grim` screenshot support).
- **Nux-Wayland Graphics & Animation Engine (`nux-wayland`)**
  - EGL / OpenGL ES 2 renderer, framebuffer objects, and Unity's 12 Nux easing curves (`EasingCurve`, `AnimateValue`, `AnimationController`).
- **BAMF Wayland Daemon (`bamf-wayland`)**
  - Implements the `org.ayatana.bamf` D-Bus contract (`org.ayatana.bamf.matcher`, `.application`, `.window`, `.view`) backed by `zwlr_foreign_toplevel_manager_v1` and `libgtop-2.0` `.desktop` matching instead of `libwnck`/X11.
- **Unity Shell (`unity-shell`)**
  - **Left Launcher:** Squircle glass tiles, Ubuntu BFB button, Chameleon wallpaper color matching (`BGHash`), running pips, active backlight, right-click `.desktop` Quicklists, Workspace Switcher, Show Desktop, Trash, and `com.canonical.Unity.LauncherEntry` (`progress` bar, numeric `count` badge, `urgent` state).
  - **Top Panel:** Active window title, Global Menu (`com.canonical.AppMenu.Registrar` + `libdbusmenu`), integrated maximized window buttons, and interactive system indicator popups (Sound volume slider + MPRIS2 controls, Wi-Fi/Network, Power, 6×7 Calendar, Session menu).
  - **Dash & HUD:** 6-column Dash with 5 scopes (`Home`, `Applications`, `Files`, `Music`, `Video`) and right-click preview card; fuzzy-searching **HUD** (`Alt` tap) wired to live `dbusmenu` trees; `Alt+F2` Run Command dialog; empty desktop right-click menu; PAM-backed Lock Screen.
- **Settings & Indicators (`settings-indicators`)**
  - Live `GSettings` synchronization (`com.canonical.Unity*`, `org.compiz.unityshell`, `org.gnome.desktop.{background,interface}`, `org.gnome.system.locale`).
  - Native GTK3 **System Settings (`unity-wayland-settings`)** with All Settings overview + live search, Appearance (**Look** wallpaper gallery, theme, live Launcher icon size & opacity sliders; **Behavior** auto-hide, reveal sensitivity, workspaces, show desktop icon, menu placement), **Language Support**, **Keyboard & Shortcuts**, and **About** pages.
  - **Localization:** English and Turkish (`tr_TR`) support via GNU Gettext (`po/tr.po`) and live runtime language switching.

---

## Repository Structure

```text
.
├── nux-wayland/               # EGL/GLES2 graphics & Nux easing/animation engine
├── compositor-core/           # wlroots 0.20 Wayland compositor, WM, Grid, Expo/Spread
├── bamf-wayland/              # Wayland-native org.ayatana.bamf D-Bus daemon
├── unity-shell/               # Launcher, Panel, Dash, HUD, LockScreen, WindowDecorator
├── settings-indicators/       # GSettings schemas, AppMenu/SNI indicators, unity-wayland-settings, i18n
├── session/                   # GDM3 wayland-sessions .desktop & session launcher script
├── run-unity7-wayland.sh      # Helper script to run a nested Wayland session
├── install-gdm3-session.sh    # System installer (--dry-run, --destdir, --uninstall)
└── LICENSE                    # GNU GPL v3
```

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Super` (tap) | Toggle Unity Dash |
| `Super` (hold) | Show Launcher & Keyboard Shortcuts overlay (`Super+1..9, 0`) |
| `Alt` (tap) | Toggle HUD (Head-Up Display) |
| `Alt` (hold) | Reveal Top Panel Global Menu |
| `Alt + F2` | Open Run Command dialog |
| `Super + S` | Workspace Switcher (Expo) |
| `Super + W` | Window Spread (current workspace) |
| `Ctrl + Super + W` | Window Spread (active application) |
| `Super + D` / `Ctrl + Super + D` | Show Desktop |
| `Super + L` / `Ctrl + Alt + L` | Lock Screen |
| `Alt + Tab` / `Super + Tab` | Application Switcher |
| `Ctrl + Alt + T` | Launch Terminal |
| `Super + E` | Open File Manager |
| `Super + H` | Toggle Launcher Auto-Hide |
| `Ctrl + Alt + Numpad 1–9` | Snap / Tile Window to Grid |
| `Alt + F4` | Close Active Window |

---

## Dependencies (Ubuntu / Debian)

Tested on Ubuntu 26.10 with `wlroots 0.20`, `GCC 15`, `Meson`, and `Ninja`:

```bash
sudo apt-get update && sudo apt-get install -y \
  build-essential meson ninja-build pkg-config gettext \
  libwlroots-0.20-dev wayland-protocols libwayland-dev \
  libdrm-dev libgbm-dev libinput-dev libpixman-1-dev libxkbcommon-dev \
  libegl-dev libgles2-mesa-dev libxcb1-dev \
  libcairo2-dev libpango1.0-dev libgdk-pixbuf-2.0-dev libgtk-3-dev \
  libglib2.0-dev libgtop2-dev libdbusmenu-glib-dev libpam0g-dev
```

---

## Building from Source

Build the modules in dependency order from the repository root:

```bash
# 1. nux-wayland
make -C nux-wayland

# 2. bamf-wayland
meson setup bamf-wayland/build bamf-wayland
ninja -C bamf-wayland/build

# 3. settings-indicators (compiles GSettings schemas & Turkish .mo catalog)
meson setup settings-indicators/build settings-indicators
ninja -C settings-indicators/build

# 4. compositor-core static library
meson setup compositor-core/build compositor-core
ninja -C compositor-core/build libunity_compositor_core.a

# 5. unity-shell
meson setup unity-shell/build unity-shell
ninja -C unity-shell/build

# 6. unity7-compositor binary & integration test client
ninja -C compositor-core/build
```

> **Note:** Several `meson.build` files currently reference sibling build directories via local paths; adjust `dirs:` in `meson.build` if cloning into a different path.

---

## Running

### Nested Wayland Session (Recommended for Testing)

Run safely inside an existing Wayland or X11 desktop using an isolated D-Bus session:

```bash
dbus-run-session -- ./run-unity7-wayland.sh
```

To launch with a specific keyboard layout or locale (defaults to Turkish Q `tr`):

```bash
XKB_DEFAULT_LAYOUT=us dbus-run-session -- ./run-unity7-wayland.sh
# Or Turkish locale + Turkish Q keyboard:
LANG=tr_TR.UTF-8 XKB_DEFAULT_LAYOUT=tr dbus-run-session -- ./run-unity7-wayland.sh
```

> **Tip (GDM3 Session):** To change the default keyboard layout permanently for the GDM3 session, update `export XKB_DEFAULT_LAYOUT="tr"` in `/usr/local/bin/unity7-wayland-session` (e.g., to `"us"`, `"de"`, `"fr"`, etc.).

### Installing as a GDM3 Wayland Session

Preview all install paths without modifying your system:

```bash
./install-gdm3-session.sh --dry-run
```

Install into `/usr/local` and `/usr/share/wayland-sessions/unity7-wayland.desktop`:

```bash
sudo ./install-gdm3-session.sh
```

Uninstall cleanly:

```bash
sudo ./install-gdm3-session.sh --uninstall
```

---

## Running Unit Tests

```bash
make -C nux-wayland test
meson test -C bamf-wayland/build -v
GSETTINGS_SCHEMA_DIR="$PWD/settings-indicators/schemas" ./settings-indicators/build/test_settings_unit
./unity-shell/build/test_shell_unit
./compositor-core/build/test_wm_unit
```

---

## Known Limitations & Current Status

- Actively under development; validated both in nested Wayland sessions and on bare-metal GDM3 DRM/KMS hardware (Ubuntu 26.10, `wlroots 0.20`) with multi-window workloads (Nautilus, Chromium/BrowserClaw, System Settings, Terminal).
- `grim` screenshots are supported via `zwlr-screencopy-manager-v1` (`PrintScreen` keybinding automation is planned).
- Some `bamfdaemon-wayland` startup race conditions and multi-monitor edge cases are still being refined.
- Contributions, bug reports, and pull requests are welcome!

---

## License

This project is licensed under the **GNU General Public License v3.0** — see [LICENSE](LICENSE) for details.
