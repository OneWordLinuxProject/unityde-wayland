#include "bamf_desktop_matcher.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <glibtop.h>
#include <iostream>
#include <unistd.h>

namespace fs = std::filesystem;

int main()
{
  glibtop_init();

  // 1) Verify EXEC_BAD_PREFIXES / EXEC_BAD_SUFIXES / EXEC_GOOD_PREFIXES trimming
  assert(bamf::DesktopMatcher::TrimExec("env FOO=1 /usr/bin/python3 /opt/app/mytool.py %U") == "mytool");
  assert(bamf::DesktopMatcher::TrimExec("gksu libreoffice --writer %U") == "libreoffice");
  assert(bamf::DesktopMatcher::TrimExec("sh -c firefox.bin") == "firefox");
  assert(bamf::DesktopMatcher::IsBadClassValue("sun-awt-X11-XFramePeer"));
  assert(!bamf::DesktopMatcher::IsBadClassValue("org.gnome.Nautilus"));
  std::cout << "[PASS] bamf-matcher.c Exec trimming & CLASS_BAD_VALUES verified.\n";

  // 2) Create temporary .desktop directory and verify matching hierarchy
  fs::path tmp_dir = fs::temp_directory_path() / ("bamf-test-" + std::to_string(getpid()));
  fs::create_directories(tmp_dir);

  fs::path desktop_path = tmp_dir / "org.unity.bamftest.desktop";
  {
    std::ofstream ofs(desktop_path);
    ofs << "[Desktop Entry]\n"
        << "Type=Application\n"
        << "Name=Unity BAMF Test App\n"
        << "Icon=utilities-terminal\n"
        << "Exec=/bin/true %u\n"
        << "StartupWMClass=BamfTestClass\n";
  }

  bamf::DesktopMatcher matcher;
  matcher.LoadIndexAndDirectories({tmp_dir.string()});

  // Match by Wayland app_id
  auto const* m1 = matcher.MatchWindow("org.unity.bamftest", "Window", 0);
  assert(m1 != nullptr && m1->desktop_file == desktop_path.string());
  assert(m1->name == "Unity BAMF Test App");

  // Match by StartupWMClass
  auto const* m2 = matcher.MatchWindow("BamfTestClass", "Window", 0);
  assert(m2 != nullptr && m2->desktop_file == desktop_path.string());

  // Match by explicit PID hint
  matcher.RegisterPidHint(424242, desktop_path.string());
  auto const* m3 = matcher.MatchWindow("unknown-id", "Window", 424242);
  assert(m3 != nullptr && m3->desktop_file == desktop_path.string());

  fs::remove_all(tmp_dir);
  glibtop_close();
  std::cout << "[PASS] Desktop matching hierarchy (app_id, StartupWMClass, PID hint) verified.\n";
  std::cout << "ALL BAMF MATCHER UNIT TESTS PASSED\n";
  return 0;
}
