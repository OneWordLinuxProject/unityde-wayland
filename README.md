# Unity 7.4.5 Wayland Desktop Environment

REPORT ANY BUGS - UNDER HEAVY CONSTRUCTION - MAY CONTAIN BUGS - REPORT ANY BUGS - UNDER HEAVY CONSTRUCTION - MAY CONTAIN BUGS
Modern Wayland re-implementation of **Ubuntu Unity 7.4.5** built with **C++20 / C11**, **wlroots 0.20**, **OpenGL ES / Cairo / Pango**, **D-Bus**, and **GTK3**.

![Unity Wayland](unity-shell/assets/unity-wayland-banner.png)

## Modules
- **nux-wayland**: OpenGL ES + EGL Wayland render backend, xkbcommon input, Nux EasingCurve animations.
- **compositor-core**: wlroots 0.20 Wayland compositor with XWayland, Ubuntu Ambiance SSD decorations, xdg-popup, screencopy, xdg-output, ext-session-lock-v1, Grid, Expo (Super+S), Spread (Super+W), and EdgeBarrier.
- **bamf-wayland**: zwlr_foreign_toplevel_manager_v1 backend implementing org.ayatana.bamf D-Bus and .desktop matching.
- **unity-shell**: Unity 7.4.5 Launcher (54px squircles, BFB logo, Chameleon BGHash, Quicklists, LauncherEntry), Top Panel, Dash (Super), HUD (Alt tap), Alt+F2 Run Command, Switcher, and PAM Lock Screen.
- **settings-indicators**: Live GSettings sync, AppMenu.Registrar + libdbusmenu Global Menu, System Indicators (Volume slider, Network, Battery, Calendar, Session, SNI), GTK3 unity-wayland-settings app, and Turkish (tr_TR) localization.

## Build & Install
    make -C nux-wayland -j$(nproc)
    for mod in settings-indicators bamf-wayland unity-shell compositor-core; do
      meson setup "$mod/build" "$mod" --buildtype=release
      ninja -C "$mod/build"
    done
    sudo ./install-gdm3-session.sh

## License
GPL-3.0

THIS SOFTWARE COMES WİTH ABSOLUTELY NO WARRANTY,BE CAREFUL!
