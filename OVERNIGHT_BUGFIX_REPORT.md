# Hata Tespiti ve Düzeltme Raporu (`unity-7.4.5-wayland`)

> **Son Güncelleme:** 2026-12-06 09:50 (+03:00)  
> **Kapsam:** Canlı masaüstü testi, kod tabanı analizi, 5 modül birim/entegrasyon testleri, `grim` / headless ekran görüntüsü doğrulaması ve Dalga 1–3 hata düzeltmeleri.

---

## Dalga 1 (Wave 1) — Çekirdek Protokoller, Girdi, Performans ve Masaüstü UX

### Düzeltilen Hatalar ve Doğrulama Durumu

1. **Eksik Modern Wayland Protokolleri ve Sanal Girdi (`compositor-core/src/wlr_bridge.c`) — Tamamlandı ve Doğrulandı**
   - `wlr_viewporter_create`, `wlr_fractional_scale_manager_v1_create`, `wlr_primary_selection_v1_device_manager_create`, `wlr_data_control_manager_v1_create`, `wlr_virtual_pointer_manager_v1_create` ve `wlr_virtual_keyboard_manager_v1_create` eklendi; ortak `AttachInputDevice()` yardımcısı ve `SAFE_WL_LIST_REMOVE` temizliğiyle entegre edildi. Yinelenen `#define WLR_USE_UNSTABLE` satırı temizlendi.

2. **Tekerlek (Scroll) Olaylarının Kabuk Arayüzüne Yönlendirilmesi (`wlr_bridge.h`, `wlr_bridge.c`, `main.cpp`, `PanelView`, `UnityShellController`) — Tamamlandı ve Doğrulandı**
   - `uw_callbacks_t::on_pointer_axis` callback'i eklendi; Dash/HUD/RunCommand/DesktopMenu/LockScreen/Launcher üzerindeki tekerlek olayları arka pencereye sızdırılmadan tüketiliyor ve Ses göstergesi veya açılır penceresi üzerinde kaydırma yapınca ses seviyesi anlık değişiyor.

3. **`Alt` Tuşu Takılması ve `Super+S` / `Super+W` Sonrası Dash Açılması (`UnityShellController`, `main.cpp`) — Tamamlandı ve Doğrulandı**
   - `UnityShellController::CancelModifierTaps()` eklendi ve `main.cpp` içindeki tüm `Super+S`, `Super+W`, `Ctrl+Super+D`, `Alt+F4`, Grid kısayollarından önce çağrıldı.
   - `Alt` tuşu bırakıldığında HUD/Alt+Tab tetiklense bile `return false` dönülerek önceki pencereye `Alt` release olayının ulaşması ve tuşun takılı kalmaması sağlandı.

4. **`PrintScreen` (`XKB_KEY_Print`) Ekran Görüntüsü Kısayolu (`UnityShellController.cpp`) — Tamamlandı ve Doğrulandı**
   - `PrintScreen` tuşu Türkçe yerelde `~/Resimler/Ekran_Goruntusu_YYYYMMDD_HHMMSS.png` (diğer dillerde `Screenshot_...`) yoluna `grim` ile asenkron ekran görüntüsü kaydeder hale getirildi.

5. **CSD / SSD Çift Başlık Çubuğu ve Arka Pencere Resize-Halo Çakışması (`wlr_bridge.c`, `WindowDecorator.cpp`) — Tamamlandı ve Doğrulandı**
   - `NewXdgToplevel` içinde varsayılan `win->ssd_enabled = false` yapıldı; `ApplyXdgDecorationMode` `zxdg-decoration-manager-v1` istemcilerinde `CLIENT_SIDE` / UBports/Lomiri durumunu koruyup diğerlerine Ubuntu Ambiance SSD çiziyor.
   - `WindowDecorator::HitTest` içinde `if (scene_wid != 0 && scene_wid != wid) continue;` ile arka pencerenin 6px resize halkasının ön pencere tıklamasını çalması engellendi.
   - Canlı `wave1_multiwin_tr.png` görüntüsünde `unity-wayland-settings` (GTK3 CSD), `Dosyalar / Nautilus` (GTK4 CSD) ve `xterm` (XWayland SSD) tek temiz başlık çubuğuyla doğrulandı.

6. **Ana İş Parçacığını Donduran `popen()` Çağrılarının Kaldırılması (`SystemIndicators.h`, `SystemIndicators.cpp`) — Tamamlandı ve Doğrulandı**
   - `IndicatorClient::Refresh()` içindeki `wpctl`/`playerctl`/`nmcli` çağrıları `AsyncProbeState` ile arka plan iş parçacığına alınıp sonuçlar `g_idle_add` ile ana döngüye aktarıldı.

