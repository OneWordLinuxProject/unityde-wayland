#include "bamf_wayland_tracker.h"
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <poll.h>
#include <unistd.h>
#include <wayland-client.h>

namespace bamf
{

struct WaylandToplevelTracker::HandleEntry
{
  WaylandToplevelTracker* owner = nullptr;
  zwlr_foreign_toplevel_handle_v1* wl_handle = nullptr;
  TrackedToplevel info;
  bool opened_emitted = false;
  bool prev_activated = false;
};

struct WaylandSource
{
  GSource base;
  GPollFD pfd;
  wl_display* display;
  WaylandToplevelTracker* tracker;
  bool reading;
};

struct WaylandToplevelTracker::Impl
{
  wl_display* display = nullptr;
  wl_registry* registry = nullptr;
  zwlr_foreign_toplevel_manager_v1* ft_mgr = nullptr;
  GSource* wl_source = nullptr;

  GDBusProxy* compositor_proxy = nullptr;
  gulong signal_sub_id = 0;

  std::vector<std::unique_ptr<HandleEntry>> entries;
  std::vector<std::uint32_t> stacking_order;
};

namespace
{

gboolean WlSourcePrepare(GSource* src, gint* timeout)
{
  auto* ws = reinterpret_cast<WaylandSource*>(src);
  *timeout = -1;
  while (wl_display_prepare_read(ws->display) != 0)
    wl_display_dispatch_pending(ws->display);
  ws->reading = true;
  wl_display_flush(ws->display);
  return FALSE;
}

gboolean WlSourceCheck(GSource* src)
{
  auto* ws = reinterpret_cast<WaylandSource*>(src);
  if (ws->reading)
  {
    if (ws->pfd.revents & G_IO_IN)
    {
      wl_display_read_events(ws->display);
      ws->reading = false;
      return TRUE;
    }
    wl_display_cancel_read(ws->display);
    ws->reading = false;
  }
  return (ws->pfd.revents & G_IO_IN) != 0;
}

gboolean WlSourceDispatch(GSource* src, GSourceFunc, gpointer)
{
  auto* ws = reinterpret_cast<WaylandSource*>(src);
  wl_display_dispatch_pending(ws->display);
  return TRUE;
}

void WlSourceFinalize(GSource* src)
{
  auto* ws = reinterpret_cast<WaylandSource*>(src);
  if (ws->reading)
  {
    wl_display_cancel_read(ws->display);
    ws->reading = false;
  }
}

GSourceFuncs kWlSourceFuncs = {
  .prepare = WlSourcePrepare,
  .check = WlSourceCheck,
  .dispatch = WlSourceDispatch,
  .finalize = WlSourceFinalize,
  .closure_callback = nullptr,
  .closure_marshal = nullptr,
};

void FtTitle(void* data, zwlr_foreign_toplevel_handle_v1*, char const* title)
{
  static_cast<WaylandToplevelTracker::HandleEntry*>(data)->info.title = title ? title : "";
}

void FtAppId(void* data, zwlr_foreign_toplevel_handle_v1*, char const* app_id)
{
  static_cast<WaylandToplevelTracker::HandleEntry*>(data)->info.app_id = app_id ? app_id : "";
}

void FtOutputEnter(void*, zwlr_foreign_toplevel_handle_v1*, wl_output*) {}
void FtOutputLeave(void*, zwlr_foreign_toplevel_handle_v1*, wl_output*) {}

void FtState(void* data, zwlr_foreign_toplevel_handle_v1*, wl_array* state)
{
  auto* entry = static_cast<WaylandToplevelTracker::HandleEntry*>(data);
  entry->info.activated = false;
  entry->info.maximized = false;
  entry->info.minimized = false;
  entry->info.fullscreen = false;

  auto const* vals = static_cast<std::uint32_t const*>(state->data);
  std::size_t n = state->size / sizeof(std::uint32_t);
  for (std::size_t i = 0; i < n; ++i)
  {
    switch (vals[i])
    {
      case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MAXIMIZED:  entry->info.maximized = true; break;
      case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED:  entry->info.minimized = true; break;
      case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED:  entry->info.activated = true; break;
      case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_FULLSCREEN: entry->info.fullscreen = true; break;
      default: break;
    }
  }
}

void FtDone(void* data, zwlr_foreign_toplevel_handle_v1*)
{
  auto* entry = static_cast<WaylandToplevelTracker::HandleEntry*>(data);
  entry->owner->HandleToplevelDone(entry);
}

void FtClosed(void* data, zwlr_foreign_toplevel_handle_v1*)
{
  auto* entry = static_cast<WaylandToplevelTracker::HandleEntry*>(data);
  entry->owner->HandleToplevelClosed(entry);
}

void FtParent(void*, zwlr_foreign_toplevel_handle_v1*, zwlr_foreign_toplevel_handle_v1*) {}

constexpr zwlr_foreign_toplevel_handle_v1_listener kFtHandleListener = {
  .title = FtTitle,
  .app_id = FtAppId,
  .output_enter = FtOutputEnter,
  .output_leave = FtOutputLeave,
  .state = FtState,
  .done = FtDone,
  .closed = FtClosed,
  .parent = FtParent,
};

void FtMgrToplevel(void* data, zwlr_foreign_toplevel_manager_v1*, zwlr_foreign_toplevel_handle_v1* handle)
{
  static_cast<WaylandToplevelTracker*>(data)->HandleNewToplevel(handle);
}

void FtMgrFinished(void*, zwlr_foreign_toplevel_manager_v1*) {}

constexpr zwlr_foreign_toplevel_manager_v1_listener kFtMgrListener = {
  .toplevel = FtMgrToplevel,
  .finished = FtMgrFinished,
};

void RegGlobal(void* data, wl_registry* reg, uint32_t name, char const* iface, uint32_t version)
{
  static_cast<WaylandToplevelTracker*>(data)->HandleRegistryGlobal(reg, name, iface, version);
}

void RegRemove(void*, wl_registry*, uint32_t) {}

constexpr wl_registry_listener kRegListener = {
  .global = RegGlobal,
  .global_remove = RegRemove,
};

} // namespace

WaylandToplevelTracker::WaylandToplevelTracker() = default;

WaylandToplevelTracker::~WaylandToplevelTracker()
{
  Stop();
}

bool WaylandToplevelTracker::Start(GMainContext* ctx)
{
  // Retry briefly so bamfdaemon-wayland handles compositor startup races cleanly (up to 4s)
  for (int attempt = 0; attempt < 40; ++attempt)
  {
    Stop();
    impl_ = std::make_unique<Impl>();

    impl_->display = wl_display_connect(nullptr);
    if (impl_->display)
    {
      impl_->registry = wl_display_get_registry(impl_->display);
      wl_registry_add_listener(impl_->registry, &kRegListener, this);
      wl_display_roundtrip(impl_->display);

      if (impl_->ft_mgr)
        break;
    }

    Stop();
    if (attempt < 39)
      usleep(100000);
  }

  if (!impl_ || !impl_->display)
  {
    std::cerr << "[FAIL] WaylandToplevelTracker: wl_display_connect failed after retries\n";
    return false;
  }

  if (!impl_->ft_mgr)
  {
    std::cerr << "[FAIL] WaylandToplevelTracker: compositor lacks zwlr_foreign_toplevel_manager_v1\n";
    Stop();
    return false;
  }

  ConnectCompositorStateDBus();

  // Dispatch any initial toplevels already open
  wl_display_roundtrip(impl_->display);

  auto* ws = reinterpret_cast<WaylandSource*>(g_source_new(&kWlSourceFuncs, sizeof(WaylandSource)));
  ws->display = impl_->display;
  ws->tracker = this;
  ws->reading = false;
  ws->pfd.fd = wl_display_get_fd(impl_->display);
  ws->pfd.events = G_IO_IN | G_IO_ERR | G_IO_HUP;
  ws->pfd.revents = 0;
  g_source_add_poll(&ws->base, &ws->pfd);
  g_source_attach(&ws->base, ctx);
  impl_->wl_source = &ws->base;

  return true;
}

void WaylandToplevelTracker::Stop()
{
  if (!impl_)
    return;

  if (impl_->wl_source)
  {
    g_source_destroy(impl_->wl_source);
    g_source_unref(impl_->wl_source);
    impl_->wl_source = nullptr;
  }
  if (impl_->compositor_proxy)
  {
    if (impl_->signal_sub_id)
      g_signal_handler_disconnect(impl_->compositor_proxy, impl_->signal_sub_id);
    g_object_unref(impl_->compositor_proxy);
    impl_->compositor_proxy = nullptr;
  }

  for (auto& e : impl_->entries)
  {
    if (e->wl_handle)
      zwlr_foreign_toplevel_handle_v1_destroy(e->wl_handle);
  }
  impl_->entries.clear();

  if (impl_->ft_mgr)
    zwlr_foreign_toplevel_manager_v1_destroy(impl_->ft_mgr);
  if (impl_->registry)
    wl_registry_destroy(impl_->registry);
  if (impl_->display)
    wl_display_disconnect(impl_->display);

  impl_.reset();
}

void WaylandToplevelTracker::ConnectCompositorStateDBus()
{
  GError* err = nullptr;
  impl_->compositor_proxy = g_dbus_proxy_new_for_bus_sync(
    G_BUS_TYPE_SESSION,
    G_DBUS_PROXY_FLAGS_NONE,
    nullptr,
    "org.unity7wayland.CompositorState",
    "/org/unity7wayland/CompositorState",
    "org.unity7wayland.CompositorState",
    nullptr,
    &err);

  if (!impl_->compositor_proxy)
  {
    if (err)
    {
      std::cerr << "[WARN] CompositorState proxy unavailable: " << err->message << "\n";
      g_error_free(err);
    }
    return;
  }

  impl_->signal_sub_id = g_signal_connect(
    impl_->compositor_proxy,
    "g-signal",
    G_CALLBACK(+[](GDBusProxy*, gchar*, gchar* sig_name, GVariant*, gpointer ud) {
      auto* self = static_cast<WaylandToplevelTracker*>(ud);
      if (g_strcmp0(sig_name, "StackingOrderChanged") == 0 ||
          g_strcmp0(sig_name, "WindowMetadataChanged") == 0)
      {
        self->RefreshCompositorMetadata();
        if (g_strcmp0(sig_name, "StackingOrderChanged") == 0 && self->on_stacking_changed)
          self->on_stacking_changed();
      }
    }),
    this);

  RefreshCompositorMetadata();
}

void WaylandToplevelTracker::RefreshCompositorMetadata()
{
  if (!impl_ || !impl_->compositor_proxy)
    return;

  GError* err = nullptr;
  GVariant* res = g_dbus_proxy_call_sync(
    impl_->compositor_proxy,
    "GetToplevels",
    nullptr,
    G_DBUS_CALL_FLAGS_NONE,
    300,
    nullptr,
    &err);

  if (!res)
  {
    if (err) g_error_free(err);
    return;
  }

  GVariantIter* iter = nullptr;
  g_variant_get(res, "(a(utssbbbi))", &iter);

  struct CompWin { std::uint32_t cid; std::string app_id; std::string title; std::int32_t pid; };
  std::vector<CompWin> list;

  guint32 cid = 0;
  guint64 bid = 0;
  gchar const* app_id = nullptr;
  gchar const* title = nullptr;
  gboolean act = FALSE, max = FALSE, min = FALSE;
  gint32 pid = 0;

  while (g_variant_iter_loop(iter, "(utssbbbi)", &cid, &bid, &app_id, &title, &act, &max, &min, &pid))
  {
    list.push_back({cid, app_id ? app_id : "", title ? title : "", pid});
  }
  g_variant_iter_free(iter);
  g_variant_unref(res);

  // Match Wayland handles to compositor metadata & rebuild stacking order
  std::vector<std::uint32_t> new_stack;
  for (auto const& cw : list)
  {
    HandleEntry* best = nullptr;
    for (auto& e : impl_->entries)
    {
      if (e->info.compositor_id == cw.cid)
      {
        best = e.get();
        break;
      }
    }
    if (!best)
    {
      for (auto& e : impl_->entries)
      {
        if (e->info.compositor_id == 0 &&
            e->info.app_id == cw.app_id &&
            (e->info.title == cw.title || cw.title.empty()))
        {
          best = e.get();
          break;
        }
      }
    }
    if (best)
    {
      best->info.compositor_id = cw.cid;
      best->info.pid = cw.pid;
      new_stack.push_back(best->info.xid);
    }
  }

  if (!new_stack.empty())
    impl_->stacking_order = std::move(new_stack);
}

void WaylandToplevelTracker::HandleRegistryGlobal(void* reg, std::uint32_t name,
                                                  char const* iface, std::uint32_t version)
{
  if (std::strcmp(iface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0)
  {
    impl_->ft_mgr = static_cast<zwlr_foreign_toplevel_manager_v1*>(
      wl_registry_bind(static_cast<wl_registry*>(reg), name,
                       &zwlr_foreign_toplevel_manager_v1_interface,
                       std::min(version, 3u)));
    zwlr_foreign_toplevel_manager_v1_add_listener(impl_->ft_mgr, &kFtMgrListener, this);
  }
}

void WaylandToplevelTracker::HandleNewToplevel(void* ft_handle)
{
  auto entry = std::make_unique<HandleEntry>();
  entry->owner = this;
  entry->wl_handle = static_cast<zwlr_foreign_toplevel_handle_v1*>(ft_handle);
  entry->info.xid = next_xid_++;

  auto* raw = entry.get();
  impl_->entries.push_back(std::move(entry));
  zwlr_foreign_toplevel_handle_v1_add_listener(raw->wl_handle, &kFtHandleListener, raw);
}

void WaylandToplevelTracker::HandleToplevelDone(HandleEntry* entry)
{
  entry->info.done = true;
  RefreshCompositorMetadata();

  if (!entry->opened_emitted)
  {
    entry->opened_emitted = true;
    if (std::find(impl_->stacking_order.begin(), impl_->stacking_order.end(), entry->info.xid) ==
        impl_->stacking_order.end())
    {
      impl_->stacking_order.push_back(entry->info.xid);
    }
    if (on_window_opened)
      on_window_opened(entry->info);
  }
  else
  {
    if (on_window_updated)
      on_window_updated(entry->info);
  }

  if (entry->info.activated && active_xid_ != entry->info.xid)
  {
    active_xid_ = entry->info.xid;
    if (on_active_changed)
      on_active_changed(active_xid_);
  }
  else if (!entry->info.activated && entry->prev_activated && active_xid_ == entry->info.xid)
  {
    active_xid_ = 0;
    for (auto const& e : impl_->entries)
    {
      if (e->info.activated)
      {
        active_xid_ = e->info.xid;
        break;
      }
    }
    if (on_active_changed)
      on_active_changed(active_xid_);
  }
  entry->prev_activated = entry->info.activated;
}

void WaylandToplevelTracker::HandleToplevelClosed(HandleEntry* entry)
{
  std::uint32_t xid = entry->info.xid;
  bool was_active = (active_xid_ == xid);

  impl_->stacking_order.erase(
    std::remove(impl_->stacking_order.begin(), impl_->stacking_order.end(), xid),
    impl_->stacking_order.end());

  if (entry->wl_handle)
  {
    zwlr_foreign_toplevel_handle_v1_destroy(entry->wl_handle);
    entry->wl_handle = nullptr;
  }

  impl_->entries.erase(
    std::remove_if(impl_->entries.begin(), impl_->entries.end(),
                   [entry](auto const& ptr) { return ptr.get() == entry; }),
    impl_->entries.end());

  if (on_window_closed)
    on_window_closed(xid);

  if (was_active)
  {
    active_xid_ = 0;
    if (on_active_changed)
      on_active_changed(0);
  }
}

TrackedToplevel const* WaylandToplevelTracker::FindByXid(std::uint32_t xid) const
{
  if (!impl_)
    return nullptr;
  for (auto const& e : impl_->entries)
  {
    if (e->info.xid == xid)
      return &e->info;
  }
  return nullptr;
}

std::vector<std::uint32_t> WaylandToplevelTracker::GetStackingOrder() const
{
  if (!impl_)
    return {};
  return impl_->stacking_order;
}

} // namespace bamf
