# Unity 7.4.5 Uygulama & Kabuk Kaynak Kodu Entegrasyon Denetimi (`APP_INTEGRATION_AUDIT.md`)

Bu doküman, `unity-7.4.5-ref/` altındaki Ubuntu 16.04 kaynak paketlerinin (`unity`, `unity-control-center`, `unity-settings-daemon`, `compiz`, `nautilus`, `gnome-terminal`, `gedit`, `rhythmbox`, `indicator-*`, `unity-lens-*`) `debian/patches/` ve kaynak dosyalarının incelenmesiyle çıkarılan resmi entegrasyon sözleşmesini ve Wayland port eşlemesini belgeler.

---

## 1. İncelenen Kaynak Paketler ve Çıkarımlar

### A. Dosya Yöneticisi (`nautilus-3.18.4.is.3.14.3`)
- **CSD / Başlık Çubuğu Davranışı ([0002-Only-use-a-header-bar-in-GNOME-shell.patch](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/nautilus-3.18.4.is.3.14.3/debian/patches/0002-Only-use-a-header-bar-in-GNOME-shell.patch)):**
  - `XDG_CURRENT_DESKTOP` yalnızca `"GNOME"` içerdiğinde `gtk_window_set_titlebar()` çağrısı yapılır; diğer masaüstlerinde (Unity dahil) `GtkHeaderBar` araç çubuğu olarak gömülür veya modern GTK3/4 istemcileri CSD ister.
  - Modern Ubuntu 26.10 uygulamaları (Nautilus, Ptyxis, Libadwaita, GTK3 `GtkHeaderBar`) CSD kullanırken `zxdg_toplevel_decoration_v1` istemci tarafı (`CLIENT_SIDE`) veya dekorasyonsuz protokol izlediğinden, compositor katmanında **yalnızca açıkça `SERVER_SIDE` isteyen XDG toplevel'lara ve `_MOTIF_WM_HINTS` dekorsuz bayrağı taşımayan XWayland pencerelerine** Ambiance SSD başlık çubuğu çizilmelidir.
- **Global Menu ([restore-traditional-menu-bar.patch](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/nautilus-3.18.4.is.3.14.3/debian/patches/restore-traditional-menu-bar.patch)):**
  - `GTK_MODULES=appmenu-gtk-module` + `XDG_CURRENT_DESKTOP=Unity:Unity7` ortamında geleneksel menü çubuğunu `com.canonical.AppMenu.Registrar` (`RegisterWindow`) ve `com.canonical.dbusmenu` üzerinden üst panele aktarır.
- **Launcher İlerlemesi ve Quicklist ([12_unity_launcher_support.patch](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/nautilus-3.18.4.is.3.14.3/debian/patches/12_unity_launcher_support.patch), `17_static_unity_quicklist.patch`):**
  - Dosya kopyalama/taşıma sırasında `libunity` (`unity_launcher_entry_set_progress` / `unity_launcher_entry_set_progress_visible`) ile `com.canonical.Unity.LauncherEntry` D-Bus `Update(s, a{sv})` sinyali yayar (`application://org.gnome.Nautilus.desktop`).
  - Dinamik yer imleri ve standart `[Desktop Action]` Quicklist öğelerini besler.

### B. Uçbirim (`gnome-terminal-3.18.3`)
- **Quicklist ([50_add_unity_quicklist.patch](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/gnome-terminal-3.18.3/debian/patches/50_add_unity_quicklist.patch)):**
  - `.desktop` dosyasına `Actions=New` ve `[Desktop Action New]` (`New Terminal`, `OnlyShowIn=Unity`) ekler. `LauncherView` içindeki `GKeyFile` Quicklist okuyucusu bu eylemleri doğrudan listeler.
- **Varsayılan Kısayol (`unity-settings-daemon` -> `gsd-media-keys-manager.c`):**
  - `Ctrl+Alt+T` kısayolu Ubuntu'da varsayılan uçbirimi (`ptyxis` / `x-terminal-emulator` / `gnome-terminal`) başlatır.

### C. Metin Düzenleyici (`gedit-3.18.3`)
- **CSD Kontrolü ([unity_no_csd.patch](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/gedit-3.18.3/debian/patches/unity_no_csd.patch)):**
  - `in_desktop("Unity")` kontrolü ile `XDG_CURRENT_DESKTOP` içindeki `:` ayırıcılı listede `"Unity"` varsa `gedit-window-unity.ui` şablonunu yükler ve `gtk_header_bar` yerine menü çubuğunu kullanır.
- **OSX/Unity Menü Düzeni (`0001-Use-the-OSX-menubar-layout-for-XFCE-Unity-etc.patch`):** `com.canonical.Unity` ve `com.canonical.AppMenu.Registrar` ile entegredir.