7. **Üst Panel Açılır Menü UX Düzeltmeleri ve Canlı Saat (`SystemIndicators.cpp`, `PanelView.h`, `PanelView.cpp`) — Tamamlandı ve Doğrulandı**
   - `unity-control-center` çağrıları `gnome-control-center` / `nm-connection-editor` ile değiştirildi; açık göstergeye/menüye tekrar tıklayınca açılıp kapanma tutarlı hale getirildi; 15 saniyelik dakika değişim saati zamanlayıcısı eklendi.

8. **Türkçe UTF-8 Girdi ve Backspace Desteği (`Utf8Input.h`, `DashView.cpp`, `HudView.cpp`, `RunCommandView.cpp`, `LockScreenView.cpp`) — Tamamlandı ve Doğrulandı**
   - `xkb_keysym_to_utf8`, `PopBackUtf8` ve `g_utf8_casefold` ile Dash, HUD, `Alt+F2` ve kilit ekranında `ğ, ü, ş, ı, ö, ç` karakterleri ve çok baytlı silme güvenli hale getirildi; Dash arama kapsamına yerelleştirilmiş `Keywords` eklendi.

9. **Global `GSETTINGS_SCHEMA_DIR` Kirliliği, BAMF Başlangıç Yarışı ve Sabit Yollar — Tamamlandı ve Doğrulandı**
   - Oturum betikleri `UNITY_GSETTINGS_SCHEMA_DIR` değişkenine taşındı; `bamf_wayland_tracker.cpp` başlangıçta 4 saniyeye kadar yeniden deneme döngüsü kazandı; `meson.build` içindeki `/home/akay/...` yolları göreli hale getirildi.

### Dalga 1 Doğrulama Özeti
- **Derleme:** 5 modül (`nux-wayland`, `bamf-wayland`, `settings-indicators`, `compositor-core`, `unity-shell`) temiz Release modunda (`ASan` yok) hatasız derlendi.
- **Birim Testleri (5/5 PASS):** `nux-wayland`, `bamf-matcher-unit`, `test_settings_unit`, `test_shell_unit` (yeni `TestWave1Utf8InputDashSearchPanelToggleAndModifiers` dahil), `test_wm_unit`.
- **Canlı Oturum & `grim` Görselleri:**
  - `wave1_desktop_tr.png`: Türkçe üst panel (`Ubuntu Masaüstü`, `6 Aralık Pazar, 08:38`), cam Launcher doğrulandı.
  - `wave1_multiwin_tr.png`: `unity-wayland-settings` (tek CSD başlık + dişli ikonu), `Dosyalar` (tek CSD başlık) ve `xterm` (Ubuntu Ambiance SSD) doğrulandı.
  - `wave1_dash_tr.png`: Türkçe Dash (`Bilgisayarınızda arayın`, `Başlangıç`, `Uygulamalar`, `Dosyalar`, `Müzik`, `Video`) doğrulandı; görsel incelemede çift `Claude` simgesi ve pencere yerleşim sıkışıklığı Dalga 2 için tespit edildi.
- **Kurulum Kuru Çalıştırması:** `./install-gdm3-session.sh --dry-run` doğrulandı (`sudo ./install-gdm3-session.sh` ile sisteme kurulabilir).

---

## Dalga 2 (Wave 2) — Odak Geçişi, Pencere Yerleşimi, Dash Tekilleştirme ve Panel Geçişi

### Düzeltilen Hatalar ve Doğrulama Durumu

1. **Kapanan/Küçültülen Pencere Sonrası Otomatik Odak Geçişi (`WaylandWindowManager.h`, `WaylandWindowManager.cpp`) — Tamamlandı ve Doğrulandı**
   - Etkin pencere kapatıldığında (`OnWindowUnmapped` / `OnWindowDestroyed`) `FocusNextTopmostWindow()` mevcut masaüstündeki (yoksa diğer masaüstlerindeki) en üstteki küçültülmemiş pencereyi otomatik olarak etkinleştiriyor; pencere kalmadıysa `window_focus_changed(0)` ile paneli temizliyor.

2. **Nezih Pencere Yerleşimi ve Çalışma Alanı Kenar Koruması (`WaylandWindowManager.cpp`) — Tamamlandı ve Doğrulandı**
   - Yeni açılan pencereler artık Launcher/Panel kenarına sıfır yapışmak yerine `(workarea.x + 28, workarea.y + 20)` boşlukla açılıyor; çakışan pencereler `(+36, +32)` basamaklanıyor ve sağ/alt çalışma alanı sınırları içinde tutuluyor.

3. **Dash `.desktop` Katalog Tekilleştirmesi (`DashView.cpp`) — Tamamlandı ve Doğrulandı**
   - `IndexCatalog()` içinde `seen_files` ve normalleştirilmiş `ToLower(name) + "|" + ToLower(clean_exec)` tabanlı `seen_entries` filtresi eklendi; `wave2_dash_dedup_tr.png` ekran görüntüsünde yinelenen `Claude` simgesinin tamamen kalktığı görsel olarak doğrulandı.

