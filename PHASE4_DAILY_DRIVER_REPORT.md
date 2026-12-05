# Phase 4 — Unity 7.4.5 Wayland Daily-Driver Raporu

Unity 7.4.5 Wayland masaüstü ortamının tüm günlük kullanım (daily-driver) eksikleri tamamlanmış, tüm modüller uyarı/hata olmadan derlenmiş ve canlı nested Wayland + GPU ekran görüntüsü doğrulamalarıyla test edilmiştir.

---

## 1. Tamamlanan 7 Kritik Günlük Kullanım Özelliği

1. **SSD Pencere Dekorasyonu (`zxdg-decoration-manager-v1`) ve Ubuntu Ambiance Başlık Çubuğu:**
   - [wlr_bridge.c](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/wlr_bridge.c) ve [wlr_bridge.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/wlr_bridge.h) içine `wlr_xdg_decoration_manager_v1_create()` entegre edildi ve varsayılan dekorasyon modu `WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE` olarak yapılandırıldı.
   - Her pencere için sahne grafiği konteyner hiyerarşisi (`scene_tree` -> `surface_tree`, `titlebar_buf`, `border_rects[3]`) kuruldu; `uw_window_set_scene_scale_box` (Expo/Spread) yalnızca `&win->surface_tree->node` üzerinde ölçekleme yapacak şekilde güncellendi.
   - Ubuntu Ambiance tema SVG'leri ([unity-shell/assets/window_controls/](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/assets/window_controls/)) kopyalandı (`close`, `minimize`, `maximize`, `unmaximize` × `focused_normal` / `focused_prelight` / `focused_pressed` / `unfocused`).
   - [WindowDecorator.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/WindowDecorator.h) / [WindowDecorator.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/WindowDecorator.cpp): 28 px Ambiance gradyanlı başlık çubuğu (`#595853` -> `#4B4A46` -> `#3C3B37`), sol hizalı SVG pencere kontrol düğmeleri (`Kapat`, `Küçült`, `Ekranı Kapla`) ve başlık metni eklendi; turuncu Close düğmesi tıklamasında `uw_window_close()` (`xdg_toplevel.close` / `wlr_xwayland_surface_close`) gönderildi.

2. **Tam Ekran Entegrasyonu + Pencere Taşıma / Boyutlandırma:**
   - Pencere tam ekran/kaplı (`maximized` / `fullscreen`) olduğunda `SyncWindowDecorationLayout()` SSD başlık çubuğunu ve 1 px kenarlıkları gizler; [PanelView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/PanelView.cpp) sol üst panelde Ambiance SVG düğmelerini (`close_focused_*`, `minimize_focused_*`, `unmaximize_focused_*`) gösterir.
   - [WaylandWindowManager.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/WaylandWindowManager.cpp) içinde açılan çakışan pencereler `+28, +28` kademeli konumlandırıldı (`OnWindowMapped`); `Maximize()`/`Restore()` çalışma alanı geometrisini (`1214x776`) ve önceki pencere konumunu koruyacak şekilde güncellendi.
   - [GridManager.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/GridManager.cpp) sürükle-taşıma (`uw_window_move`), başlık çubuğu çift tıklamasıyla büyütme/geri yükleme, 6 px kenar/köşe yeniden boyutlandırma ve imleç şekli (`n/s/e/w/nw/ne/sw/se-resize` + `override_cursor` koruması), `Alt+Sol` taşıma, `Alt+Sağ` boyutlandırma ve `Alt+F4` kapatma bağlandı.

3. **Masaüstü Sağ Tık Menüsü ve Masaüstünü Göster:**
   - [DesktopMenuView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/DesktopMenuView.h) / [DesktopMenuView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/DesktopMenuView.cpp): Boş masaüstü sağ tıkında (`BTN_RIGHT`, pencere dışı alan) **`New Folder`**, **`Open in Terminal`** ve **`Change Desktop Background...`** menüsü açılır.
   - [UnityShellController.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/UnityShellController.cpp): `Super+D` ve `Ctrl+Super+D` tuşlarıyla `wm_.ShowDesktop()` geçişi eklendi.

