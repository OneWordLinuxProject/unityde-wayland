# Unity 7.4.5 -> Wayland Teknik Mimari ve Port Şartnamesi (`TECHNICAL_SPEC.md`)

**Referans Kaynak Sürümü:** Ubuntu Xenial (`unity 7.4.5+16.04.20190312`, `nux 4.0.8+16.04.20180622.2`, `bamf 0.5.3~bzr0+16.04.20180209`, `compiz 1:0.9.12.3+16.04.20180221` ve ilgili 13 yardımcı paket)  
**Hedef Dil / Standart:** C++17/20, C11, Vala/GLib (uyumlu servisler için)  
**Temel Kural:** Orijinal Unity 7.4.5 kaynak kodlarındaki piksel boyutları, renk kodları (RGBA), tipografi ağırlıkları, `nux::animation` eğrileri/süreleri, kısayollar, GSettings anahtarları ve D-Bus arayüzleri %100 korunur.

---

## 1. Grafik Motoru (`nux` -> Wayland / EGL + OpenGL ES 2.0 Portu)

### 1.1 Orijinal `nux` Kaynak Kodundaki X11 / GLX Bağımlılık Envanteri

`nux-4.0.8+16.04.20180622.2/NuxGraphics/` ve `Nux/` içinde yapılan incelemede:
1. **`GraphicsDisplayX11.h` & `GraphicsDisplayX11.cpp` (2908 satır):**
   * `XOpenDisplay(0)`, `DefaultScreen(m_X11Display)`, `XVisualInfo`, `Colormap`, `XIC` (XIM/XIC metin girişi), `XF86VidModeGetAllModeLines`, `XineramaQueryScreens`.
   * Pencere ve yabancı bağlam oluşturma: `DisplayAccessController::CreateGLWindow` ve `CreateFromForeignWindow` ([GLWindowManager.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/nux-4.0.8+16.04.20180622.2/NuxGraphics/GLWindowManager.cpp#L99-L152)).
   * **Kritik Bulgu:** `GraphicsDisplayX11.h` (satır 94–98) ve `GraphicsDisplayX11.cpp` (satır 486–690, 724–728) hâlihazırda `#ifdef NUX_OPENGLES_20` bayrağı altında `EGLDisplay`, `EGLConfig`, `EGLSurface`, `EGLContext` (`EGL_OPENGL_ES_API`, `EGL_CONTEXT_CLIENT_VERSION = 2`) ve `CreateFromOpenGLWindow(Display*, Window, EGLContext)` yolunu içermektedir. Ancak EGL display kaynağı hâlâ `(EGLNativeDisplayType)m_X11Display` ve yüzey `(EGLNativeWindowType)m_X11Window` üzerine kuruludur.
   * Girdi ve olay döngüsü: `ProcessXEvent`, `ProcessForeignX11Event`, `XQueryKeymap`, `XLookupString`, `XGrabKeyboard`, `XGrabPointer`, `Xdnd*` atomları (`XdndPosition`, `XdndEnter`, `XdndDrop` vb.).
2. **`XInputWindow.h` & `XInputWindow.cpp`:**
   * `XCreateWindow(..., override_redirect, ...)` ile Launcher, Panel, Dash ve HUD için görünmez girdi yakalama pencereleri (`_NET_WM_WINDOW_TYPE_DOCK`, `_NET_WM_STRUT_PARTIAL`, `WM_TAKE_FOCUS`, `XdndAware`).
3. **`Events.h` & `VirtualKeyCodesX11.h`:**
   * `nux::Event` yapısı (`NUX_EVENT_BUTTON1_DOWN`, `NUX_EVENT_MOUSEWHEEL`, `NUX_MOUSEWHEEL_DELTA = 120`, `double_click_time_delay = 400` ms) ve X11 keysym eşlemeleri (`#elif defined(NO_X11)` dalı mevcut).
4. **Korunacak Çekirdek Katmanlar:**
   * Sahne grafiği ve GL soyutlaması: `GraphicsEngine`, `GpuDevice` (`NUX_OPENGLES_20` piksel formatları ve GLSL yolu: `RenderingPipeGLSL.cpp`, `IOpenGLGLSLShader.cpp`, `GLDeviceFrameBufferObject.cpp`).
   * Animasyon alt sistemi ([Animation.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/nux-4.0.8+16.04.20180622.2/NuxCore/Animation.h#L35-L110) & [EasingCurve.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/nux-4.0.8+16.04.20180622.2/NuxCore/EasingCurve.h#L31-L69)): `nux::animation::Animation`, `AnimateValue<T>`, `EasingCurve::Type` (`Linear`, `InQuad`, `OutQuad`, `InOutQuad`, `BackEaseIn`, `BackEaseOut`, `BackEaseInOut`, `BounceIn`, `BounceOut`, `BounceInOut`, `ExpoEaseIn`, `ExpoEaseOut`).

### 1.2 Wayland / EGL+GLES2 Hedef Mimarisi (`nux-wayland`)

1. **`GraphicsDisplayWayland` (`GraphicsDisplayX11` yerine):**
   * **İki çalışma kipi:**
     * *Compositor İçi (Gömülü) Kip:* `CreateFromCompositorContext(EGLDisplay, EGLContext, wlr_renderer*)` — Compositor'ın mevcut DRM/GBM `EGLDisplay` + `EGLContext` bağlamını paylaşır; her UI katmanı için FBO (`GLFramebufferObject`, `GL_FRAMEBUFFER`) içine render eder ve compositor sahne düğümü olarak birleştirilir.
     * *Bağımsız Wayland İstemci Kipi (Test/Araçlar):* `wl_display_connect()`, `wl_egl_window_create()`, `eglGetPlatformDisplayEXT(EGL_PLATFORM_WAYLAND_KHR, wl_display, ...)`.
   * `NUX_OPENGLES_20` derleme makrosu aktif tutulur; desktop GL (`GLX`, `XF86VidMode`, `Xinerama`) kod yolları tamamen kaldırılır.
2. **Girdi İşleme (`wl_seat` + `xkbcommon`):**
   * `XEvent` / `XLookupString` yerine compositor veya `wl_seat` üzerinden gelen `wl_pointer` (motion, button, axis -> `NUX_MOUSEWHEEL_DELTA = 120` ölçeklemesi), `wl_keyboard` (`xkb_keymap`, `xkb_state_key_get_syms`, `xkb_state_key_get_utf8` -> `nux::Event::dtext` ve `NUX_VK_*`), `wl_touch` -> `nux::GestureEvent` eşlemesi yapılır.
   * `XInputWindow` sınıfı kaldırılır; yerine compositor içinde yüzey tabanlı girdi yönlendirme veya `zwlr_layer_surface_v1` klavye etkileşim kipleri (`EXCLUSIVE` / `ON_DEMAND` / `NONE`) geçirilir.
   * `Xdnd*` sürükle-bırak mekanizması `wl_data_device` / `wl_data_source` / `wl_data_offer` ile eşlenir (`nux::DndAction` korunarak).
   * `XGrabPointer` / `XGrabKeyboard` çağrıları compositor içinde `seat` grab durumuna (ör. `wlr_seat_pointer_notify_*` yönlendirmesi ve Dash/HUD/Quicklist açıkken dışarı tıklama tespiti -> `mouse_down_outside_pointer_grab_area`) taşınır.

---

## 2. Pencere Yöneticisi ve Kabuk (`unity` + `compiz` -> `wlroots` Compositor)

### 2.1 Compiz ve `UnityScreen` / `UnityWindow` Analizi

`unityshell.h`, `unityshell.cpp` ve `unity-shared/WindowManager.h` üzerinden çıkarılan Compiz bağımlılıkları:
1. **`UnityScreen` Arayüzleri (`unityshell.h` satır 109–120):**
   * `ScreenInterface`, `CompositeScreenInterface`, `GLScreenInterface`, `ScaleScreenInterface`, `BaseSwitchScreen`, `UnityshellOptions`.
   * Kritik kancalar: `preparePaint(int ms)`, `donePaint()`, `glPaintOutput(...)`, `glPaintTransformedOutput(...)`, `handleCompizEvent("expo" | "scale" | "wall", ...)`, `enterShowDesktopMode()`, `leaveShowDesktopMode()`, `layoutSlotsAndAssignWindows()` (Spread düzeni), `averageColorChangeNotify()`.
2. **`UnityWindow` Arayüzleri (`unityshell.h` satır 434–445):**
   * `WindowInterface`, `GLWindowInterface`, `CompositeWindowInterface`, `ShowdesktopHandlerWindowInterface`, `ScaleWindowInterface`, `BaseSwitchWindow`.
   * Kritik kancalar: `minimize()`, `unminimize()`, `focus()`, `activate()`, `glPaint()`, `glDraw()`, `damageRect()`, `windowNotify()`, `moveNotify()`, `resizeNotify()`, `stateChangeNotify()`, `place()` (`tryNotIntersectUI` ile Launcher/Panel altına pencere koymama), `scalePaintDecoration()`.
3. **`unity::WindowManager` Soyutlama Katmanı (`WindowManager.h`):**
   * Unity kabuğunun (Launcher, Panel, Dash, HUD, Switcher, Lockscreen) pencere yöneticisinden beklediği tüm operasyonlar zaten `unity::WindowManager` soyut sınıfında izole edilmiştir (`GetActiveWindow`, `GetWindowsInStackingOrder`, `Maximize`, `Minimize`, `InitiateExpo`, `TerminateExpo`, `ScaleWindowGroup`, `ShowDesktop`, `GetWorkAreaGeometry`, `SetWindowIconGeometry`, `window_mapped`, `window_focus_changed`, `initiate_expo`, `initiate_spread` vb.).
   * `compiz` tarafında yalnızca şu eklentilerin davranışı devralınır:
     * **`expo` (`expo.xml.in`):** `<Super>s`, animasyon süresi `0.3` sn (`300` ms), `x_offset` / `y_bottom_offset` değerleri Launcher genişliğine dinamik ayarlanır ([unityshell.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/unity-7.4.5+16.04.20190312/plugins/unityshell/src/unityshell.cpp#L4158-L4184)).
     * **`scale` / Spread (`scale.xml.in`):** `<Super>w` (tüm pencereler), `<Super><Shift>w` (tüm çalışma alanları), `Control+Super+w` (aktif uygulama pencereleri), `speed = 5.0`, `timestep = 0.1`, `spacing = 20`, `hover_time = 750` ms, `overlay_icon = 1`, `x_offset` / `y_bottom_offset` Launcher'a göre ayarlı (yalnızca `LAUNCHER_HIDE_NEVER` değilse `0` verilir).
     * **`grid` (`grid.xml.in`):** `Control+Alt+KP_1..9` ve `Control+Super+{Up,Down,Left,Right}`, kenar yakalama eşikleri (`top_edge_threshold = 15`, `bottom_edge_threshold = 15`, `snapoff_threshold = 50`, `draw_indicator = true`, `outline_color` / `fill_color` Unity `BGHash` / turuncu vurgu uyumlu).

### 2.2 Orijinal Kaynak Koddan Çıkarılan Birebir UI Metrikleri, Renkler ve Animasyonlar

| Bileşen | Kaynak Dosya | Piksel Boyutu / Düzen | Renk (RGBA) / Blur / Tipografi | Animasyon Süresi & Easing (`nux::animation`) |
|---------|--------------|-----------------------|--------------------------------|----------------------------------------------|
| **Top Panel** | `PanelStyle.cpp`, `PanelMenuView.cpp`, `unityshell.xml.in` | Yükseklik: `24_em` (`BASE_PANEL_HEIGHT = 24`), pencere butonları `16_em` (`BUTTONS_PADDING = 1`), sol dolgu `4_em`, menü arası `6px` | `GtkStyleContext` (`UnityPanelWidget`, `.unity-panel`), `panel_opacity = 1.0`, `panel_opacity_maximized_toggle = false` | Menü fade-in: `100 ms`, fade-out: `120 ms`; yeni uygulama menü keşfi: `200 ms` in / `300 ms` out (`2 sn` bekleme) |
| **Launcher** | `Launcher.cpp`, `LauncherOptions.cpp`, `unityshell.xml.in` | İkon `48_em`, karo `54_em` (`tile_size = 54`), ikon dolgu `6_em`, ikon arası `5_em`, sağ kenar çizgisi `1_em`, deadzone `15px` | `launcher_opacity = 0.6667`, `BGHash` ortalama rengi veya `background_color` override; aktif arka ışık `BACKLIGHT_STRENGTH = 0.9f` | `ANIM_DURATION_SHORT = 125 ms`, `ANIM_DURATION_SHORT_SHORT = 100 ms`, `ANIM_DURATION = 200 ms`, `ANIM_DURATION_LONG = 350 ms`, `ANIM_DURATION_DASH_SHOWING = 90 ms`, `START_DRAGICON_DURATION = 250 ms`; Super tap: `250 ms` |
| **BGHash (Chameleon)** | `BGHash.cpp`, `BGHash.h` | Duvar kâğıdı ortalama renginden dinamik palet eşleme | Varsayılan `Aubergine(0x3E, 0x20, 0x60)`; gri tonlama `(46, 52, 54, a=0.72f)`; 12 palet rengi (`0x540e44` .. `0x2c0d46`, `a=0.72f`) | `TRANSITION_DURATION = 500 ms` |
| **Dash** | `DashController.cpp`, `DashView.cpp`, `dash-widgets.json`, `BackgroundEffectHelper.cpp`, `OverlayRenderer.cpp` | `DASH_TILE_HORIZONTAL_COUNT = 6`, `DASH_DEFAULT_CATEGORY_COUNT = 3`, filtre paneli `330px`, sağ boşluk `35_em`, iç köşe yarıçapı `5_em` | `regular-text`: `#ffffff` `13px`, `Ubuntu` ailesi; `preview-heading`: `30px`/`17px`; `separator`: `#ffffff` `0.15` alpha; `LINE_COLOR = White * 0.07f`; Aktif Blur (`BLUR_RADIUS = 3`, `sigma_high = 5.0f`, `sigma_med = 3.0f`) | Dash açılış/kapanış fade: `90 ms` (`FADE_DURATION = 90`); Preview geçişleri: `250 ms` (`PREVIEW_ANIMATION_LENGTH = 250`), `EasingCurve::Type::Linear` / `InQuad` |
| **HUD** | `HudController.cpp`, `HudView.cpp` | Varsayılan `960_em x 276_em`, içerik `939_em`, dolgu `T:11 B:10 L:11 R:0_em` | `OverlayOwner::Hud` renderer (Dash ile aynı BGHash + Aktif Blur) | Fade: `90 ms` (`FADE_DURATION = 90`); Büyüme animasyonu: `90 ms` (`90*1000 us`), büyüme öncesi bekleme: `32 ms` |
| **Expo & Spread** | `compiz/expo.xml.in`, `compiz/scale.xml.in` | Expo: çalışma alanı ızgarası (`x_offset = launcher_size`); Spread: `spacing = 20` | Expo aktif çalışma alanı kenarlığı / arka plan karartması; Spread pencere başlık + kapatma butonu (`paintFakeDecoration`) | Expo: `300 ms` (`0.3 s`); Spread: `speed = 5.0`, `hover_time = 750 ms` |

### 2.3 `wlroots` Compositor Çekirdek Mimarisi (`compositor-core`)

* **Tek Süreçli Entegre Compositor (Unity 7.4.5'in Compiz + Nux modelinin doğrudan Wayland karşılığı):**
  * `wlroots` (`wlr_backend`, `wlr_renderer` [GLES2], `wlr_allocator`, `wlr_scene`, `wlr_xdg_shell`, `wlr_layer_shell_v1`, `wlr_xwayland` [opsiyonel X11 uygulama uyumluluğu]) üzerine C++17/20 ile kurulur.
  * **Sahne Grafiği Katmanları (`wlr_scene_tree` sıralaması alttan üste):**
    1. `background_layer`: Masaüstü duvar kâğıdı + `BGHash` renk örneklemesi.
    2. `normal_windows_layer`: `xdg_toplevel` yüzeyleri (Grid/kenara yaslama, pencere dekorasyonları `decorations/` SSD).
    3. `fullscreen_layer`: Tam ekran yüzeyler (`always_on_top` / fullscreen occlusion kontrolü).
    4. `unity_shell_layer`: `nux-wayland` FBO çıktıları (Panel, Launcher, Dash, HUD, Switcher, ShortcutHints) doğrudan GLES2 dokusu (`wlr_texture_from_gles2` / paylaşımlı EGL bağlamı) olarak veya `zwlr_layer_surface_v1` düğümleri olarak render edilir; Dash/HUD altındaki pencereler `BackgroundEffectHelper` blur shader'ı (`sigma_high = 5.0f`, `BLUR_RADIUS = 3`) ile gerçek zamanlı bulanıklaştırılır.
    5. `expo_spread_layer`: Expo (`Super+S`) ve Spread (`Super+W` / `Ctrl+Super+W`) modlarında `xdg_toplevel` yüzeylerinin canlı `wlr_scene_buffer` kopyaları 3B/2B ölçekleme matrisi ve `300 ms` animasyon eğrileriyle çizilir; sahte başlık çubuğu (`paintFakeDecoration`) ve kapatma ikonu (`close_button_geo_`) compositor içinde yönetilir.
    6. `lockscreen_layer`: `ext-session-lock-v1` aktifken tüm girdi ve görüntü yalnızca kilit yüzeyine yönlendirilir (`CanBypassLockScreen()` hariç).
  * **`unity::WaylandWindowManager`:** `unity::WindowManager` arayüzünü `wlr_scene` / `wlr_xdg_toplevel` / `wlr_seat` üzerinde uygular. Böylece Launcher, Panel, Dash, HUD ve Switcher C++ kodları değişiklik olmadan çalışır.
  * **Kenar Bariyerleri (`EdgeBarrierController`):** `wlr_pointer` hareket hızı ve yönü izlenerek Launcher'ın `reveal_pressure = 20`, `overcome_pressure = 20`, `decay_rate = 15`, `stop_velocity = 65`, `edge_passed_disabled_ms = 1000` parametreleri X11 pointer barrier olmadan birebir simüle edilir.

---

## 3. Pencere Eşleştirme ve Uygulama Takibi (`bamf` -> Wayland Foreign Toplevel)

### 3.1 Orijinal `bamf` Analizi

`bamf-0.5.3~bzr0+16.04.20180209/src/` incelemesi:
* **`bamf-legacy-screen.c` & `bamf-legacy-window.c`:**
  * `WnckScreen` ve `WnckWindow` sarmalayıcılarıdır (`wnck_window_get_class_instance_name`, `wnck_window_get_class_group_name`, `wnck_window_get_name`, `wnck_window_get_role`, `wnck_window_needs_attention`, `wnck_window_is_skip_tasklist`).
  * `libsn` (`SnMonitorContext`) ile başlangıç bildirimlerini (`WINDOW_OPENING`, `WINDOW_OPENING_COMPLETED`) takip eder.
  * `libgtop-2.0` (`glibtop_get_proc_args`, `glibtop_get_proc_wd`) ile sürecin çalıştırma satırını ve çalışma dizinini alır.
* **`bamf-matcher.c` (3296 satır):**
  * Pencere -> `.desktop` eşleştirme hiyerarşisi:
    1. `--desktop_file_hint` komut satırı veya `BAMF_DESKTOP_FILE_HINT` ortam değişkeni.
    2. `_BAMF_DESKTOP_FILE` pencere özelliği (X11) / Wayland `app_id`.
    3. `bamf-2.index` veritabanı üzerinden `WM_CLASS` (`class_instance_name` / `class_name`) ve temizlenmiş `Exec` adı (`EXEC_BAD_PREFIXES`, `EXEC_BAD_SUFIXES`, `EXEC_GOOD_PREFIXES`, `CLASS_BAD_VALUES` filtreleriyle).
* **D-Bus Sözleşmesi (`org.ayatana.bamf.xml`, `org.ayatana.bamf.view.xml`):**
  * `org.ayatana.bamf.matcher`: `XidsForApplication`, `RunningApplications`, `RunningApplicationsDesktopFiles`, `ApplicationForXid`, `ActiveWindow`, `ActiveApplication`, `WindowStackForMonitor`, `ViewOpened`/`ViewClosed`/`ActiveApplicationChanged`/`ActiveWindowChanged`/`StackingOrderChanged` sinyalleri.
  * `org.ayatana.bamf.view`, `org.ayatana.bamf.application`, `org.ayatana.bamf.window` (`GetXid`, `GetPid`, `Monitor`, `Maximized`).

### 3.2 Wayland Port Tasarımı (`bamf-wayland`)

* `BamfLegacyScreen` ve `BamfLegacyWindow` sınıfları zaten GObject sanal metot tablosuna (`BAMF_LEGACY_WINDOW_GET_CLASS`) sahiptir (`bamf-legacy-window.c` satır 69–178). `libwnck` / `X11` arka ucu yerine **`BamfWaylandScreen`** ve **`BamfWaylandWindow`** alt sınıfları yazılır:
  * **Protokol:** Compositor tarafından sunulan `zwlr_foreign_toplevel_manager_v1` ve `zwlr_foreign_toplevel_handle_v1` olayları (`title`, `app_id`, `state` [`MAXIMIZED`, `MINIMIZED`, `ACTIVATED`, `FULLSCREEN`], `output_enter`/`output_leave`, `done`, `closed`) dinlenir.
  * **Sentetik Toplevel ID (`guint32`):** D-Bus arayüzündeki `xid` (`u` / `au`) parametrelerini bozmamak için her `zwlr_foreign_toplevel_handle_v1` nesnesine benzersiz ve kararlı bir `uint32_t` tanıtıcı (`toplevel_id`) atanır. `Unity` içindeki `Window` ve `ApplicationWindow::window_id()` bu tanıtıcıyı kullanır.
  * **PID ve Ek Meta Veri:** `zwlr_foreign_toplevel_manager_v1` tek başına PID sağlamadığı için compositor hafif bir yardımcı protokol (`unity_toplevel_metadata_v1` veya D-Bus köprüsü) üzerinden `wl_client_get_credentials()` ile aldığı `pid` ve yığınlama sırasını (`WindowStackForMonitor`) `bamfdaemon`'a iletir. `libgtop` ile `Exec` analizi ve `bamf-2.index` eşleştirmesi %100 aynı kalır; `app_id` doğrudan `.desktop` dosya adı olarak birinci sınıf eşleştirme ipucu sayılır.
  * **Sonuç:** Launcher ikonları, çalışan uygulama noktaları (pips), sağ tık Quicklist menüleri ve `libunity` istemcileri değişmeden çalışır.

---

## 4. Global Menu, HUD ve Sistem Göstergeleri (D-Bus IPC Katmanı)

### 4.1 Orijinal D-Bus ve IPC Analizi

1. **Global Menu (`indicator-appmenu` + `libdbusmenu` + `PanelMenuView.cpp`):**
   * `indicator-appmenu` oturum bus'ında `com.canonical.AppMenu.Registrar` servisini yayınlar ([application-menu-registrar.xml](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/indicator-appmenu-15.02.0+16.04.20151104/src/application-menu-registrar.xml#L12-L82)):
     * `RegisterWindow(u windowId, o menuObjectPath)`
     * `UnregisterWindow(u windowId)`
     * `GetMenuForWindow(u windowId) -> (s service, o menuObjectPath)`
     * Sinyaller: `WindowRegistered`, `WindowUnregistered`.
   * Menü ağacı `com.canonical.dbusmenu` ([dbus-menu.xml](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref/libdbusmenu-16.04.1+16.04.20160927/libdbusmenu-glib/dbus-menu.xml)) üzerinden `GetLayout`, `Event`, `AboutToShow`, `LayoutUpdated` çağrılarıyla taşınır; ayrıca `org.gtk.Menus` / `GMenuModel` (`window-menu-model.c`) desteği bulunur.
   * Unity tarafında `services/unity-panel-service` (`com.canonical.Unity.Panel.Service.Desktop`, `/com/canonical/Unity/Panel/Service`) `libappmenu.so` ve diğer `indicator-*` eklentilerini yükler; `UnityCore/DBusIndicators.cpp` ve `AppmenuIndicator.cpp` üzerinden `PanelMenuView`'a aktarır.
2. **HUD (`Hud.cpp`, `HudController.cpp`, `unityshell.cpp`):**
   * `Alt` tuşuna kısa basılıp bırakıldığında (`show_hud` varsayılan `<Alt>`), `UnityScreen::ShowHud()` tetiklenir; `Alt` basılı tutulduğunda ise `show_menu_bar` (`show-menus-now-delay = 180 ms`) ile üst panel menüleri gösterilir.
   * `UnityCore/Hud.cpp`, `com.canonical.hud` (`/com/canonical/hud`) D-Bus servisi üzerinden `StartQuery` / `UpdatedQuery` / `ExecuteQuery` çağrılarıyla aktif uygulamanın menü ağacında bulanık arama yapar (varsayılan `request_number_of_results = 6`).
3. **Sistem Göstergeleri (`indicator-application`, `indicator-datetime`, `indicator-sound`, `indicator-power`, `indicator-session`):**
   * `indicator-application`: `com.canonical.indicator.application.service` ve `org.kde.StatusNotifierWatcher` / `org.kde.StatusNotifierItem` (SNI) köprüsünü sağlar.
   * `indicator-datetime`, `indicator-sound`, `indicator-power`, `indicator-session`: Bağımsız D-Bus servisleri olarak çalışıp `GMenu` / `libayatana-indicator` / `libindicator` arayüzüyle `unity-panel-service` tarafından toplanır.

### 4.2 Wayland IPC ve Pencere Kimliği Çözümü

* **Temel Problem:** Wayland istemcileri X11 `Window` ID'sine sahip değildir; ancak `appmenu-gtk-module` / `appmenu-qt5` veya GTK/Qt platform eklentileri `RegisterWindow(windowId, menuObjectPath)` çağırmak için bir `uint32_t` tanıtıcıya ihtiyaç duyar.
* **Çözüm Mimarisi (Çift Yollu Köprü):**
  1. **Yerel Wayland Uygulamaları (`GTK3/4`, `Qt5/6`):**
     * GTK için `org.gtk.Menus` / `org.gtk.Actions` (`GTK_APPLICATION_ID` + `_GTK_UNIQUE_BUS_NAME` / `xdg_toplevel` `app_id` + PID eşleşmesi) ve özel Wayland protokol uzantısı (`zwp_appmenu_v1` / KDE `org_kde_kwin_appmenu` uyumlu protokol) doğrudan compositor'a `(wl_surface, service_name, object_path)` bildirir.
     * Compositor, ilgili `wl_surface`'in `bamf-wayland` sentetik `toplevel_id` değerini bulup `com.canonical.AppMenu.Registrar.RegisterWindow(toplevel_id, path)` kaydını senkronize eder.
  2. **XWayland Uygulamaları:** Gerçek X11 `windowId` üzerinden mevcut `appmenu-gtk-module` / `appmenu-qt5` doğrudan `AppMenu.Registrar`'a kaydolur; compositor `Xwayland` yüzeyinin `xid`'sini `bamf-wayland` ile eşler.
* **HUD ve `Alt` Tuşu Yakalama:** Compositor `wl_keyboard` katmanında `Alt_L`/`Alt_R` tekil bas-bırak (tap) olayını (arada başka tuş veya pointer tıklaması olmadan bırakılma) ayırt eder ve `HudController` + `PanelMenuView::show_now_activated_` davranışını birebir tetikler.
* **Sistem Göstergeleri:** `unity-panel-service-wayland` (X11 `KeyBinding` ve `gdk_x11` bağımlılıklarından arındırılmış), `indicator-datetime`, `indicator-sound`, `indicator-power`, `indicator-session` ve `indicator-application` (`org.kde.StatusNotifierWatcher`) servislerini aynı `com.canonical.Unity.Panel.Service.Desktop` D-Bus arayüzü üzerinden Unity Panel'e bağlar; açılır menüler `zwlr_layer_surface_v1` / popup yüzeyi olarak konumlandırılır.

---

## 5. Ayarlar, Kısayollar ve Kilit Ekranı (`GSettings`, `unity-control-center`, `unity-greeter`)

### 5.1 Kritik GSettings Şemaları ve Anahtarları

`unity/data/com.canonical.Unity.gschema.xml`, `unity-shared/UnitySettings.cpp` ve `plugins/unityshell/unityshell.xml.in` üzerinden çıkarılan tam anahtar listesi:

1. **`com.canonical.Unity` (`/com/canonical/unity/`):**
   * `form-factor` (`Automatic=0, Desktop=1, Netbook=2, TV=3`), `desktop-type` (`Ubuntu=0`), `lowgfx` (`false`)
   * `minimize-count` (`0`), `minimize-fast-duration` (`300 ms`), `minimize-slow-duration` (`800 ms`), `minimize-speed-threshold` (`100`)
   * `integrated-menus` (`false` - LIM vs Top Panel), `always-show-menus` (`false`), `show-menus-now-delay` (`180 ms`, `0..5000`)
   * `double-click-activate` (`true`), `whitelist-repeated-keys` (`XF86Audio*`, `XF86MonBrightness*`, `XF86KbdBrightness*`)
2. **`com.canonical.Unity.Launcher` (`/com/canonical/unity/launcher/`):**
   * `favorites` (varsayılan sabitlenmiş uygulamalar + `unity://running-apps`, `unity://expo-icon`, `unity://devices`), `launcher-position` (`Left=0`, `Bottom=1`)
3. **`com.canonical.Unity.Interface` (`/com/canonical/unity/interface/`) & `.Dash` & `.Gestures` & `.Decorations`:**
   * `text-scale-factor` (`1.0`, `0.5..3.0`), `cursor-scale-factor` (`1.0`), `dash/scopes`, `gestures/launcher-drag` (`true`), `gestures/dash-tap` (`true`), `gestures/windows-drag-pinch` (`true`), `decorations/grab-wait` (`175 ms`)
4. **`org.compiz.unityshell` (Compiz XML -> Yeni GSettings Şeması `org.unity7wayland.shell` + `org.compiz.unityshell` uyumluluk köprüsü):**
   * *Kısayollar:* `show_launcher` (`<Super>`), `show_hud` (`<Alt>`), `show_menu_bar` (`<Alt>`), `lock_screen` (`<Super>l`), `execute_command` (`<Alt>F2`), `show_desktop_key` (`<Control><Super>d`), `panel_first_menu` (`<Alt>F10`), `keyboard_focus` (`<Alt>F1`), `launcher_switcher_forward` (`<Super>Tab`), `launcher_switcher_prev` (`<Super><Shift>Tab`), `alt_tab_forward` (`<Alt>Tab`), `alt_tab_prev` (`<Alt><Shift>Tab`), `alt_tab_forward_all` (`<Control><Alt>Tab`), `spread_app_windows` (`<Control><Super>w`), `spread_app_windows_anywhere` (`<Control><Super><Shift>w`).
   * *Görünüm & Davranış:* `icon_size` (`48`), `launcher_opacity` (`0.6667`), `launcher_hide_mode` (`0` = Never, `1` = Autohide), `reveal_trigger` (`0` = Edge), `reveal_pressure` (`20`), `overcome_pressure` (`20`), `decay_rate` (`15`), `stop_velocity` (`65`), `edge_responsiveness` (`2.0`), `dash_tap_duration` (`250 ms`), `dash_blur_experimental` (`2` = Active Blur), `panel_opacity` (`1.0`), `panel_opacity_maximized_toggle` (`false`), `background_color` (`#00000000` -> Chameleon aktif), `automaximize_value` (`75`), `backlight_mode` (`1`), `launch_animation` (`1`), `urgent_animation` (`2` = Wiggle).

### 5.2 `unity-control-center`, `unity-settings-daemon` ve `ext-session-lock-v1` Entegrasyonu

* **Canlı Ayar Senkronizasyonu (`unity-control-center` -> Wayland Compositor):**
  * `cc-appearance-panel.c` hem `com.canonical.Unity*` hem de `org.compiz.unityshell` (`Compiz` profil yolu `/org/compiz/profiles/unity/plugins/unityshell/`) GSettings anahtarlarına yazar.
  * Wayland compositor doğrudan `GSettings` dinleyicileri (`g_signal_connect("changed", ...)`) ile hem `com.canonical.Unity*` hem de `/org/compiz/profiles/unity/plugins/unityshell/` şemasını izler. Böylece `unity-control-center` içinde Launcher ikon boyutu, otomatik gizleme, şeffaflık, duvar kâğıdı (`BGHash`) veya kısayollar değiştirildiği anda compositor sıfır gecikmeyle tepki verir.
  * `unity-settings-daemon` XRandR/XSettings eklentileri (`xrandr`, `keyboard`, `cursor`) yerine Wayland compositor `wlr_output_management_v1` ve `xkbcommon` yapılandırmasını GSettings (`org.gnome.desktop.input-sources`, `org.gnome.desktop.peripherals.*`) üzerinden doğrudan uygular; `media-keys`, `power`, `sound`, `color` daemon modülleri D-Bus üzerinden çalışmaya devam eder.
* **Kilit Ekranı (`unity/lockscreen/` & `unity-greeter` -> `ext-session-lock-v1`):**
  * Compositor **`ext-session-lock-v1`** protokolünü (`wlr_session_lock_manager_v1`) uygular.
  * `Super+L`, `indicator-session` kilitleme isteği veya `org.gnome.ScreenSaver.Lock` D-Bus çağrısı geldiğinde compositor oturumu kilitler, tüm çıktılar için `ext_session_lock_surface_v1` yüzeyi oluşturur ve `unity/lockscreen` (`LockScreenController`, `LockScreenBaseShield`, `LockScreenPanel`, `CofView`) arayüzünü PAM doğrulamasıyla bu yüzey üzerinde çalıştırır. Doğrulama başarılı olmadan hiçbir uygulama penceresi veya kısayol (`Alt+Tab`, `Super`) işlenmez.

---

## 6. Faz 3 İçin Modüler İnşa ve Doğrulama Planı (Onay Sonrası)

`TECHNICAL_SPEC.md` onaylandıktan sonra kodlama Faz 3 kapsamında şu 5 bağımsız derlenebilir ve test edilebilir modül sırasıyla inşa edilecektir:

1. **`mod-1: nux-wayland`** — X11/GLX bağımsız `NuxGraphics` (`EGL` + `GLES2` + `wl_seat`/`xkbcommon`) ve `NuxCore` animasyon/test birimi.
2. **`mod-2: compositor-core`** — `wlroots` tabanlı C++20 Wayland compositor çekirdeği (`wlr_scene`, `xdg_shell`, `layer_shell`, `ext-session-lock-v1`, Expo/Spread/Grid efektleri, `WaylandWindowManager`).
3. **`mod-3: bamf-wayland`** — `zwlr_foreign_toplevel_manager_v1` + `.desktop` eşleştirme arka ucuyla `%100` uyumlu `org.ayatana.bamf` D-Bus servisi ve birim testleri.
4. **`mod-4: unity-shell`** — `Launcher`, `Panel`, `Dash`, `HUD`, `Switcher`, `LockScreen` bileşenlerinin `nux-wayland` + `compositor-core` üzerine entegrasyonu ve birebir piksel/animasyon doğrulaması.
5. **`mod-5: settings-indicators`** — `GSettings` canlı bağlama (`org.compiz.unityshell` + `com.canonical.Unity*`), `AppMenu.Registrar` Wayland köprüsü ve `unity-panel-service-wayland` (`indicator-*` + SNI) doğrulaması.
