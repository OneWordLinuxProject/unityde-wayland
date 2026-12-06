#pragma once

#include <cstdint>
#include <gio/gio.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "nux/Signal.h"
#include "unity/WaylandWindowManager.h"

namespace unity
{
namespace shell
{

struct LauncherEntryState
{
  std::string app_uri;
  std::string sender_name;
  double progress = 0.0;
  bool progress_visible = false;
  std::int64_t count = 0;
  bool count_visible = false;
  bool urgent = false;
};

struct BamfAppInfo
{
  std::string bamf_path;
  std::string desktop_file;
  std::string name;
  std::string icon;
  std::vector<std::uint32_t> xids;
  bool running = false;
  bool active = false;
  bool favorite = false;

  double progress = 0.0;
  bool progress_visible = false;
  std::int64_t count = 0;
  bool count_visible = false;
  bool urgent = false;
};

// Connects to org.ayatana.bamf (bamf-wayland) and merges with WaylandWindowManager
class BamfClient
{
public:
  explicit BamfClient(WaylandWindowManager& wm);
  ~BamfClient();

  void Start();
  void Stop();
  void Refresh();

  void SetFavorites(std::vector<std::string> const& favorites);
  std::vector<std::string> const& Favorites() const { return favorites_; }
  bool IsFavorite(std::string const& desktop_file) const;
  void PinFavorite(std::string const& desktop_file);
  void UnpinFavorite(std::string const& desktop_file);
  void ApplyLauncherEntryUpdate(std::string const& app_uri,
                                double progress, bool progress_visible,
                                std::int64_t count, bool count_visible,
                                bool urgent,
                                std::string const& sender_name = "");
  std::vector<BamfAppInfo> GetLauncherApps() const;
  BamfAppInfo const* GetActiveApp() const;
  bool IsDbusConnected() const { return matcher_proxy_ != nullptr; }

  nux::Signal<> changed;
  nux::Signal<std::vector<std::string> const&> favorites_changed;

private:
  struct AsyncRefreshContext;
  static void FinishAsyncCall(AsyncRefreshContext* ac);
  void LoadDesktopInfoFallback(BamfAppInfo& app) const;
  std::vector<BamfAppInfo> BuildMergedApps(std::vector<BamfAppInfo> const& running_apps,
                                           std::string const& active_path) const;
  void StartAsyncRefresh();

  WaylandWindowManager& wm_;
  GDBusConnection* bus_ = nullptr;
  GDBusProxy* matcher_proxy_ = nullptr;
  gulong signal_id_ = 0;
  gulong owner_sig_id_ = 0;
  guint launcher_entry_sub_id_ = 0;
  guint dbus_owner_sub_id_ = 0;
  GCancellable* cancellable_ = nullptr;
  std::shared_ptr<bool> alive_;

  std::vector<std::string> favorites_;
  std::vector<BamfAppInfo> apps_;
  std::vector<BamfAppInfo> last_bamf_apps_;
  std::string active_app_path_;
  std::unordered_map<std::string, LauncherEntryState> launcher_entries_;
};

} // namespace shell
} // namespace unity
