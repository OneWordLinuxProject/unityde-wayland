#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <gio/gio.h>

namespace bamf
{

struct TrackedToplevel
{
  std::uint32_t xid = 0; // Synthetic stable uint32_t window ID
  std::uint32_t compositor_id = 0;
  std::int32_t pid = 0;
  std::int32_t monitor = 0;
  std::string app_id;
  std::string title;
  bool activated = false;
  bool maximized = false;
  bool minimized = false;
  bool fullscreen = false;
  bool done = false;
};

class WaylandToplevelTracker
{
public:
  using WindowCb = std::function<void(TrackedToplevel const&)>;
  using XidCb = std::function<void(std::uint32_t)>;
  using StackingCb = std::function<void()>;

  WaylandToplevelTracker();
  ~WaylandToplevelTracker();

  bool Start(GMainContext* ctx = nullptr);
  void Stop();

  TrackedToplevel const* FindByXid(std::uint32_t xid) const;
  std::vector<std::uint32_t> GetStackingOrder() const;
  std::uint32_t ActiveXid() const { return active_xid_; }

  WindowCb on_window_opened;
  WindowCb on_window_updated;
  XidCb on_window_closed;
  XidCb on_active_changed;
  StackingCb on_stacking_changed;

  // Internal Wayland listener entrypoints
  struct HandleEntry;
  void HandleRegistryGlobal(void* reg, std::uint32_t name, char const* iface, std::uint32_t version);
  void HandleNewToplevel(void* ft_handle);
  void HandleToplevelDone(HandleEntry* entry);
  void HandleToplevelClosed(HandleEntry* entry);

private:
  void ConnectCompositorStateDBus();
  void RefreshCompositorMetadata();
  void PumpWayland();

  struct Impl;
  std::unique_ptr<Impl> impl_;
  std::uint32_t next_xid_ = 1;
  std::uint32_t active_xid_ = 0;
};

} // namespace bamf
