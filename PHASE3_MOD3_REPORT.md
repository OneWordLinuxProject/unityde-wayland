# Faz 3 — Modül 3 (`bamf-wayland`) Doğrulama ve Test Raporu

## 1. Orijinal BAMF D-Bus Sözleşmesi ve Eşleştirme Mimarisi

* **D-Bus Arayüzleri (Birebir Korundu):**
  * [org.ayatana.bamf.xml](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/data/org.ayatana.bamf.xml) (`org.ayatana.bamf.control`, `org.ayatana.bamf.matcher`) ve [org.ayatana.bamf.view.xml](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/data/org.ayatana.bamf.view.xml) (`org.ayatana.bamf.view`, `org.ayatana.bamf.application`, `org.ayatana.bamf.window`) dosyaları `bamf-0.5.3` kaynağından alındı ve `gdbus-codegen` ile C/C++ skeleton/proxy sınıfları üretildi.
* **`compositor-core` PID & Stacking Köprüsü:**
  * [CompositorStateDBus.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/CompositorStateDBus.h) ve [CompositorStateDBus.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/CompositorStateDBus.cpp) ile `org.unity7wayland.CompositorState` (`/org/unity7wayland/CompositorState`) D-Bus köprüsü eklendi (`GetToplevels`, `GetStackingOrder`, `GetWorkarea`, `StackingOrderChanged`, `WindowMetadataChanged`).
* **Wayland Takipçisi (`zwlr_foreign_toplevel_manager_v1`):**
  * [bamf_wayland_tracker.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/include/bamf_wayland_tracker.h) & [bamf_wayland_tracker.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/src/bamf_wayland_tracker.cpp): `libwnck`/X11 olmadan Wayland `zwlr_foreign_toplevel_manager_v1` olaylarını GLib `GSource` döngüsünde dinler, her pencereye kararlı sentetik `uint32_t xid` atar ve `CompositorState` üzerinden PID + yığınlama sırasını birleştirir.
* **`.desktop` Eşleştirme Motoru:**
  * [bamf_desktop_matcher.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/include/bamf_desktop_matcher.h) & [bamf_desktop_matcher.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/src/bamf_desktop_matcher.cpp): `BAMF_DESKTOP_FILE_HINT` / `--desktop_file_hint`, Wayland `app_id`, `StartupWMClass`, `bamf-2.index`, `/usr/share/applications/` taraması ve `libgtop-2.0` (`glibtop_get_proc_argv`) + `EXEC_BAD_PREFIXES`/`EXEC_BAD_SUFIXES`/`EXEC_GOOD_PREFIXES`/`CLASS_BAD_VALUES` kurallarını uygular.
* **BAMF D-Bus Daemon:**
  * [bamf_dbus_daemon.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/include/bamf_dbus_daemon.h), [bamf_dbus_daemon.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/src/bamf_dbus_daemon.cpp), [main.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/src/main.cpp), [meson.build](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/meson.build).

## 2. Derleme ve Test Sonuçları

1. **Meson / Ninja Derlemesi:** `bamfdaemon-wayland`, `libbamf_wayland_lib.a`, `test_matcher_unit`, `test_bamf_integration` — **0 uyarı / 0 hata**.
2. **Birim Testi (`ninja -C build test`):**
   * `1/1 bamf-wayland:bamf-matcher-unit OK 0.03s` (`TrimExec`, `CLASS_BAD_VALUES`, `app_id`, `StartupWMClass`, PID hint eşleştirmesi doğrulandı).
3. **İzole `dbus-run-session` + Nested `WLR_BACKENDS=wayland` Entegrasyon Testi ([test_bamf_integration.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/bamf-wayland/tests/test_bamf_integration.cpp)):**
   * `[INFO] bamfdaemon-wayland running on session D-Bus (org.ayatana.bamf)`
   * `[INFO] Running desktop file: /tmp/bamf-int-desktops.Qloeen/org.unity.bamftest.desktop`
   * `[PASS] PathForApplication -> /org/ayatana/bamf/application/1`
   * `[PASS] ActiveWindow -> /org/ayatana/bamf/window/1`
   * `[PASS] ActiveApplication -> /org/ayatana/bamf/application/1`
   * `[PASS] XidsForApplication -> synthetic xid=1`
   * `[PASS] WindowStackForMonitor(0) returned active stack.`
   * `[PASS] org.ayatana.bamf.window.GetPid() -> 141740 (expected 141740)`
   * `BAMF WAYLAND INTEGRATION TEST PASSED` (`compositor+dbus exit=0`, `test_bamf_integration rc=0`).
