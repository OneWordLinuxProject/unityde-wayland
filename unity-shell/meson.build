project('unity-shell', 'cpp',
  version: '0.1.0',
  default_options: [
    'cpp_std=c++20',
    'warning_level=2'
  ]
)

cairo_dep      = dependency('cairo')
pangocairo_dep = dependency('pangocairo')
pixbuf_dep     = dependency('gdk-pixbuf-2.0')
gio_dep        = dependency('gio-2.0')
gio_unix_dep   = dependency('gio-unix-2.0')
xkbcommon_dep  = dependency('xkbcommon')
wlroots_dep    = dependency('wlroots-0.20')
wayland_srv    = dependency('wayland-server')
egl_dep        = dependency('egl')
glesv2_dep     = dependency('glesv2')
pixman_dep     = dependency('pixman-1')
libinput_dep   = dependency('libinput')

cc = meson.get_compiler('cpp')
pam_dep = cc.find_library('pam')

nux_lib = cc.find_library('nux-wayland', dirs: ['/home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/nux-wayland/build'])
core_lib = cc.find_library('unity_compositor_core', dirs: ['/home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/compositor-core/build'])
settings_lib = cc.find_library('unity_settings_indicators', dirs: ['/home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/settings-indicators/build'])

inc = include_directories(
  'include',
  '../compositor-core/include',
  '../settings-indicators/include',
  '../nux-wayland/include'
)

shell_sources = [
  'src/CairoSurfaceBuffer.cpp',
  'src/BGHash.cpp',
  'src/BamfClient.cpp',
  'src/LauncherView.cpp',
  'src/PanelView.cpp',
  'src/DashView.cpp',
  'src/HudView.cpp',
  'src/SwitcherView.cpp',
  'src/LockScreenView.cpp',
  'src/WindowDecorator.cpp',
  'src/DesktopMenuView.cpp',
  'src/RunCommandView.cpp',
  'src/UnityShellController.cpp',
]

assets_dir = meson.current_source_dir() / 'assets'
settings_bin_path = meson.current_source_dir() / '../settings-indicators/build/unity-wayland-settings'
settings_desktop_path = meson.current_source_dir() / '../settings-indicators/data/unity-wayland-settings.desktop'
add_project_arguments(
  '-DUNITY_SHELL_ASSETS_DIR="' + assets_dir + '"',
  '-DUNITY_WAYLAND_SETTINGS_BIN="' + settings_bin_path + '"',
  '-DUNITY_WAYLAND_SETTINGS_DESKTOP="' + settings_desktop_path + '"',
  language: 'cpp'
)

shell_lib = static_library('unity_shell',
  shell_sources,
  include_directories: inc,
  dependencies: [cairo_dep, pangocairo_dep, pixbuf_dep, gio_dep, gio_unix_dep, xkbcommon_dep, pam_dep]
)

test_exe = executable('test_shell_unit',
  'tests/test_shell_unit.cpp',
  include_directories: inc,
  link_with: [shell_lib],
  dependencies: [
    core_lib, settings_lib, nux_lib,
    cairo_dep, pangocairo_dep, pixbuf_dep, gio_dep, gio_unix_dep, xkbcommon_dep, pam_dep,
    wlroots_dep, wayland_srv, egl_dep, glesv2_dep, pixman_dep,
    libinput_dep
  ]
)

test('shell-unit', test_exe)
