#pragma once

#include <cstdint>
#include <gio/gio.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "bamf_desktop_matcher.h"
#include "bamf_wayland_tracker.h"

namespace bamf
{

class BamfDbusDaemon
{
public:
  BamfDbusDaemon(DesktopMatcher& matcher, WaylandToplevelTracker& tracker);
  ~BamfDbusDaemon();

  bool Start(GMainLoop* loop, bool test_mode = false);
  void Stop();

  // Exposed for unit testing / direct queries
  std::string PathForApplication(std::string const& desktop_file) const;
  std::vector<std::uint32_t> XidsForApplication(std::string const& desktop_file) const;
  std::string ApplicationForXid(std::uint32_t xid) const;
  std::vector<std::string> RunningApplications() const;
  std::vector<std::string> RunningApplicationsDesktopFiles() const;
  std::vector<std::string> WindowPaths() const;
  std::vector<std::string> ApplicationPaths() const;
  std::string ActiveWindowPath() const;
  std::string ActiveApplicationPath() const;
  std::vector<std::string> WindowStackForMonitor(std::int32_t monitor_id) const;
  void RegisterFavorites(std::vector<std::string> const& favorites);
  void InsertDesktopFile(std::string const& path);
  void RegisterApplicationForPid(std::string const& desktop_file, std::int32_t pid);

private:
  struct AppRecord;
  struct WindowRecord;

  void OnWindowOpened(TrackedToplevel const& tl);
  void OnWindowUpdated(TrackedToplevel const& tl);
  void OnWindowClosed(std::uint32_t xid);
  void OnActiveChanged(std::uint32_t xid);
  void OnStackingChanged();

  AppRecord* EnsureAppForDesktop(std::string const& desktop_file,
                                 std::string const& fallback_name,
                                 std::string const& fallback_icon);
  void ExportAppObject(AppRecord* app);
  void ExportWindowObject(WindowRecord* win);
  void UnexportAppObject(AppRecord* app);
  void UnexportWindowObject(WindowRecord* win);
  void RefreshAppActiveStates();

  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace bamf