### D. Müzik Çalar (`rhythmbox-3.3`)
- **Quicklist ([07_quicklists.patch](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/rhythmbox-3.3/debian/patches/07_quicklists.patch)):**
  - `.desktop` içine `Actions=PlayPause;Next;Previous;` ve `rhythmbox-client --play-pause / --next / --previous` eylemlerini ekler.
- **Geleneksel Menü (`restore-traditional-menubar.patch`) + MPRIS2:**
  - `data/ui/menubar.ui` ile Global Menu destekler ve `indicator-sound` (MPRIS2 `org.mpris.MediaPlayer2.*` / `playerctl`) üzerinden ses açılır penceresiyle etkileşir.

### E. Unity Çekirdek Kabuğu (`unity-7.4.5+16.04.20190312`) ve Göstergeler
- **`com.canonical.Unity.LauncherEntry` ([LauncherEntryRemote.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/unity-7.4.5+16.04.20190312/launcher/LauncherEntryRemote.cpp)):**
  - Sinyal: `Update(s app_uri, a{sv} properties)` (`application://<desktop_id>`).
  - Özellik anahtarları: `progress` (`double` `0.0..1.0`), `progress-visible` (`bool`), `count` (`int64`), `count-visible` (`bool`), `urgent` (`bool`), `emblem` (`string`), `emblem-visible` (`bool`), `quicklist` (`object path`).
  - İstemci süreci D-Bus'tan ayrıldığında (`NameOwnerChanged`), `LauncherEntryRemoteModel` uzaktan rozet/ilerleme durumunu otomatik temizler.
- **Sistem Ayarları ([cc-appearance-panel.c](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/unity-control-center-15.04.0+16.04.20171130/panels/appearance/cc-appearance-panel.c)):**
  - `org.compiz.unityshell` (`/org/compiz/profiles/unity/plugins/unityshell/`): `icon-size` (`32..64`), `launcher-opacity`, `launcher-hide-mode` (`0/1`), `edge-responsiveness` (`0.2..8.0`).
  - `com.canonical.Unity`: `integrated-menus`, `always-show-menus`.
  - `com.canonical.Unity.Launcher`: `favorites` içindeki `unity://expo-icon` ve `unity://desktop-icon` özel URI'leri çalışma alanları ve masaüstünü göster simgesi durumunu belirler.
  - `org.gnome.desktop.background` (`picture-uri`), `org.gnome.desktop.interface` (`gtk-theme`): Duvar kâğıdı ve GTK teması.
- **Kısayol Haritası (`unityshell.xml.in` + `unity-settings-daemon`):**
  - `Super` (kısa basış <= 250 ms): Dash Home, `Alt` (kısa basış): HUD, `Alt+F2`: Run Command, `Super+S`: Expo, `Super+W`: Spread, `Super+D` / `Ctrl+Super+D`: Show Desktop, `Ctrl+Alt+T`: Terminal, `Super+E`: Dosya Yöneticisi (`nautilus`), `Super+L` / `Ctrl+Alt+L`: Kilit Ekranı.

---

## 2. Wayland Karşılıkları (Bu Depoda Uygulanan)

| Alan | Orijinal X11 Unity 7.4.5 | Wayland Yeniden İnşası |
|---|---|---|
| CSD / SSD Ayrımı | Compiz `gtk-window-decorator` + `_GTK_FRAME_EXTENTS` | `zxdg-decoration-manager-v1` (`SERVER_SIDE` isteyenlere + XWayland `_MOTIF_WM_HINTS` pencere çerçevesine Ambiance SSD; `GtkHeaderBar` / `CLIENT_SIDE` / dekorsuz XDG istemcilerine SSD uygulanmaz) |
| Ortam Değişkenleri | `XDG_CURRENT_DESKTOP=Unity`, `GTK_MODULES=unity-gtk-module` | `XDG_CURRENT_DESKTOP=Unity:Unity7`, `GTK_MODULES=appmenu-gtk-module`, `GTK_CSD=0` zorlanmaz |
| Ayarlar Uygulaması | `unity-control-center` (`cc-appearance-panel.c`) | GTK3 yerel [unity-wayland-settings](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/src/unity_settings_main.cpp) + sistem `gnome-control-center <panel>` köprüleri |
| Launcher Rozet/İlerleme | `LauncherEntryRemoteModel` (`com.canonical.Unity.LauncherEntry`) | [BamfClient.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/BamfClient.cpp) D-Bus aboneliği + [LauncherView.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/LauncherView.cpp) yeşil ilerleme çubuğu & beyaz sayı rozeti |
| Duvar Kâğıdı & Chameleon | `nautilus` masaüstü / `compiz wallpaper` + `BGHash` | [UnityShellController.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-shell/src/UnityShellController.cpp) `picture-uri` yükleyici + ortalama renk -> `BGHash::UpdateFromColor()` |