4. **Üst Panel Açıkken Fareyle Gezerek Menüler/Göstergeler Arası Hızlı Geçiş (`PanelView.cpp`) — Tamamlandı ve Doğrulandı**
   - Bir Global Menu veya Sistem Göstergesi açılır penceresi açıkken imleç üst paneldeki başka bir menü başlığına/göstergesine kaydırıldığında ek tıklama gerektirmeden anında o açılır pencereye geçiliyor.

5. **`--smoke-exit` Komut Satırı Takma Adı Desteği (`compositor-core/src/main.cpp`) — Tamamlandı ve Doğrulandı**
   - Hem `--smoke-exit-ms` hem de `--smoke-exit` parametreleri tanınır hale getirildi.

### Dalga 2 Doğrulama Özeti
- **Derleme:** `compositor-core`, `unity-shell` ve tüm bağımlı hedefler sıfır uyarı/hata ile derlendi.
- **Birim Testleri (5/5 PASS):** `nux-wayland`, `bamf-matcher-unit`, `test_settings_unit`, `test_shell_unit` (yeni `TestWave2DashDedupAndPanelHoverSwitch` dahil), `test_wm_unit`.
- **Görsel Doğrulama:** `wave2_dash_dedup_tr.png` 2 saniyede alındı ve görsel olarak incelendi (`Claude` artık tekil, saat `6 Aralık Pazar, 09:18`, Türkçe arayüz tam).
- **Sisteme Kurulum Notu:** Yapılan tüm iyileştirmeleri kurulu GDM3 oturumuna uygulamak için `sudo ./install-gdm3-session.sh` çalıştırılabilir.

---

## Dalga 3 (Wave 3) — Gerçek Son Kullanıcı E2E Akışı (Dosyalar + LibreOffice, Dock Geçişi, SSD/Panel Kapatma ve Pencere Çerçeveleri)

Kullanıcının canlı senaryoda tespit ettiği 5 kritik sorun (`1. Dosyalar aç`, `2. LibreOffice aç`, `3. Dock simgelerine tıklayarak uygulamalar arası geçiş`, `4. Tam ekran olmayan pencereyi kapatma + pencere çerçeveleri`, `5. Tam ekran pencereyi üst panelden kapatma`) kök nedenleriyle analiz edilip düzeltildi ve canlı 5 adımlı E2E testiyle (`--smoke-e2e-5step`) doğrulandı.

### Kök Nedenler ve Düzeltmeler

1. **Dosyalar (`nautilus` / GTK4) Çökmesi — `SIGFPE` (`1e12 / 0`) (`compositor-core/src/wlr_bridge.c`) — Tamamlandı ve Doğrulandı**
   - `NewOutput()` içinde özel/sanal çıkış modu ayarlanırken `wlr_output_state_set_custom_mode(&state, 1280, 800, 0)` ile `refresh = 0` mHz gönderiliyordu. GTK4 (`libgtk-4.so.1`) kare süresini hesaplarken `1000000000000 / refresh` bölmesi yaptığı için sıfıra bölme (`SIGFPE`) ile kapanıyordu.
   - `NewOutput()` artık `mode && mode->refresh > 0` değilse `60000` mHz (60 Hz) bildiriyor; Nautilus kararlı biçimde açık kalıyor.

2. **Üst Panel Kapatma `[X]` Tıklamasının Launcher Tarafından Yutulması (`LauncherView.cpp`, `UnityShellController.cpp`) — Tamamlandı ve Doğrulandı**
   - Launcher üstteki 24px Top Panel şeridindeki (`ly < 24`) fare olaylarını işliyor ve `pressed == false` olayında `return true` ile olayı yutuyordu; bu nedenle `(12, 12)` noktasındaki tam ekran pencere `[X]` düğmesi çalışmıyordu.
   - `LauncherView` artık `ly < 24.0` alanındaki olayları reddediyor ve yalnızca Launcher sınırları içinde (`ly >= 24 && lx < VisibleWidth()`) olay tüketiyor.
   - `UnityShellController::HandlePointerButton()` tıklamaları sırasıyla `quicklist -> panel_ -> launcher_` şeklinde yönlendiriyor; ayrıca Dock geçişi için `ActivateOrLaunchApp()` ve `GetAppTileCenter()` yardımcıları eklendi.

