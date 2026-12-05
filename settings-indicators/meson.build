project('unity-settings-indicators', 'c', 'cpp',
  version: '0.1.0',
  default_options: [
    'c_std=c11',
    'cpp_std=c++20',
    'warning_level=2'
  ]
)

gio_dep      = dependency('gio-2.0')
gio_unix_dep = dependency('gio-unix-2.0')
dbusmenu_dep = dependency('dbusmenu-glib-0.4')
wl_cli_dep   = dependency('wayland-client')
gtk3_dep     = dependency('gtk+-3.0')
pixbuf_dep   = dependency('gdk-pixbuf-2.0')
wl_scanner   = find_program('wayland-scanner')

xdg_xml = '/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml'
xdg_h = custom_target('mod5-xdg-client-header',
  input: xdg_xml, output: 'xdg-shell-client-protocol.h',
  command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
xdg_c = custom_target('mod5-xdg-client-code',
  input: xdg_xml, output: 'xdg-shell-protocol.c',
  command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

cc = meson.get_compiler('cpp')
nux_lib = cc.find_library('nux-wayland',
  dirs: ['/home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/nux-wayland/build'])

schema_dir = meson.current_source_dir() / 'schemas'
settings_bin_path = meson.current_build_dir() / 'unity-wayland-settings'
locale_out_dir = meson.current_build_dir() / 'locale'
settings_desktop_path = meson.current_source_dir() / 'data' / 'unity-wayland-settings.desktop'
add_project_arguments(
  '-DUNITY_GSETTINGS_SCHEMA_DIR="' + schema_dir + '"',
  '-DUNITY_WAYLAND_SETTINGS_BIN="' + settings_bin_path + '"',
  '-DUNITY_COMPILE_LOCALE_DIR="' + locale_out_dir + '"',
  '-DUNITY_WAYLAND_SETTINGS_DESKTOP="' + settings_desktop_path + '"',
  language: 'cpp'
)

# Compile GSettings schemas as part of build
glib_compile_schemas = find_program('glib-compile-schemas')
compiled_schemas = custom_target('compile-unity-gschemas',
  input: ['schemas/com.canonical.Unity.gschema.xml', 'schemas/org.compiz.unityshell.gschema.xml'],
  output: 'gschemas.stamp',
  command: [glib_compile_schemas, '--strict', schema_dir],
  build_by_default: true
)

# Compile GNU Gettext Turkish catalog (.po -> locale/tr/LC_MESSAGES/unity7-wayland.mo)
msgfmt_prog = find_program('msgfmt')
compiled_mo = custom_target('compile-unity-tr-mo',
  input: 'po/tr.po',
  output: 'unity7-wayland-tr.mo.stamp',
  command: [
    'sh', '-c',
    'mkdir -p "' + locale_out_dir + '/tr/LC_MESSAGES" && "$1" -o "' + locale_out_dir + '/tr/LC_MESSAGES/unity7-wayland.mo" "$2" && touch "$3"',
    'sh', msgfmt_prog, '@INPUT@', '@OUTPUT@'
  ],
  build_by_default: true
)

inc = include_directories('include', '../nux-wayland/include')

settings_lib = static_library('unity_settings_indicators',
  [
    'src/I18n.cpp',
    'src/GSettingsSync.cpp',
    'src/AppMenuRegistrar.cpp',
    'src/SystemIndicators.cpp',
  ],
  include_directories: inc,
  dependencies: [gio_dep, gio_unix_dep, nux_lib]
)

panel_service_exe = executable('unity-panel-service-wayland',
  ['src/panel_service_main.cpp'],
  include_directories: inc,
  link_with: [settings_lib],
  dependencies: [gio_dep, gio_unix_dep, nux_lib]
)

settings_app_exe = executable('unity-wayland-settings',
  ['src/unity_settings_main.cpp', 'src/I18n.cpp'],
  include_directories: inc,
  dependencies: [gtk3_dep, pixbuf_dep, gio_dep, gio_unix_dep]
)

unit_exe = executable('test_settings_unit',
  ['tests/test_settings_unit.cpp'],
  include_directories: inc,
  link_with: [settings_lib],
  dependencies: [gio_dep, gio_unix_dep, dbusmenu_dep, nux_lib]
)
test('settings-unit', unit_exe)

mod5_int_exe = executable('test_mod5_integration',
  ['tests/test_mod5_integration.cpp', xdg_h, xdg_c],
  include_directories: inc,
  dependencies: [gio_dep, gio_unix_dep, dbusmenu_dep, wl_cli_dep]
)
