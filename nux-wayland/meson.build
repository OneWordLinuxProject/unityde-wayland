project('nux-wayland', 'cpp', 'c',
  version: '0.1.0',
  default_options: ['cpp_std=c++20', 'warning_level=2']
)

wayland_client = dependency('wayland-client')
wayland_egl    = dependency('wayland-egl')
wayland_protos = dependency('wayland-protocols')
egl_dep        = dependency('egl')
glesv2_dep     = dependency('glesv2')
xkbcommon_dep  = dependency('xkbcommon')

wl_scanner = find_program('wayland-scanner')
wl_proto_dir = wayland_protos.get_variable(pkgconfig: 'pkgdatadir')
xdg_shell_xml = wl_proto_dir / 'stable/xdg-shell/xdg-shell.xml'

xdg_shell_h = custom_target('xdg-shell-client-header',
  input: xdg_shell_xml,
  output: 'xdg-shell-client-protocol.h',
  command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@']
)

xdg_shell_c = custom_target('xdg-shell-protocol-code',
  input: xdg_shell_xml,
  output: 'xdg-shell-protocol.c',
  command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@']
)

nux_wayland_lib = static_library('nux-wayland',
  [
    'src/EasingCurve.cpp',
    'src/Animation.cpp',
    'src/GLShaderProgram.cpp',
    'src/GLFramebufferObject.cpp',
    'src/GraphicsEngine.cpp',
    'src/GraphicsDisplayWayland.cpp',
    xdg_shell_h,
    xdg_shell_c,
  ],
  include_directories: include_directories('include'),
  dependencies: [wayland_client, wayland_egl, egl_dep, glesv2_dep, xkbcommon_dep],
)

nux_wayland_dep = declare_dependency(
  link_with: nux_wayland_lib,
  include_directories: include_directories('include'),
  dependencies: [wayland_client, wayland_egl, egl_dep, glesv2_dep, xkbcommon_dep],
)

unit_exe = executable('test_easing_unit', 'tests/test_easing_unit.cpp', dependencies: nux_wayland_dep)
test('easing-unit', unit_exe)

executable('nux-wayland-test', 'tests/nux_wayland_test.cpp', dependencies: nux_wayland_dep)