3. **Dock / BAMF Kimlik Uyuşmazlığı Nedeniyle Uygulamalar Arası Geçiş Yapılamaması (`unity-shell/src/BamfClient.cpp`) — Tamamlandı ve Doğrulandı**
   - `bamfdaemon-wayland` kendi sıralı XID sayaçlarını (`next_xid_`) üretirken `wlr_bridge.c` farklı pencere ID'leri (`uw_window_t->id`) atıyordu; sonuç olarak Dock tıklamaları yanlış veya var olmayan pencere ID'lerine gidiyordu.
   - `BamfClient::BuildMergedApps()` artık canlı pencereleri doğrudan `wm_.GetWindowsInStackingOrder()` (`wm_.IsWindowMapped()`) üzerinden çözümlüyor, `MatchWindowToDesktop()` ile sabitleme yuvalarına (`org.gnome.nautilus`, `libreoffice-writer`/`soffice`, `unity-wayland-settings` vb.) eşliyor ve yalnızca gerçek `wm_` pencere ID'lerini saklıyor.

4. **Pencere Kenarlıkları (`border_rects`), SSD/CSD Politikası ve İlk Açılışta Tam Ekran Yerleşimi (`wlr_bridge.c`, `WaylandWindowManager.cpp`, `unity_settings_main.cpp`, `unity7-wayland-session`) — Tamamlandı ve Doğrulandı**
   - `NewXdgToplevel` ve `ApplyXdgDecorationMode` kendi çerçevesini çizen uygulamalar (`unity-wayland-settings`, `org.unity7wayland.settings`, `ubports`, `lomiri`) dışındaki harici istemcilere varsayılan olarak Ubuntu Ambiance SSD başlık çubuğu (`[X][-][+]`) ve kenarlık uygulayacak şekilde güncellendi; böylece `Nautilus` gibi uygulamalar tam ekran değilken de görünür kapatma düğmesine ve başlık çubuğuna sahip oldu.
   - Tüm tam ekran olmayan SSD ve CSD pencerelerin 4 kenarına 1px net pencere çerçevesi (`border_rects[4]`) eklendi (koyu tema üzerinde koyu pencere ayrımı sağlandı).
   - `OnWindowMapped` artık başlangıçta tam ekran (`uw_window_is_maximized`) açılan LibreOffice gibi pencereleri doğrudan `workarea` (`66, 24, 1214, 776`) içine oturtup `window_maximized` sinyali yayıyor; ayrıca `XdgToplevelCommit` içindeki hatalı `base->initialized` kilidi kaldırıldı ve `XdgToplevelMap` metadata değişimini tetikliyor.
   - `unity7-wayland-session` sistem geneli `libgtk-nocsd` / `GTK_CSD=0` değişkenlerini temizliyor ve `unity_wayland_settings` kendi GTK3 başlık çubuğu düzenini `"close,minimize,maximize:"` olarak ayarlıyor.

### Dalga 3 Doğrulama Özeti
- **Birim Testleri (5/5 PASS):** `test_easing_unit`, `test_matcher_unit`, `test_settings_unit`, `test_shell_unit` (yeni `TestWave3PanelCloseNotSwallowedAndBamfMatch` dahil), `test_wm_unit`.
- **5 Adımlı Canlı E2E Testi (`unity7-compositor --startup "nautilus --new-window & libreoffice --writer &" --smoke-e2e-5step`, ALL PASS):**
  1. `wave3_step1_open.png`: Dosyalar (`ssd=1`, `95,44 890x550`) ve LibreOffice Writer (`max=1`) birlikte açıldı; Dock'ta ikisi için de çalışan işaretleri görünüyor.
  2. `wave3_step2_switch_nautilus.png`: `[PASS][E2E STEP 2]` Dock tıklaması (`33,117`) ile Dosyalar odağa alındı; Ubuntu Ambiance SSD başlık çubuğu `[X][-][+]` ve 1px pencere çerçevesi görsel olarak doğrulandı (arkadaki LibreOffice `workarea` sınırları içinde).
  3. `wave3_step3_switch_libreoffice.png`: `[PASS][E2E STEP 3]` Dock tıklaması (`33,177`) ile LibreOffice Writer tekrar öne ve odağa alındı.
  4. `wave3_step4_nautilus_closed.png`: `[PASS][E2E STEP 4]` Tam ekran olmayan Dosyalar penceresinin SSD `[X]` düğmesine (`112,58`) tıklanarak kapatıldı (`lo_alive=1`, `focus_returned=1`, aktif pencere LibreOffice Writer).
  5. `wave3_step5_libreoffice_closed.png`: `[PASS][E2E STEP 5]` Üst Panel `[X]` düğmesine (`12,12`) tıklanarak tam ekran LibreOffice Writer kapatıldı; masaüstü temiz kaldı.
- **Sisteme Kurulum Durumu:** `./install-gdm3-session.sh --dry-run` doğrulandı (`sudo -n` parolasız sudo olmadığı için sistem dizinlerine kopyalama kullanıcı tarafından `sudo ./install-gdm3-session.sh` ile çalıştırılmalıdır).

