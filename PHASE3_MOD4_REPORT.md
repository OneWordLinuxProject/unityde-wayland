# Faz 3 — Modül 4 (`unity-shell`) Doğrulama ve Test Raporu

## 1. Gerçekleştirilen Mimari ve Bileşenler

Modül 4, orijinal `unity-7.4.5+16.04.20190312` kaynak kodlarındaki piksel metrikleri, RGBA paleti, `Ubuntu` tipografisi ve `nux::animation::EasingCurve` zamanlamalarına sadık kalarak `unity-shell/` modülü ve `compositor-core/` entegrasyonu olarak inşa edildi:

* **Sahne Grafik Piksel Köprüsü (`compositor-core`):**
  * [wlr_bridge.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/wlr_bridge.h) & [wlr_bridge.c](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/wlr_bridge.c): `wlr_buffer_impl` + `DRM_FORMAT_ARGB8888` tabanlı `uw_scene_buffer_t` API'si (`uw_scene_buffer_new`, `uw_scene_buffer_set_pixels`, `uw_scene_buffer_set_position`, `uw_scene_buffer_set_opacity`, `uw_scene_buffer_set_enabled`, `uw_scene_buffer_raise_to_top`, `uw_scene_buffer_free`) ve dahili kilit durumu (`uw_compositor_set_internal_locked`).
  * [CairoSurfaceBuffer.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/CairoSurfaceBuffer.h) & [CairoSurfaceBuffer.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/CairoSurfaceBuffer.cpp): Cairo ARGB32 + PangoCairo (`Ubuntu` font ailesi), `ApplyFastBlurARGB32` (`BLUR_RADIUS = 3`) ve `gtk_init()` deadlock riskini önlemek için doğrudan `gdk_pixbuf_new_from_file_at_size` üzerinden ikon yükleme/çizme.

* **Chameleon (`BGHash`) & `bamf-wayland` İstemcisi:**
  * [BGHash.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/BGHash.h) & [BGHash.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/BGHash.cpp): Varsayılan Aubergine (`0x3E2060`), 12 renkli orijinal Chameleon paleti (`0x540e44`..`0x2c0d46`), nötr gri duvar kağıtları için `(46, 52, 54, 0.72f)` ve `500 ms` geçiş animasyonu.
  * [BamfClient.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/BamfClient.h) & [BamfClient.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/BamfClient.cpp): `org.ayatana.bamf` D-Bus arayüzüne `G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START` ve asenkron `g_dbus_proxy_call` / `g_dbus_connection_call` ile bağlanarak eski X11 `bamfdaemon` tetiklenmesini ve senkron D-Bus kilitlenmesini önler; `WaylandWindowManager` ve sabit favorilerle Launcher listesini birleştirir.

* **Launcher, Üst Panel, Dash, HUD, Switcher ve Kilit Ekranı:**
  * [LauncherView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/LauncherView.h) & [LauncherView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/LauncherView.cpp): `48px` (`kIconSize = 48`), `54px` (`kTileSize = 54`), `66px` toplam genişlik (`kPadding = 6`), `launcher_opacity = 0.6667f`, `kBacklight = 0.9f`, çalışan uygulama noktaları, sağ tık Quicklist menüsü, `125 ms` autohide ve `Super+1..9, 0` kısayol rozetleri.
  * [PanelView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/PanelView.h) & [PanelView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/PanelView.cpp): `24px` (`kPanelHeight = 24`) yükseklik, `16px` pencere butonları (Kapat/Küçült/Ekranı Kapla), `menus_fadein = 100 ms` / `menus_fadeout = 120 ms`, aktif uygulama başlığı, saat ve oturum/kilit düğmesi.
  * [DashView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/DashView.h) & [DashView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/DashView.cpp): `90 ms` (`kFadeDurationMs = 90`, `InQuad`) açılış/kapanış, `kBlurRadius = 3`, `kInnerCornerRadius = 5`, `Home`/`Applications`/`Files` sekmeleri, 6 sütunlu sonuç ızgarası (`kColumns = 6`), `.desktop` & `$HOME` indeksleme, sağ tık `250 ms` (`kPreviewAnimMs = 250`) önizleme kartı.
  * [HudView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/HudView.h) & [HudView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/HudView.cpp): `960x276` oranlı pencere (`kDefaultWidth = 960`, `kDefaultHeight = 276`), `90 ms` animasyon, bulanık arka plan, `ComputeFuzzyScore` bulanık komut arama ve en fazla `6` sonuç (`kMaxResults = 6`).
  * [SwitcherView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/SwitcherView.h) & [SwitcherView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/SwitcherView.cpp): `Alt+Tab` / `Super+Tab` pencere değiştirici (`kTileSize = 150`, `kIconSize = 128`, `kBorderSize = 50`, `kFlatSpacing = 20`, `kAnimLengthMs = 250`, `Ubuntu Bold 10` başlık).
  * [LockScreenView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/LockScreenView.h) & [LockScreenView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/LockScreenView.cpp): `Super+L` / `Ctrl+Alt+L` ile `UW_LAYER_LOCKSCREEN` üzerinde kilit ekranı ve `<security/pam_appl.h>` (`AuthenticatePam`) doğrulaması (yalnızca izole testlerde `UNITY_TEST_MODE=1` altında kontrollü test parolası desteği).
  * [UnityShellController.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/UnityShellController.h) & [UnityShellController.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/UnityShellController.cpp), [main.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/main.cpp), [meson.build (compositor-core)](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/meson.build), [meson.build (unity-shell)](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/meson.build).