4. **Zengin Sistem Göstergeleri (Sound Slider, Wi-Fi, Aylık Takvim, Oturum):**
   - [SystemIndicators.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/include/unity/settings/SystemIndicators.h) / [SystemIndicators.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/src/SystemIndicators.cpp): `ProbeAudioState()`, `SetAudioVolumePercent()`, `ToggleAudioMute()`, `TriggerMediaControl()`, `ProbeNetworkState()` (`nmcli --rescan no`), `SetWifiEnabled()`, `ConnectWifi()` ve `AudioState::DynamicIcon()` eklendi.
   - [PanelView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/PanelView.h) / [PanelView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/PanelView.cpp):
     - **Ses Açılır Penceresi:** Canlı sürüklenebilir Ubuntu turuncu (`#DD4814`) yatay ses kaydırıcısı, sessize alma düğmesi, `%` göstergesi, medya oynatıcı düğmeleri (`Prev` / `Play-Pause` / `Next`) ve `Sound Settings...`.
     - **Ağ Açılır Penceresi:** Canlı `Wi-Fi` On/Off anahtarı ve taranan kablosuz ağ listesi (`nmcli`) + tek tıkla bağlanma.
     - **Takvim Açılır Penceresi:** Etkileşimli `6×7` aylık takvim ızgarası (`Mo..Su`), önceki/sonraki ay okları (`<` / `>`), bugünü `#DD4814` turuncu daire içinde vurgulama, yerel saat/saat dilimi ve `Time & Date Settings...`.
     - **Oturum Menüsü:** `About This Computer`, `System Settings...`, `Lock Screen (Super+L)`, `Log Out...`, `Suspend`, `Restart...`, `Shut Down...`.

5. **Sabit Launcher Favorileri, `.desktop` Quicklistleri ve `Alt+F2` Komut Çalıştırıcısı:**
   - [BamfClient.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/BamfClient.h) / [BamfClient.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/BamfClient.cpp): `BuildMergedApps()` ile sabitlenmiş favori uygulamalar açıldığında sıralaması kaymadan sabit slotlarında kalır (`PinFavorite` / `UnpinFavorite` destekli).
   - [LauncherView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/LauncherView.h) / [LauncherView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/LauncherView.cpp): Sağ tık Quicklist menüsü `GKeyFile` üzerinden `.desktop` `[Desktop Action ...]` eylemlerini okur; ayırıcı çizgisi, `Lock to Launcher` / `Unlock from Launcher` ve çalışıyorsa `Quit` öğelerini listeler.
   - [RunCommandView.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/include/unity/shell/RunCommandView.h) / [RunCommandView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/RunCommandView.cpp): `Alt+F2` kısayoluna özel `Run a command` buzlu cam (blurred glass) iletişim penceresi ve komut geçmişi filtresi eklendi.

6. **XWayland (`wlr_xwayland`) Entegrasyonu:**
   - [compositor-core/meson.build](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/meson.build) içine `xcb` bağımlılığı eklendi.
   - [wlr_bridge.c](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/wlr_bridge.c) içinde `/usr/bin/Xwayland` mevcutsa `wlr_xwayland_create(..., lazy=true)` ve tam `associate`/`dissociate`/kapatma/odak/boyut yaşam döngüsü bağlandı; [main.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/main.cpp) başlatmada `DISPLAY` ortam değişkenini dışa aktarır.

7. **Test ve Görsel Doğrulama Altyapısı:**
   - [main.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/main.cpp) içine `--smoke-exercise-daily` ve `--screenshot-dir` eklendi.
   - [test_nested_client.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/tests/test_nested_client.cpp) kararlı pencere yapısı (`InitWindow`), configure boyutunda SHM tamponu yeniden boyutlandırma ve `poll()` üzerinden `xdg_toplevel.close` olayını yakalayıp temiz çıkma desteğiyle güncellendi.

---

## 2. Derleme ve Test Sonuçları (Tamamen Güncel)

