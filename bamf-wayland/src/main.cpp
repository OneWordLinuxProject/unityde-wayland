#include "bamf_dbus_daemon.h"
#include "bamf_desktop_matcher.h"
#include "bamf_wayland_tracker.h"

#include <csignal>
#include <cstring>
#include <glibtop.h>
#include <iostream>

namespace
{
GMainLoop* g_loop = nullptr;

void OnSigInt(int)
{
  if (g_loop)
    g_main_loop_quit(g_loop);
}
} // namespace

int main(int argc, char** argv)
{
  bool test_mode = false;
  for (int i = 1; i < argc; ++i)
  {
    if (std::strcmp(argv[i], "--test-mode") == 0)
      test_mode = true;
  }

  glibtop_init();

  bamf::DesktopMatcher matcher;
  matcher.LoadIndexAndDirectories();

  GMainLoop* loop = g_main_loop_new(nullptr, FALSE);
  g_loop = loop;
  std::signal(SIGINT, OnSigInt);
  std::signal(SIGTERM, OnSigInt);

  bamf::WaylandToplevelTracker tracker;
  bamf::BamfDbusDaemon daemon(matcher, tracker);

  if (!daemon.Start(loop, test_mode))
  {
    std::cerr << "[FAIL] Failed to start BAMF D-Bus service\n";
    g_main_loop_unref(loop);
    glibtop_close();
    return 1;
  }

  if (!tracker.Start(nullptr))
  {
    std::cerr << "[FAIL] Failed to connect Wayland zwlr_foreign_toplevel_manager_v1\n";
    daemon.Stop();
    g_main_loop_unref(loop);
    glibtop_close();
    return 1;
  }

  std::cout << "[INFO] bamfdaemon-wayland running on session D-Bus (org.ayatana.bamf)\n";
  std::cout.flush();

  g_main_loop_run(loop);

  tracker.Stop();
  daemon.Stop();
  g_main_loop_unref(loop);
  glibtop_close();
  return 0;
}
