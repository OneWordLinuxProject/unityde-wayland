project('bamf-wayland', 'c', 'cpp',
  version: '0.5.3',
  default_options: ['c_std=c11', 'cpp_std=c++20', 'warning_level=2']
)

glib_dep     = dependency('glib-2.0')
gio_dep      = dependency('gio-2.0')
gio_unix_dep = dependency('gio-unix-2.0')
gtop_dep     = dependency('libgtop-2.0')
wl_cli_dep   = dependency('wayland-client')

wl_scanner    = find_program('wayland-scanner')
gdbus_codegen = find_program('gdbus-codegen')

# Generate original BAMF D-Bus skeletons & proxies via gdbus-codegen
bamf_dbus_gen = custom_target('bamf-gdbus-generated',
  input: 'data/org.ayatana.bamf.xml',
  output: ['bamf-gdbus-generated.h', 'bamf-gdbus-generated.c'],
  command: [
    gdbus_codegen,
    '--interface-prefix', 'org.ayatana.bamf',
    '--c-namespace', 'BamfDBus',
    '--output-directory', '@OUTDIR@',
    '--generate-c-code', 'bamf-gdbus-generated',
    '@INPUT@',
  ]
)

bamf_view_gen = custom_target('bamf-gdbus-view-generated',
  input: 'data/org.ayatana.bamf.view.xml',
  output: ['bamf-gdbus-view-generated.h', 'bamf-gdbus-view-generated.c'],
  command: [
    gdbus_codegen,
    '--interface-prefix', 'org.ayatana.bamf',
    '--c-namespace', 'BamfDBusItem',
    '--output-directory', '@OUTDIR@',
    '--generate-c-code', 'bamf-gdbus-view-generated',
    '@INPUT@',
  ]
)

# Generate wlr-foreign-toplevel client protocol
ft_xml = 'protocols/wlr-foreign-toplevel-management-unstable-v1.xml'
ft_h = custom_target('ft-client-header',
  input: ft_xml,
  output: 'wlr-foreign-toplevel-management-unstable-v1-client-protocol.h',
  command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@']
)
ft_c = custom_target('ft-client-code',
  input: ft_xml,
  output: 'wlr-foreign-toplevel-management-unstable-v1-protocol.c',
  command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@']
)

# Generate xdg-shell client protocol for test client
xdg_xml = '/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml'
xdg_h = custom_target('xdg-client-header',
  input: xdg_xml,
  output: 'xdg-shell-client-protocol.h',
  command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@']
)
xdg_c = custom_target('xdg-client-code',
  input: xdg_xml,
  output: 'xdg-shell-protocol.c',
  command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@']
)

bamf_lib = static_library('bamf_wayland_lib',
  [
    'src/bamf_desktop_matcher.cpp',
    'src/bamf_wayland_tracker.cpp',
    'src/bamf_dbus_daemon.cpp',
    bamf_dbus_gen,
    bamf_view_gen,
    ft_h, ft_c,
  ],
  include_directories: include_directories('include'),
  dependencies: [glib_dep, gio_dep, gio_unix_dep, gtop_dep, wl_cli_dep],
)

executable('bamfdaemon-wayland',
  ['src/main.cpp'],
  include_directories: include_directories('include'),
  link_with: [bamf_lib],
  dependencies: [glib_dep, gio_dep, gio_unix_dep, gtop_dep, wl_cli_dep],
)

unit_exe = executable('test_matcher_unit',
  ['tests/test_matcher_unit.cpp'],
  include_directories: include_directories('include'),
  link_with: [bamf_lib],
  dependencies: [glib_dep, gio_dep, gio_unix_dep, gtop_dep, wl_cli_dep],
)
test('bamf-matcher-unit', unit_exe)

executable('test_bamf_integration',
  ['tests/test_bamf_integration.cpp', xdg_h, xdg_c, bamf_dbus_gen, bamf_view_gen],
  include_directories: include_directories('include'),
  dependencies: [glib_dep, gio_dep, wl_cli_dep],
)
