# Faz 3 — Modül 2 (`compositor-core`) Doğrulama ve Test Raporu

## 1. Sistem `wlroots 0.20` Başlık Doğrulaması ve Köprü Tasarımı

* `/usr/include/wlroots-0.20/wlr/` (`wlroots 0.20.2`) başlıkları doğrudan incelendi:
  * `<wlr/render/color.h>` ve `<wlr/types/wlr_scene.h>` C99 `[static N]` dizi sözdizimini, `<wlr/types/wlr_layer_shell_v1.h>` ise C++ anahtar sözcüğü olan `namespace` alan adını kullandığı için tüm `wlroots` çağrıları temiz bir **C11 köprüsü** ([wlr_bridge.c](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/wlr_bridge.c) + [wlr_bridge.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/wlr_bridge.h)) içine izole edildi.
  * `wlr-layer-shell-unstable-v1.xml` ve `wlr-foreign-toplevel-management-unstable-v1.xml` protokolleri [protocols/](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/protocols/) altına alındı ve `wayland-scanner` ile Meson üzerinden otomatik üretildi.
  * `wlr_xdg_shell_create(display, 6)` ve `wl_resource_get_version(...) >= 5` koruması ile `wlr_xdg_toplevel_set_wm_capabilities` assertion güvenliği sağlandı.
  * Modül 1'deki [GraphicsDisplayWayland.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/nux-wayland/src/GraphicsDisplayWayland.cpp) içindeki `CreateFromCompositorContext` surfaceless `eglMakeCurrent` ile wlroots 0.20 GLES2/EGL bağlamını paylaşacak şekilde doğrulandı.

## 2. İnşa Edilen Modül 2 (`compositor-core`) Bileşenleri

* **C11 wlroots-0.20 Köprüsü & Protokoller:** [wlr_bridge.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/wlr_bridge.h), [wlr_bridge.c](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/wlr_bridge.c)
  * 6 sıralı sahne grafiği katmanı (`UW_LAYER_BACKGROUND`, `UW_LAYER_NORMAL_WINDOWS`, `UW_LAYER_FULLSCREEN`, `UW_LAYER_UNITY_SHELL`, `UW_LAYER_EXPO_SPREAD`, `UW_LAYER_LOCKSCREEN`).
  * `wlr_xdg_shell`, `wlr_layer_shell_v1`, `wlr_foreign_toplevel_manager_v1` (Modül 3 `bamf-wayland` için) ve `wlr_session_lock_manager_v1` (`ext-session-lock-v1`).
* **Pencere Yöneticisi Soyutlaması:** [WindowManager.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/WindowManager.h), [WaylandWindowManager.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/WaylandWindowManager.h), [WaylandWindowManager.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/WaylandWindowManager.cpp)
* **Grid / Kenara Yaslama:** [GridManager.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/GridManager.h), [GridManager.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/GridManager.cpp) (`Control+Alt+KP_1..9`, `Control+Super+Arrows`, `top/bottom_edge_threshold = 15`, `snapoff_threshold = 50`).
* **Expo & Spread:** [ExpoSpreadController.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/ExpoSpreadController.h), [ExpoSpreadController.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/ExpoSpreadController.cpp) (`Super+S` 300 ms 2x2 çalışma alanı ızgarası + `x_offset`, `Super+W` / `Ctrl+Super+W` `spacing = 20`, `speed = 5.0`, sahte başlık çubuğu ve kapatma ikonu `close_button_geo`).
* **EdgeBarrierController:** [EdgeBarrierController.h](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/include/unity/EdgeBarrierController.h), [EdgeBarrierController.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/EdgeBarrierController.cpp) (`reveal_pressure = 20`, `overcome_pressure = 20`, `decay_rate = 15`, `stop_velocity = 65`, `edge_passed_disabled_ms = 1000`).
* **Unity Kabuk Katmanı & Ana Giriş:** [CompositorShellOverlay.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/CompositorShellOverlay.cpp), [main.cpp](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/src/main.cpp), [meson.build](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/meson.build)

## 3. Derleme ve Test Sonuçları

1. **Meson / Ninja Derlemesi:** `ninja -C build` — **0 uyarı / 0 hata** (`unity7-compositor`, `libunity_compositor_core.a`, `test_wm_unit`, `test_nested_client`).
2. **Birim Testi (`ninja -C build test`):**
   * `1/1 unity7-compositor:wm-unit OK 0.01s` (`GridManager`, `EdgeBarrierController`, `ExpoSpreadController`).
3. **Nested Wayland Entegrasyon Testi (`WLR_BACKENDS=wayland`):**
   * `EGL vendor: Mesa Project`, `GL renderer: Mesa Intel(R) Graphics (RPL-P)`, `OpenGL ES 3.2`.
   * `[INFO] nux-wayland embedded compositor context initialized (1280x800)`
   * `[INFO] unity7-compositor listening on WAYLAND_DISPLAY=wayland-1 (outputs=1)`
   * `[PASS] Live nested Expo (300ms) entered.`
   * `[PASS] Live nested Spread (spacing=20) entered.`
   * `[PASS] Live nested Grid LEFT snap applied.`
   * `test_nested_client` (`rc=0`):
     * `[PASS] Two xdg_toplevel windows observed via zwlr_foreign_toplevel_manager_v1.`
     * `[PASS] Maximize & minimize via zwlr_foreign_toplevel_handle_v1 verified.`
     * `[PASS] ext-session-lock-v1 lock/unlock cycle verified.`
     * `NESTED CLIENT INTEGRATION TEST PASSED`
   * Compositor kapanış kodu: `exit=0`.
