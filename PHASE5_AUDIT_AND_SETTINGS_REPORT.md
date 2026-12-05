# Faz 5: Çift Başlık Çubuğu (CSD/SSD) Ayrımı, Unity Ayarlar Uygulaması ve Kaynak Kod Revizyonu Raporu

Bu rapor, Unity 7.4.5 Wayland yeniden inşasının Faz 5 geliştirmelerini, 16.04 kaynak paket incelemesini, canlı GSettings/D-Bus entegrasyonunu ve nested Wayland doğrulama sonuçlarını belgeler.

---

## 1. Yapılan Değişiklikler

### A. Akıllı CSD / SSD Dekorasyon Ayrımı ve Oturum Ortamı
- [wlr_bridge.c](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/wlr_bridge.c):
  - XDG toplevel pencereleri için varsayılan `win->ssd_enabled = false` yapıldı (`NewXdgToplevel`).
  - `ApplyXdgDecorationMode()` yalnızca istemci `zxdg_toplevel_decoration_v1` üzerinde açıkça `WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE` istediğinde `win->ssd_enabled = true` ve `WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE` döndürür; GTK3 `GtkHeaderBar`, Libadwaita ve `CLIENT_SIDE`/dekorasyonsuz Wayland istemcileri çift başlık çubuğu/kenarlık olmadan kendi CSD çerçevelerini çizer.
  - XWayland pencereleri için `XwShouldDecorate()` ve `xw_set_decorations` dinleyicisi ile yalnızca `override_redirect` olmayan ve `_MOTIF_WM_HINTS` no-border/no-title bayrağı taşımayan pencerelere SSD uygulanması sağlandı.
  - `XdgToplevelDestroy()` içinden XDG pencerelerinde geçersiz bellek erişimine yol açan `wl_list_remove(&win->xw_set_decorations.link)` kaldırıldı ve XWayland `XwDestroy()` içinde korundu.
- [main.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/main.cpp) & [run-unity7-wayland.sh](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/run-unity7-wayland.sh):
  - `XDG_CURRENT_DESKTOP=Unity:Unity7`, `GTK_MODULES=appmenu-gtk-module` tanımlandı; `unsetenv("GTK_CSD")` ile GTK istemcilerinin CSD kırması önlendi.
  - `CompositorApp::shutting_down` bayrağı ve callback koruma kontrolleri eklenerek compositor kapanışında client unmap/destroy olaylarının güvenli tamamlanması sağlandı.
- [test_nested_client.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/tests/test_nested_client.cpp):
  - `xdg-decoration-unstable-v1` istemci protokolü bağlandı; `Unity Terminal` (dekorasyonsuz CSD) ve `Unity Files` (`SERVER_SIDE` SSD) olmak üzere iki gerçek pencere eşzamanlı açılarak yan yana test edilebilir hale getirildi.

### B. Tam GTK3 Unity Sistem Ayarları (`unity-wayland-settings`)
- [unity_settings_main.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/src/unity_settings_main.cpp) & [unity-wayland-settings.desktop](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/data/unity-wayland-settings.desktop):
  - **All Settings Overview Grid (`overview`):** `Personal` (`Appearance`, `Desktop & Launcher`, `Language Support`), `Hardware` (`Displays`, `Keyboard & Shortcuts`, `Sound`, `Power`), `System` (`Network`, `User Accounts`, `Details / About`) bölümleri ve başlık çubuğunda canlı arama filtresi (`GtkSearchEntry`).
  - **Appearance -> Look (`appearance`):** Masaüstü önizleme alanı, `/usr/share/backgrounds/` duvar kâğıdı galerisi (`org.gnome.desktop.background` `picture-uri`), `Theme` seçici (`org.gnome.desktop.interface` `gtk-theme`), `Launcher icon size (32px - 64px)` kaydırıcısı ve `Launcher opacity` kaydırıcısı (`org.compiz.unityshell`).
  - **Appearance -> Behavior (`behavior`):** `Auto-hide the Launcher`, `Reveal sensitivity` (`0.2..8.0`), `Enable workspaces` (`unity://expo-icon`), `Add show desktop icon to the Launcher` (`unity://desktop-icon`), menü konumu (`In the menu bar` / `In the window's title bar` -> `integrated-menus`) ve `Always show menus`.
  - **Keyboard & Shortcuts (`keyboard`) & About (`about`):** Unity klavye kısayol tablosu, `/etc/os-release` sistem özeti ve diğer donanım/sistem panelleri için `gnome-control-center <panel>` başlatma köprüleri.