---

## 2. Derleme ve Test Sonuçları

1. **`unity-shell` Meson/Ninja Derlemesi ve Birim Testleri ([test_shell_unit.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/tests/test_shell_unit.cpp)):**
   * `1/1 unity-shell:shell-unit OK 1.46s` (`Fail: 0`):
     * `[PASS] TestBGHashChameleon`
     * `[PASS] TestHudFuzzyMatcherAndView`
     * `[PASS] TestDash6ColGridAndPreview`
     * `[PASS] TestLauncherAndPanelMetrics`
     * `[PASS] TestLockScreenAndPamHook`
2. **`compositor-core` Meson/Ninja Derlemesi ve Birim Testleri:**
   * `unity7-compositor` (`libunity_shell.a`, `cairo`, `pangocairo`, `gdk-pixbuf-2.0`, `gio-unix-2.0`, `pam` bağlantılı) **0 hata / 0 uyarı** ile derlendi.
   * `1/1 unity7-compositor:wm-unit OK 0.01s` (`Fail: 0`).
3. **İzole `dbus-run-session` + Nested `WLR_BACKENDS=wayland` Entegrasyon Testleri (Tümü `exit=0`):**
   * **Süit 1 (`bamfdaemon-wayland` + `test_bamf_integration`):**
     * `[INFO] nux-wayland embedded compositor context initialized (1280x800)`
     * `[INFO] unity7-compositor listening on WAYLAND_DISPLAY=wayland-1 (outputs=1)`
     * `[INFO] bamfdaemon-wayland running on session D-Bus (org.ayatana.bamf)`
     * `[PASS] PathForApplication -> /org/ayatana/bamf/application/1`, `ActiveWindow`, `ActiveApplication`, `XidsForApplication -> synthetic xid=1`, `WindowStackForMonitor(0)`, `GetPid()`, `BAMF WAYLAND INTEGRATION TEST PASSED` (`test_bamf_integration exit=0`).
   * **Süit 2 (`--smoke-exercise-wm` + `test_nested_client`):**
     * `[PASS] Two xdg_toplevel windows observed via zwlr_foreign_toplevel_manager_v1.`
     * `[PASS] Maximize & minimize via zwlr_foreign_toplevel_handle_v1 verified.`
     * `[PASS] ext-session-lock-v1 lock/unlock cycle verified.`
     * `[PASS] Live nested Expo (300ms) entered.`
     * `[PASS] Live nested Spread (spacing=20) entered.`
     * `NESTED CLIENT INTEGRATION TEST PASSED` + `[PASS] Live nested Grid LEFT snap applied.` (`test_nested_client exit=0`).
   * **Süit 3 (`--smoke-exercise-shell` + `bamfdaemon-wayland`):**
     * `[PASS] Live nested Dash (90ms, 6-col) opened & filtered (results=18).`
     * `[PASS] Live nested HUD (90ms, fuzzy score) top match=File > Save.`
     * `[PASS] Live nested Switcher (150px/128px, 250ms) exercised.`
     * `[PASS] Live nested LockScreen activated.`
     * `[PASS] Live nested LockScreen unlocked via key input.`

**Durma Noktası:** Modül 4 (`unity-shell`) başarıyla tamamlandı. Onayınızın ardından **Modül 5 (`settings-indicators`)** aşamasına geçilecektir.