| Bileşen / Test Paketi | Sonuç | Doğrulanan Kapsam |
|---|---|---|
| `settings-indicators`, `compositor-core`, `unity-shell` Meson+Ninja derlemesi | **0 hata, 0 uyarı** | `warning_level=2`, C11 (`wlr_bridge.c`) + C++20 |
| `make -C nux-wayland test` | **PASS** | 12 Nux EasingCurve, `AnimateValue`, `nux::Geometry`, 30 kare GLES2 (`Mesa Intel(R) Graphics (RPL-P)`) |
| `compositor-core/build/test_wm_unit` | **PASS** | GridManager snap math/kısayollar, EdgeBarrierController, Expo/Spread |
| `meson test -C bamf-wayland/build -v` | **OK (0.03s)** | `bamf-matcher-unit` Exec kırpma & `.desktop` hiyerarşisi |
| `unity-shell/build/test_shell_unit` | **PASS** | `TestBGHashChameleon`, `TestHudFuzzyMatcherAndView`, `TestDash6ColGridAndPreview`, `TestLauncherAndPanelMetrics`, `TestLockScreenAndPamHook`, `TestBamfFavoritesAndDailyViews` |
| `settings-indicators/build/test_settings_unit` | **PASS** | `TestGSettingsSyncLive`, `TestSystemTelemetryProbe`, `TestAudioAndNetworkHelpers` |
| Canlı XWayland İstemci Bağlantısı (`WLR_BACKENDS=wayland`) | **PASS** | `XWayland listening on DISPLAY=:2`, lazy Xwayland başlatıldı ve `xcb_connect(":2")` `xcb_connection_has_error = 0` döndü |
| Canlı `bamf-wayland` Nested Entegrasyon (`test_bamf_integration`) | **PASS** | `PathForApplication`, `ActiveWindow`, `ActiveApplication`, `XidsForApplication`, `WindowStackForMonitor`, `GetPid()` doğrulandı |
| Canlı Modül 5 Nested Entegrasyon (`test_mod5_integration --smoke-exercise-mod5`) | **PASS** | `CompositorState`, `com.canonical.AppMenu.Registrar`, `StatusNotifierWatcher`/`PanelService`, canlı HUD + `libdbusmenu` |
| Canlı Faz 4 Daily-Driver Smoke (`--smoke-exercise-daily`) | **PASS** | SSD `(362x269)`, başlık çubuğu sürükleme (`94,52 -> 164,96`), Ses turuncu kaydırıcısı (`59%`), Maximize (`1214x776` + Top Panel SVG düğmeleri), 6×7 Takvim (`5` turuncu daire), Restore, `Super+D`, SSD Close butonuyla istemci kapanışı (`[client] Received xdg_toplevel.close — exiting cleanly.`), Desktop sağ tık menüsü ve `Alt+F2` `RunCommandView` |

---

## 3. Görsel Doğrulama Ekran Görüntüleri (`1280×800`)

* [phase4_ssd_and_sound.png](file:///home/akay/.gemini/antigravity/brain/151627ed-385c-4258-b20b-be27a2af89a7/phase4_ssd_and_sound.png) — 28 px Ubuntu Ambiance SSD başlık çubuğu ("Unity Files", turuncu Kapat + Küçült + Büyüt SVG düğmeleri) ve sağ üstte `%59` Ubuntu turuncu ses kaydırıcısı + medya oynatıcı kontrolleri.
* [phase4_maximized_and_calendar.png](file:///home/akay/.gemini/antigravity/brain/151627ed-385c-4258-b20b-be27a2af89a7/phase4_maximized_and_calendar.png) — Çalışma alanını tam dolduran (`1214×776`) kaplı pencere, üst panel solunda Ambiance SVG `Close`/`Minimize`/`Unmaximize` kontrolleri + `"Unity Files"` ve sağ üstte `#DD4814` turuncu daireyle bugünü işaretleyen `6×7` aylık takvim açılır penceresi.
* [phase4_run_and_desktop_menu.png](file:///home/akay/.gemini/antigravity/brain/151627ed-385c-4258-b20b-be27a2af89a7/phase4_run_and_desktop_menu.png) — SSD Close ile kapatılmış temiz masaüstü, `Alt+F2` `Run a command` buzlu cam penceresi (`ptyx|` -> `ptyxis`) ve masaüstü sağ tık menüsü (`New Folder`, `Open in Terminal`, `Change Desktop Background...`).