- [GSettingsSync.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/include/unity/settings/GSettingsSync.h), [GSettingsSync.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/src/GSettingsSync.cpp), [SystemIndicators.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/src/SystemIndicators.cpp), [DesktopMenuView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/DesktopMenuView.cpp):
  - `wallpaper_uri`, `gtk_theme`, `workspaces_enabled`, `show_desktop_icon` alanları ve `ResolveSettingsBinaryPath()` eklendi; Launcher Sistem Ayarları simgesi, Masaüstü sağ tık menüsü ("Change Desktop Background...") ve Panel oturum menüsü ("System Settings...", "About This Computer") doğrudan `unity-wayland-settings` ikilisine yönlendirildi.

### C. Uygulama Kaynak Kodu İncelemesi ve Shell Entegrasyonu
- [APP_INTEGRATION_AUDIT.md](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/APP_INTEGRATION_AUDIT.md):
  - `unity-7.4.5-ref/` altına `nautilus`, `gnome-terminal`, `gedit`, `rhythmbox` kaynak paketleri indirilip yamaları incelendi ve Wayland karşılıkları belgelendi.
- [BamfClient.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/BamfClient.h), [BamfClient.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/BamfClient.cpp), [LauncherView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/LauncherView.h), [LauncherView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/LauncherView.cpp):
  - `com.canonical.Unity.LauncherEntry` `Update(s, a{sv})` sinyali ve `NameOwnerChanged` temizliği (`BamfClient::ApplyLauncherEntryUpdate`) eklendi.
  - Launcher karolarına yeşil ilerleme çubuğu (`#72D54B` -> `#4EB828`), sağ üst beyaz sayı rozeti (pill badge), aciliyet çerçevesi ve isteğe bağlı Show Desktop karosu (`SetShowDesktopIcon` / `SetWorkspacesEnabled`) eklendi.
- [UnityShellController.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/UnityShellController.h), [UnityShellController.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/UnityShellController.cpp):
  - `picture-uri` üzerinden duvar kâğıdı yükleme, ortalama renkten `BGHash::UpdateFromColor()` Chameleon Launcher renk güncellemesi, `Ctrl+Alt+T` (Terminal) ve `Super+E` (Files) kısayolları bağlandı.

---

## 2. Derleme ve Birim Test Sonuçları

Tüm modüller `warning_level=2` altında hatasız/uyarısız derlendi ve 5 birim test paketi 0 hata ile geçti:

1. **`nux-wayland`** (`make -C nux-wayland test`):
   - `[PASS] All 12 Nux EasingCurve formulas verified.`
   - `[PASS] AnimateValue<float>, AnimateValue<nux::Color>, and AnimationController::Tick verified.`
   - `[PASS] GLFramebufferObject (128x128 GLES2 FBO) validated.` (`Rendered frames: 30`)
2. **`compositor-core`** (`compositor-core/build/test_wm_unit`):
   - `ALL WM UNIT TESTS PASSED` (`GridManager`, `EdgeBarrierController`, `Expo`/`Spread` yerleşimleri)
3. **`bamf-wayland`** (`meson test -C bamf-wayland/build -v`):
   - `1/1 bamf-wayland:bamf-matcher-unit OK` (`Ok: 1`, `Fail: 0`)
4. **`unity-shell`** (`unity-shell/build/test_shell_unit`):
   - `ALL UNITY SHELL UNIT TESTS PASSED!` (`TestBGHashChameleon`, `TestHudFuzzyMatcherAndView`, `TestDash6ColGridAndPreview`, `TestLauncherAndPanelMetrics`, `TestLockScreenAndPamHook`, `TestBamfFavoritesAndDailyViews` — `ApplyLauncherEntryUpdate` dahil)
