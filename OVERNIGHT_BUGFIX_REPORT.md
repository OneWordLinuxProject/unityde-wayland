# Hata Tespiti ve Düzeltme Raporu (`unity-7.4.5-wayland`)

> **Son Güncelleme:** 2026-12-06 09:16 (+03:00)  
> **Kapsam:** Canlı masaüstü testi, kod tabanı analizi, 5 modül birim/entegrasyon testleri, `grim` ekran görüntüsü doğrulaması ve Dalga 1–2 hata düzeltmeleri.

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

1. **Kapanan/Küçültülen Pencere Sonrası Otomatik Odak Geçişi (`WaylandWindowManager.cpp`)** — Planlandı / Uygulanıyor
2. **Nezih Pencere Yerleşimi ve Çalışma Alanı Kenar Koruması (`WaylandWindowManager.cpp`)** — Planlandı / Uygulanıyor
3. **Dash `.desktop` Katalog Tekilleştirmesi (Çift `Claude` İkonu Düzeltmesi) (`DashView.cpp`)** — Planlandı / Uygulanıyor
4. **Üst Panel Açıkken Fareyle Gezerek Menüler/Göstergeler Arası Hızlı Geçiş (`PanelView.cpp`)** — Planlandı / Uygulanıyor
5. **`--smoke-exit` Komut Satırı Takma Adı Desteği (`main.cpp`)** — Planlandı / Uygulanıyor
