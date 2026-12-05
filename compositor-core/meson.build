project('unity7-compositor', 'c', 'cpp',
  version: '0.2.0',
  default_options: [
    'c_std=c11',
    'cpp_std=c++20',
    'warning_level=2'
  ]
)

wlroots_dep     = dependency('wlroots-0.20')
wayland_srv_dep = dependency('wayland-server')
wayland_cli_dep = dependency('wayland-client')
wayland_egl_dep = dependency('wayland-egl')
egl_dep         = dependency('egl')
glesv2_dep      = dependency('glesv2')
xkbcommon_dep   = dependency('xkbcommon')
pixman_dep      = dependency('pixman-1')
libinput_dep    = dependency('libinput')
gio_dep         = dependency('gio-2.0')
gio_unix_dep    = dependency('gio-unix-2.0')
cairo_dep       = dependency('cairo')
pangocairo_dep  = dependency('pangocairo')
pixbuf_dep      = dependency('gdk-pixbuf-2.0')
xcb_dep         = dependency('xcb', required: false)

wl_scanner = find_program('wayland-scanner')

# Generate server protocol headers needed by wlroots / compositor bridge
wlr_layer_shell_xml = 'protocols/wlr-layer-shell-unstable-v1.xml'
wlr_layer_shell_h = custom_target('wlr-layer-shell-server-header',
  input: wlr_layer_shell_xml,
  output: 'wlr-layer-shell-unstable-v1-protocol.h',
  command: [wl_scanner, 'server-header', '@INPUT@', '@OUTPUT@']
)

# Client headers & code for nested integration test client
xdg_shell_xml = '/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml'
xdg_shell_client_h = custom_target('xdg-shell-client-header',
  input: xdg_shell_xml,
  output: 'xdg-shell-client-protocol.h',
  command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@']
)
xdg_shell_code = custom_target('xdg-shell-code',
  input: xdg_shell_xml,
  output: 'xdg-shell-protocol.c',
  command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@']
)

ft_xml = 'protocols/wlr-foreign-toplevel-management-unstable-v1.xml'
ft_client_h = custom_target('foreign-toplevel-client-header',
  input: ft_xml,
  output: 'wlr-foreign-toplevel-management-unstable-v1-client-protocol.h',
  command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@']
)
ft_code = custom_target('foreign-toplevel-code',
  input: ft_xml,
  output: 'wlr-foreign-toplevel-management-unstable-v1-protocol.c',
  command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@']
)

lock_xml = '/usr/share/wayland-protocols/staging/ext-session-lock/ext-session-lock-v1.xml'
lock_client_h = custom_target('session-lock-client-header',
  input: lock_xml,
  output: 'ext-session-lock-v1-client-protocol.h',
  command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@']
)
lock_code = custom_target('session-lock-code',
  input: lock_xml,
  output: 'ext-session-lock-v1-protocol.c',
  command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@']
)

xdg_deco_xml = '/usr/share/wayland-protocols/unstable/xdg-decoration/xdg-decoration-unstable-v1.xml'
xdg_deco_client_h = custom_target('xdg-deco-client-header',
  input: xdg_deco_xml,
  output: 'xdg-decoration-unstable-v1-client-protocol.h',
  command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@']
)
xdg_deco_code = custom_target('xdg-deco-code',
  input: xdg_deco_xml,
  output: 'xdg-decoration-unstable-v1-protocol.c',
  command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@']
)

# Link against Module 1 (nux-wayland)
nux_inc = include_directories('../nux-wayland/include')
shell_inc = include_directories('../unity-shell/include', '../settings-indicators/include')
assets_dir = meson.current_source_dir() / '../unity-shell/assets'
add_project_arguments('-DUNITY_SHELL_ASSETS_DIR="' + assets_dir + '"', language: 'cpp')
cc = meson.get_compiler('cpp')
nux_lib = cc.find_library('nux-wayland',
  dirs: [meson.current_source_dir() / '../nux-wayland/build']
)
unity_shell_lib = cc.find_library('unity_shell',
  dirs: [meson.current_source_dir() / '../unity-shell/build']
)
settings_lib = cc.find_library('unity_settings_indicators',
  dirs: [meson.current_source_dir() / '../settings-indicators/build']
)
pam_dep = cc.find_library('pam')

core_lib = static_library('unity_compositor_core',
  [
    'src/wlr_bridge.c',
    'src/WaylandWindowManager.cpp',
    'src/GridManager.cpp',
    'src/ExpoSpreadController.cpp',
    'src/EdgeBarrierController.cpp',
    'src/CompositorShellOverlay.cpp',
    'src/CompositorStateDBus.cpp',
    wlr_layer_shell_h,
  ],
  include_directories: [include_directories('include'), nux_inc],
  dependencies: [
    wlroots_dep, wayland_srv_dep, xkbcommon_dep, pixman_dep, libinput_dep,
    wayland_cli_dep, wayland_egl_dep, egl_dep, glesv2_dep, gio_dep, xcb_dep, nux_lib,
  ],
)

compositor_exe = executable('unity7-compositor',
  ['src/main.cpp'],
  include_directories: [include_directories('include'), nux_inc, shell_inc],
  link_whole: [core_lib],
  dependencies: [
    wlroots_dep, wayland_srv_dep, xkbcommon_dep, pixman_dep, libinput_dep,
    wayland_cli_dep, wayland_egl_dep, egl_dep, glesv2_dep,
    gio_dep, gio_unix_dep, cairo_dep, pangocairo_dep, pixbuf_dep, pam_dep, xcb_dep,
    unity_shell_lib, settings_lib, nux_lib,
  ],
)

unit_exe = executable('test_wm_unit',
  ['tests/test_wm_unit.cpp'],
  include_directories: [include_directories('include'), nux_inc],
  link_with: [core_lib],
  dependencies: [
    wlroots_dep, wayland_srv_dep, xkbcommon_dep, pixman_dep, libinput_dep,
    wayland_cli_dep, wayland_egl_dep, egl_dep, glesv2_dep, gio_dep, xcb_dep, nux_lib,
  ],
)
test('wm-unit', unit_exe)

nested_client_exe = executable('test_nested_client',
  [
    'tests/test_nested_client.cpp',
    xdg_shell_client_h, xdg_shell_code,
    ft_client_h, ft_code,
    lock_client_h, lock_code,
    xdg_deco_client_h, xdg_deco_code,
  ],
  dependencies: [wayland_cli_dep],
)