5. **`settings-indicators`** (`GSETTINGS_SCHEMA_DIR=.../schemas settings-indicators/build/test_settings_unit`):
   - `ALL SETTINGS & INDICATORS UNIT TESTS PASSED` (`TestGSettingsSyncLive`, `TestSystemTelemetryProbe`, `TestAudioAndNetworkHelpers`)

---

## 3. Canlı Nested Wayland Doğrulama Sonuçları

İzole `XDG_CONFIG_HOME` ve `dbus-run-session` altında sıralı çalıştırılan canlı oturum testleri:

1. **Test A — Ayarlar Overview (`phase5_settings_overview.png`):**
   - Çıkış kodu: `0`
   - `[PASS] GTK3 CSD window ('System Settings') mapped WITHOUT compositor double border (!uw_window_has_ssd).`
   - `[PASS] Live com.canonical.Unity.LauncherEntry (progress=0.68, count=12) verified on Launcher tile.`
   - Görsel inceleme ([phase5_settings_overview.png](file:///home/akay/.gemini/antigravity/brain/151627ed-385c-4258-b20b-be27a2af89a7/phase5_settings_overview.png)): Tek GTK3 `GtkHeaderBar`, `Personal`/`Hardware`/`System` kartları ve Files karosunda yeşil ilerleme çubuğu + `"12"` beyaz rozet doğrulandı.
2. **Test B — Ayarlar Görünüm & Canlı GSettings Senkronizasyonu (`phase5_settings_appearance_live.png`):**
   - Çıkış kodu: `0`
   - `[PASS] GTK3 CSD window ('System Settings') mapped WITHOUT compositor double border (!uw_window_has_ssd).`
   - `[PASS] Live com.canonical.Unity.LauncherEntry (progress=0.68, count=12) verified on Launcher tile.`
   - `[PASS] Live GTK3 unity-wayland-settings slider updated Launcher icon-size=36 width=54.`
   - Görsel inceleme ([phase5_settings_appearance_live.png](file:///home/akay/.gemini/antigravity/brain/151627ed-385c-4258-b20b-be27a2af89a7/phase5_settings_appearance_live.png)): Look/Behavior sekmeleri, canlı duvar kâğıdı galerisi, `36` px değerine ayarlı `Launcher icon size` kaydırıcısı ve genişliği canlı küçülmüş (`54px`) Launcher doğrulandı.
3. **Test C — CSD vs SSD Yan Yana Ayrımı (`phase5_csd_vs_ssd.png`):**
   - Çıkış kodu: `0`
   - `[PASS] CSD vs SSD separation verified: 'Unity Terminal' has_ssd=false, 'Unity Files' has_ssd=true.`
   - `NESTED CLIENT INTEGRATION TEST PASSED`
   - Görsel inceleme ([phase5_csd_vs_ssd.png](file:///home/akay/.gemini/antigravity/brain/151627ed-385c-4258-b20b-be27a2af89a7/phase5_csd_vs_ssd.png)): Soldaki `Unity Terminal` (dekorasyonsuz CSD) çerçevesiz, sağdaki `Unity Files` (`SERVER_SIDE`) ise Ubuntu Ambiance SSD başlık çubuğuyla görüntülendi.
4. **Regresyon Testleri (`--smoke-exercise-daily` ve `--smoke-exercise-mod5`):**
   - Daily-Driver (`test_nested_client`): Çıkış kodu `0`, SSD drag move, Sound slider, Maximize/Restore, DateTime 6x7 Calendar, Super+D, SSD Close (`xdg_toplevel.close`), Alt+F2 RunCommandView ve Desktop sağ tık menüsü `[PASS]` ile tamamlandı.
   - Modül 5 Entegrasyon (`test_mod5_integration`): Çıkış kodu `0`, `MODULE 5 INTEGRATION TEST PASSED` (`AppMenu.Registrar`, `StatusNotifierWatcher`, `PanelService`, `libdbusmenu` HUD/Panel aktivasyonu doğrulandı).
