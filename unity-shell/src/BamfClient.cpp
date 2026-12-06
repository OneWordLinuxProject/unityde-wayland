#include "unity/shell/BamfClient.h"
#include "unity/settings/I18n.h"

#include <algorithm>
#include <filesystem>
#include <gio/gdesktopappinfo.h>
#include <iostream>
#include <unordered_set>

namespace fs = std::filesystem;

namespace unity
{
namespace shell
{

struct BamfClient::AsyncRefreshContext
{
  BamfClient* self = nullptr;
  std::shared_ptr<bool> alive;
  GDBusConnection* bus = nullptr;
  std::string active_app_path;
  std::vector<BamfAppInfo> fetched_apps;
  std::size_t pending_calls = 0;
  std::unordered_map<std::string, bool> seen_desktops;
};

void BamfClient::FinishAsyncCall(AsyncRefreshContext* ac)
{
  if (--ac->pending_calls > 0)
    return;
  if (*ac->alive)
  {
    for (auto& a : ac->fetched_apps)
      ac->self->LoadDesktopInfoFallback(a);
    ac->self->last_bamf_apps_ = ac->fetched_apps;
    ac->self->apps_ = ac->self->BuildMergedApps(ac->self->last_bamf_apps_, ac->active_app_path);
    ac->self->active_app_path_ = ac->active_app_path;
    ac->self->changed.emit();
  }
  g_object_unref(ac->bus);
  delete ac;
}

BamfClient::BamfClient(WaylandWindowManager& wm)
  : wm_(wm)
{
  // Default Unity Launcher favorites from com.canonical.Unity.gschema.xml
  favorites_ = {
    "/usr/share/applications/org.gnome.Nautilus.desktop",
    "/usr/share/applications/firefox.desktop",
    "/usr/share/applications/libreoffice-writer.desktop",
    "/usr/share/applications/org.gnome.Software.desktop",
#ifdef UNITY_WAYLAND_SETTINGS_DESKTOP
    UNITY_WAYLAND_SETTINGS_DESKTOP,
#else
    "/usr/share/applications/unity-control-center.desktop",
#endif
  };
}

BamfClient::~BamfClient()
{
  Stop();
}

void BamfClient::Start()
{
  Stop();
  alive_ = std::make_shared<bool>(true);
  cancellable_ = g_cancellable_new();

  GError* err = nullptr;
  bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
  if (!bus_)
  {
    if (err) g_error_free(err);
    Refresh();
    return;
  }

  matcher_proxy_ = g_dbus_proxy_new_sync(
    bus_,
    static_cast<GDBusProxyFlags>(
      G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START | G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES),
    nullptr,
    "org.ayatana.bamf",
    "/org/ayatana/bamf/matcher",
    "org.ayatana.bamf.matcher",
    nullptr,
    &err);

  // Subscribe to com.canonical.Unity.LauncherEntry.Update signals globally on session D-Bus
  launcher_entry_sub_id_ = g_dbus_connection_signal_subscribe(
    bus_, nullptr, "com.canonical.Unity.LauncherEntry", "Update",
    nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
    +[](GDBusConnection*, gchar const* sender, gchar const*, gchar const*,
        gchar const*, GVariant* params, gpointer ud) {
      auto* self = static_cast<BamfClient*>(ud);
      if (!params || !g_variant_is_of_type(params, G_VARIANT_TYPE("(sa{sv})")))
        return;
      gchar const* app_uri = nullptr;
      GVariantIter* iter = nullptr;
      g_variant_get(params, "(&sa{sv})", &app_uri, &iter);
      std::string uri_str = app_uri ? app_uri : "";
      std::string norm_key = uri_str;
      if (norm_key.rfind("application://", 0) == 0)
        norm_key = norm_key.substr(14);
      norm_key = fs::path(norm_key).filename().string();
      for (char& c : norm_key)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

      double prog = 0.0;
      bool prog_vis = false;
      std::int64_t cnt = 0;
      bool cnt_vis = false;
      bool urg = false;
      if (auto it = self->launcher_entries_.find(norm_key); it != self->launcher_entries_.end())
      {
        prog = it->second.progress;
        prog_vis = it->second.progress_visible;
        cnt = it->second.count;
        cnt_vis = it->second.count_visible;
        urg = it->second.urgent;
      }
      gchar const* key = nullptr;
      GVariant* val = nullptr;
      while (g_variant_iter_loop(iter, "{&sv}", &key, &val))
      {
        if (!key || !val) continue;
        if (g_strcmp0(key, "progress") == 0 && g_variant_is_of_type(val, G_VARIANT_TYPE_DOUBLE))
          prog = std::clamp(g_variant_get_double(val), 0.0, 1.0);
        else if (g_strcmp0(key, "progress-visible") == 0 && g_variant_is_of_type(val, G_VARIANT_TYPE_BOOLEAN))
          prog_vis = (g_variant_get_boolean(val) != FALSE);
        else if (g_strcmp0(key, "count") == 0)
        {
          if (g_variant_is_of_type(val, G_VARIANT_TYPE_INT64))
            cnt = g_variant_get_int64(val);
          else if (g_variant_is_of_type(val, G_VARIANT_TYPE_INT32))
            cnt = g_variant_get_int32(val);
        }
        else if (g_strcmp0(key, "count-visible") == 0 && g_variant_is_of_type(val, G_VARIANT_TYPE_BOOLEAN))
          cnt_vis = (g_variant_get_boolean(val) != FALSE);
        else if (g_strcmp0(key, "urgent") == 0 && g_variant_is_of_type(val, G_VARIANT_TYPE_BOOLEAN))
          urg = (g_variant_get_boolean(val) != FALSE);
      }
      g_variant_iter_free(iter);
      if (!uri_str.empty())
        self->ApplyLauncherEntryUpdate(uri_str, prog, prog_vis, cnt, cnt_vis, urg, sender ? sender : "");
    },
    this, nullptr);

  dbus_owner_sub_id_ = g_dbus_connection_signal_subscribe(
    bus_, "org.freedesktop.DBus", "org.freedesktop.DBus", "NameOwnerChanged",
    "/org/freedesktop/DBus", nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
    +[](GDBusConnection*, gchar const*, gchar const*, gchar const*,
        gchar const*, GVariant* params, gpointer ud) {
      auto* self = static_cast<BamfClient*>(ud);
      gchar const* name = nullptr;
      gchar const* old_owner = nullptr;
      gchar const* new_owner = nullptr;
      g_variant_get(params, "(&s&s&s)", &name, &old_owner, &new_owner);
      if (old_owner && *old_owner && (!new_owner || !*new_owner))
      {
        bool erased = false;
        for (auto it = self->launcher_entries_.begin(); it != self->launcher_entries_.end();)
        {
          if (it->second.sender_name == old_owner || it->second.sender_name == name)
          {
            it = self->launcher_entries_.erase(it);
            erased = true;
          }
          else
            ++it;
        }
        if (erased)
          self->Refresh();
      }
    },
    this, nullptr);

  if (!matcher_proxy_)
  {
    if (err) g_error_free(err);
    Refresh();
    return;
  }

  owner_sig_id_ = g_signal_connect(
    matcher_proxy_,
    "notify::g-name-owner",
    G_CALLBACK(+[](GObject*, GParamSpec*, gpointer ud) {
      static_cast<BamfClient*>(ud)->Refresh();
    }),
    this);

  signal_id_ = g_signal_connect(
    matcher_proxy_,
    "g-signal",
    G_CALLBACK(+[](GDBusProxy*, gchar*, gchar* sig_name, GVariant*, gpointer ud) {
      auto* self = static_cast<BamfClient*>(ud);
      if (g_strcmp0(sig_name, "ViewOpened") == 0 ||
          g_strcmp0(sig_name, "ViewClosed") == 0 ||
          g_strcmp0(sig_name, "ActiveApplicationChanged") == 0 ||
          g_strcmp0(sig_name, "ActiveWindowChanged") == 0 ||
          g_strcmp0(sig_name, "RunningApplicationsChanged") == 0)
      {
        self->Refresh();
      }
    }),
    this);

  Refresh();
}

void BamfClient::Stop()
{
  if (alive_)
  {
    *alive_ = false;
    alive_.reset();
  }
  if (cancellable_)
  {
    g_cancellable_cancel(cancellable_);
    g_object_unref(cancellable_);
    cancellable_ = nullptr;
  }
  if (bus_)
  {
    if (launcher_entry_sub_id_)
    {
      g_dbus_connection_signal_unsubscribe(bus_, launcher_entry_sub_id_);
      launcher_entry_sub_id_ = 0;
    }
    if (dbus_owner_sub_id_)
    {
      g_dbus_connection_signal_unsubscribe(bus_, dbus_owner_sub_id_);
      dbus_owner_sub_id_ = 0;
    }
  }
  if (matcher_proxy_)
  {
    if (signal_id_)
    {
      g_signal_handler_disconnect(matcher_proxy_, signal_id_);
      signal_id_ = 0;
    }
    if (owner_sig_id_)
    {
      g_signal_handler_disconnect(matcher_proxy_, owner_sig_id_);
      owner_sig_id_ = 0;
    }
    g_object_unref(matcher_proxy_);
    matcher_proxy_ = nullptr;
  }
  if (bus_)
  {
    g_object_unref(bus_);
    bus_ = nullptr;
  }
}

namespace
{

std::string ToLowerAscii(std::string s)
{
  for (char& c : s)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string DesktopBasenameLower(std::string const& p)
{
  if (p.empty())
    return "";
  return ToLowerAscii(fs::path(p).filename().string());
}

std::string CanonicalAppToken(std::string const& s)
{
  std::string low = ToLowerAscii(s);
  if (low == "soffice" || low == "soffice.bin" || low == "libreoffice" || low == "libreoffice-startcenter")
    return "libreoffice-startcenter";
  if (low == "org.gnome.nautilus" || low == "nautilus")
    return "org.gnome.nautilus";
  if (low == "unity-wayland-settings" || low == "unity-control-center" ||
      low == "gnome-control-center" || low == "org.unity7wayland.settings" ||
      low == "org.gnome.settings")
    return "unity-wayland-settings";
  return low;
}

bool MatchWindowToDesktop(std::string const& desktop_file,
                          std::string const& app_id,
                          std::string const& title,
                          std::string const& bamf_df)
{
  if (!bamf_df.empty() && !desktop_file.empty())
  {
    std::string b1 = CanonicalAppToken(fs::path(desktop_file).stem().string());
    std::string b2 = CanonicalAppToken(fs::path(bamf_df).stem().string());
    if (!b1.empty() && b1 == b2)
      return true;
  }

  std::string aid_low = ToLowerAscii(app_id);
  std::string aid_tok = CanonicalAppToken(app_id);
  std::string df_stem = CanonicalAppToken(fs::path(desktop_file).stem().string());

  if (!aid_tok.empty() && !df_stem.empty())
  {
    if (aid_tok == df_stem)
      return true;
    // Match "libreoffice-writer" against libreoffice-writer.desktop or soffice against startcenter/writer
    if (aid_low == "soffice" && df_stem.rfind("libreoffice-", 0) == 0 &&
        ToLowerAscii(title).find("calc") == std::string::npos &&
        ToLowerAscii(title).find("impress") == std::string::npos &&
        ToLowerAscii(title).find("draw") == std::string::npos &&
        df_stem == "libreoffice-writer")
      return true;
    if (aid_low.find(df_stem) != std::string::npos || df_stem.find(aid_low) != std::string::npos)
      return true;
  }

  if (!desktop_file.empty() && !aid_low.empty())
  {
    GKeyFile* kf = g_key_file_new();
    bool matched = false;
    if (g_key_file_load_from_file(kf, desktop_file.c_str(), G_KEY_FILE_NONE, nullptr))
    {
      if (gchar* wm_cls = g_key_file_get_string(kf, "Desktop Entry", "StartupWMClass", nullptr))
      {
        if (CanonicalAppToken(wm_cls) == aid_tok || ToLowerAscii(wm_cls) == aid_low)
          matched = true;
        g_free(wm_cls);
      }
      if (!matched)
      {
        if (gchar* ex = g_key_file_get_string(kf, "Desktop Entry", "Exec", nullptr))
        {
          std::string ex_str = ToLowerAscii(ex);
          std::size_t sp = ex_str.find(' ');
          std::string bin = fs::path(sp == std::string::npos ? ex_str : ex_str.substr(0, sp)).filename().string();
          if (!bin.empty() && (CanonicalAppToken(bin) == aid_tok || aid_low == bin))
            matched = true;
          g_free(ex);
        }
      }
    }
    g_key_file_free(kf);
    if (matched)
      return true;
  }

  return false;
}

bool IsSystemSettingsKey(std::string const& low)
{
  return low == "unity-wayland-settings.desktop" ||
         low == "unity-control-center.desktop" ||
         low == "gnome-control-center.desktop" ||
         low == "org.gnome.settings.desktop" ||
         low == "unity-wayland-settings" ||
         low == "unity-control-center" ||
         low == "gnome-control-center" ||
         low == "org.unity7wayland.settings" ||
         low == "org.gnome.settings";
}

std::string CanonicalDesktopKey(std::string const& p)
{
  std::string base = DesktopBasenameLower(p);
  if (IsSystemSettingsKey(base))
    return "unity-wayland-settings.desktop";
  return base;
}

bool SameDesktopApp(std::string const& a, std::string const& b)
{
  if (a.empty() || b.empty())
    return false;
  if (a == b)
    return true;
  return CanonicalDesktopKey(a) == CanonicalDesktopKey(b);
}

std::string NormalizeAppUriKey(std::string const& uri_or_path)
{
  std::string s = uri_or_path;
  constexpr char const kPrefix[] = "application://";
  if (s.rfind(kPrefix, 0) == 0)
    s = s.substr(sizeof(kPrefix) - 1);
  return CanonicalDesktopKey(s);
}

} // namespace

void BamfClient::SetFavorites(std::vector<std::string> const& favorites)
{
  favorites_ = favorites;
  Refresh();
}

bool BamfClient::IsFavorite(std::string const& desktop_file) const
{
  for (auto const& fav : favorites_)
  {
    if (SameDesktopApp(fav, desktop_file))
      return true;
  }
  return false;
}

void BamfClient::PinFavorite(std::string const& desktop_file)
{
  if (desktop_file.empty() || IsFavorite(desktop_file))
    return;
  favorites_.push_back(desktop_file);
  favorites_changed.emit(favorites_);
  Refresh();
}

void BamfClient::UnpinFavorite(std::string const& desktop_file)
{
  if (desktop_file.empty())
    return;
  auto it = std::remove_if(favorites_.begin(), favorites_.end(), [&](std::string const& f) {
    return SameDesktopApp(f, desktop_file);
  });
  if (it != favorites_.end())
  {
    favorites_.erase(it, favorites_.end());
    favorites_changed.emit(favorites_);
    Refresh();
  }
}

void BamfClient::ApplyLauncherEntryUpdate(std::string const& app_uri,
                                          double progress, bool progress_visible,
                                          std::int64_t count, bool count_visible,
                                          bool urgent,
                                          std::string const& sender_name)
{
  std::string norm = NormalizeAppUriKey(app_uri);
  if (norm.empty())
    return;
  LauncherEntryState& st = launcher_entries_[norm];
  st.app_uri = app_uri;
  if (!sender_name.empty())
    st.sender_name = sender_name;
  st.progress = std::clamp(progress, 0.0, 1.0);
  st.progress_visible = progress_visible;
  st.count = count;
  st.count_visible = count_visible;
  st.urgent = urgent;

  for (auto& a : apps_)
  {
    if (NormalizeAppUriKey(a.desktop_file) == norm)
    {
      a.progress = st.progress;
      a.progress_visible = st.progress_visible;
      a.count = st.count;
      a.count_visible = st.count_visible;
      a.urgent = st.urgent;
    }
  }
  changed.emit();
}

void BamfClient::LoadDesktopInfoFallback(BamfAppInfo& app) const
{
  if (IsSystemSettingsKey(DesktopBasenameLower(app.desktop_file)) ||
      IsSystemSettingsKey(DesktopBasenameLower(app.icon)) ||
      IsSystemSettingsKey(DesktopBasenameLower(app.name)))
  {
    app.name = i18n::Tr("System Settings");
    app.icon = "preferences-system";
    return;
  }

  if (app.desktop_file.empty())
    return;

  GKeyFile* kf = g_key_file_new();
  if (g_key_file_load_from_file(kf, app.desktop_file.c_str(), G_KEY_FILE_NONE, nullptr))
  {
    if (app.name.empty())
    {
      gchar* loc_name = g_key_file_get_locale_string(
        kf, "Desktop Entry", "Name", i18n::IsTurkish() ? "tr" : nullptr, nullptr);
      if (loc_name && *loc_name)
        app.name = loc_name;
      g_free(loc_name);
    }
    if (app.icon.empty())
    {
      gchar* ic = g_key_file_get_string(kf, "Desktop Entry", "Icon", nullptr);
      if (ic && *ic)
        app.icon = ic;
      g_free(ic);
    }
  }
  g_key_file_free(kf);

  GDesktopAppInfo* dai = g_desktop_app_info_new_from_filename(app.desktop_file.c_str());
  if (!dai)
    return;

  if (app.name.empty())
  {
    if (char const* n = g_app_info_get_display_name(G_APP_INFO(dai)))
      app.name = n;
  }
  if (app.icon.empty())
  {
    if (GIcon* ic = g_app_info_get_icon(G_APP_INFO(dai)))
    {
      gchar* s = g_icon_to_string(ic);
      if (s)
      {
        app.icon = s;
        g_free(s);
      }
    }
  }
  g_object_unref(dai);
}

std::vector<BamfAppInfo> BamfClient::BuildMergedApps(std::vector<BamfAppInfo> const& running_apps,
                                                     std::string const& active_path) const
{
  struct LiveWmWin
  {
    Window wid = 0;
    std::string app_id;
    std::string title;
    std::string bamf_desktop;
    std::string bamf_path;
    bool active = false;
    bool consumed = false;
  };

  std::vector<LiveWmWin> live_wins;
  Window active_w = wm_.GetActiveWindow();
  for (Window id : wm_.GetWindowsInStackingOrder())
  {
    if (!wm_.IsWindowMapped(id))
      continue;
    LiveWmWin lw;
    lw.wid = id;
    lw.app_id = wm_.GetWindowAppId(id);
    lw.title = wm_.GetWindowName(id);
    lw.active = (id == active_w);

    // Enrich with resolved .desktop hint from bamfdaemon-wayland if it matches
    for (auto const& ra : running_apps)
    {
      bool exact_id = (std::find(ra.xids.begin(), ra.xids.end(), static_cast<std::uint32_t>(id)) != ra.xids.end());
      if (exact_id ||
          (!ra.desktop_file.empty() && MatchWindowToDesktop(ra.desktop_file, lw.app_id, lw.title, "")))
      {
        lw.bamf_desktop = ra.desktop_file;
        lw.bamf_path = ra.bamf_path;
        if (!active_path.empty() && ra.bamf_path == active_path && active_w == 0)
          lw.active = true;
        break;
      }
    }
    live_wins.push_back(std::move(lw));
  }

  std::vector<BamfAppInfo> out;

  // 1) Fixed slots for all pinned favorites first (never reorder on launch!)
  for (auto const& fav : favorites_)
  {
    std::error_code ec;
    if (!fs::exists(fav, ec))
      continue;

    bool dup_fav = false;
    for (auto const& existing : out)
    {
      if (SameDesktopApp(existing.desktop_file, fav))
      {
        dup_fav = true;
        break;
      }
    }
    if (dup_fav)
      continue;

    BamfAppInfo slot;
    slot.desktop_file = fav;
    slot.favorite = true;
    LoadDesktopInfoFallback(slot);

    bool const is_settings_slot = IsSystemSettingsKey(DesktopBasenameLower(fav));

    for (auto& lw : live_wins)
    {
      if (lw.consumed)
        continue;
      bool match = MatchWindowToDesktop(fav, lw.app_id, lw.title, lw.bamf_desktop);
      if (!match && is_settings_slot &&
          (IsSystemSettingsKey(DesktopBasenameLower(lw.app_id)) ||
           lw.title == "System Settings" || lw.title == "Sistem Ayarları"))
      {
        match = true;
      }
      if (match)
      {
        lw.consumed = true;
        slot.running = true;
        slot.active = slot.active || lw.active;
        if (slot.bamf_path.empty())
          slot.bamf_path = lw.bamf_path.empty() ? ("/local/window/" + std::to_string(lw.wid)) : lw.bamf_path;
        std::uint32_t uid = static_cast<std::uint32_t>(lw.wid);
        if (std::find(slot.xids.begin(), slot.xids.end(), uid) == slot.xids.end())
          slot.xids.push_back(uid);
      }
    }
    out.push_back(std::move(slot));
  }

  // 2) Non-favorite running apps grouped by canonical desktop/app_id follow below pinned favorites.
  // Sort by stable window creation ID (wid ascending) so focusing/raising a window
  // never shuffles icon positions in the Dock.
  std::stable_sort(live_wins.begin(), live_wins.end(),
                   [](LiveWmWin const& a, LiveWmWin const& b) { return a.wid < b.wid; });
  for (auto& lw : live_wins)
  {
    if (lw.consumed)
      continue;
    lw.consumed = true;

    std::string group_key = !lw.bamf_desktop.empty()
      ? CanonicalDesktopKey(lw.bamf_desktop)
      : (!lw.app_id.empty() ? CanonicalAppToken(lw.app_id) : ("wid:" + std::to_string(lw.wid)));

    bool merged = false;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
      if (out[i].favorite)
        continue;
      std::string ek = !out[i].desktop_file.empty()
        ? CanonicalDesktopKey(out[i].desktop_file)
        : CanonicalAppToken(out[i].name);
      if (!group_key.empty() && ek == group_key)
      {
        out[i].running = true;
        out[i].active = out[i].active || lw.active;
        std::uint32_t uid = static_cast<std::uint32_t>(lw.wid);
        if (std::find(out[i].xids.begin(), out[i].xids.end(), uid) == out[i].xids.end())
          out[i].xids.push_back(uid);
        merged = true;
        break;
      }
    }
    if (merged)
      continue;

    BamfAppInfo extra;
    extra.favorite = false;
    extra.running = true;
    extra.active = lw.active;
    extra.desktop_file = lw.bamf_desktop;
    extra.bamf_path = lw.bamf_path.empty() ? ("/local/window/" + std::to_string(lw.wid)) : lw.bamf_path;
    if (IsSystemSettingsKey(DesktopBasenameLower(lw.app_id)))
    {
#ifdef UNITY_WAYLAND_SETTINGS_DESKTOP
      extra.desktop_file = UNITY_WAYLAND_SETTINGS_DESKTOP;
#else
      extra.desktop_file = "/usr/share/applications/unity-wayland-settings.desktop";
#endif
      extra.name = i18n::Tr("System Settings");
      extra.icon = "preferences-system";
    }
    else
    {
      LoadDesktopInfoFallback(extra);
      if (extra.name.empty())
        extra.name = !lw.app_id.empty() ? lw.app_id : (!lw.title.empty() ? lw.title : i18n::Tr("Application"));
      if (extra.icon.empty())
        extra.icon = !lw.app_id.empty() ? lw.app_id : "application-x-executable";
    }
    extra.xids.push_back(static_cast<std::uint32_t>(lw.wid));
    out.push_back(std::move(extra));
  }

  for (auto& item : out)
  {
    std::string norm = NormalizeAppUriKey(item.desktop_file);
    if (norm.empty())
      continue;
    if (auto it = launcher_entries_.find(norm); it != launcher_entries_.end())
    {
      item.progress = it->second.progress;
      item.progress_visible = it->second.progress_visible;
      item.count = it->second.count;
      item.count_visible = it->second.count_visible;
      item.urgent = it->second.urgent;
    }
  }
  return out;
}

void BamfClient::StartAsyncRefresh()
{
  if (!matcher_proxy_ || !bus_ || !alive_ || !cancellable_)
    return;

  auto* ctx = new AsyncRefreshContext();
  ctx->self = this;
  ctx->alive = alive_;
  ctx->bus = static_cast<GDBusConnection*>(g_object_ref(bus_));

  g_dbus_proxy_call(
    matcher_proxy_, "ActiveApplication", nullptr,
    G_DBUS_CALL_FLAGS_NO_AUTO_START, 200, cancellable_,
    +[](GObject* src, GAsyncResult* res, gpointer ud) {
      auto* c = static_cast<AsyncRefreshContext*>(ud);
      GError* err = nullptr;
      if (GVariant* v = g_dbus_proxy_call_finish(G_DBUS_PROXY(src), res, &err))
      {
        gchar const* p = nullptr;
        g_variant_get(v, "(&s)", &p);
        if (p) c->active_app_path = p;
        g_variant_unref(v);
      }
      else if (err)
      {
        g_error_free(err);
      }

      if (!*c->alive || !c->self->matcher_proxy_)
      {
        g_object_unref(c->bus);
        delete c;
        return;
      }

      g_dbus_proxy_call(
        c->self->matcher_proxy_, "RunningApplications", nullptr,
        G_DBUS_CALL_FLAGS_NO_AUTO_START, 200, c->self->cancellable_,
        +[](GObject* rsrc, GAsyncResult* rres, gpointer rud) {
          auto* c2 = static_cast<AsyncRefreshContext*>(rud);
          GError* rerr = nullptr;
          GVariant* rv = g_dbus_proxy_call_finish(G_DBUS_PROXY(rsrc), rres, &rerr);
          if (!rv)
          {
            if (rerr) g_error_free(rerr);
            g_object_unref(c2->bus);
            delete c2;
            return;
          }

          GVariantIter* it = nullptr;
          g_variant_get(rv, "(as)", &it);
          gchar const* app_path = nullptr;
          std::vector<std::string> paths;
          while (g_variant_iter_loop(it, "&s", &app_path))
            paths.emplace_back(app_path);
          g_variant_iter_free(it);
          g_variant_unref(rv);

          if (!*c2->alive || paths.empty())
          {
            if (*c2->alive)
            {
              c2->self->last_bamf_apps_ = c2->fetched_apps;
              c2->self->apps_ = c2->self->BuildMergedApps(c2->self->last_bamf_apps_, c2->active_app_path);
              c2->self->active_app_path_ = c2->active_app_path;
              c2->self->changed.emit();
            }
            g_object_unref(c2->bus);
            delete c2;
            return;
          }

          c2->fetched_apps.resize(paths.size());
          c2->pending_calls = paths.size() * 2;

          struct PerAppReq { AsyncRefreshContext* ctx; std::size_t idx; };

          for (std::size_t idx = 0; idx < paths.size(); ++idx)
          {
            auto& info = c2->fetched_apps[idx];
            info.bamf_path = paths[idx];
            info.running = true;
            info.active = (paths[idx] == c2->active_app_path);

            g_dbus_connection_call(
              c2->bus, "org.ayatana.bamf", paths[idx].c_str(), "org.ayatana.bamf.application",
              "DesktopFile", nullptr, G_VARIANT_TYPE("(s)"),
              G_DBUS_CALL_FLAGS_NO_AUTO_START, 150, c2->self->cancellable_,
              +[](GObject* conn, GAsyncResult* ares, gpointer aud) {
                auto* req = static_cast<PerAppReq*>(aud);
                AsyncRefreshContext* ac = req->ctx;
                std::size_t i = req->idx;
                delete req;

                GError* aerr = nullptr;
                if (GVariant* av = g_dbus_connection_call_finish(G_DBUS_CONNECTION(conn), ares, &aerr))
                {
                  gchar const* df = nullptr;
                  g_variant_get(av, "(&s)", &df);
                  if (df && *ac->alive) ac->fetched_apps[i].desktop_file = df;
                  g_variant_unref(av);
                }
                else if (aerr) g_error_free(aerr);

                BamfClient::FinishAsyncCall(ac);
              },
              new PerAppReq{c2, idx});

            g_dbus_connection_call(
              c2->bus, "org.ayatana.bamf", paths[idx].c_str(), "org.ayatana.bamf.application",
              "Xids", nullptr, G_VARIANT_TYPE("(au)"),
              G_DBUS_CALL_FLAGS_NO_AUTO_START, 150, c2->self->cancellable_,
              +[](GObject* conn, GAsyncResult* xres, gpointer xud) {
                auto* req = static_cast<PerAppReq*>(xud);
                AsyncRefreshContext* ac = req->ctx;
                std::size_t i = req->idx;
                delete req;

                GError* xerr = nullptr;
                if (GVariant* xv = g_dbus_connection_call_finish(G_DBUS_CONNECTION(conn), xres, &xerr))
                {
                  GVariantIter* xit = nullptr;
                  g_variant_get(xv, "(au)", &xit);
                  guint32 xid = 0;
                  while (g_variant_iter_loop(xit, "u", &xid))
                  {
                    if (*ac->alive)
                      ac->fetched_apps[i].xids.push_back(xid);
                  }
                  g_variant_iter_free(xit);
                  g_variant_unref(xv);
                }
                else if (xerr) g_error_free(xerr);

                BamfClient::FinishAsyncCall(ac);
              },
              new PerAppReq{c2, idx});
          }
        },
        c);
    },
    ctx);
}

void BamfClient::Refresh()
{
  apps_ = BuildMergedApps(last_bamf_apps_, active_app_path_);
  changed.emit();

  gchar* owner = matcher_proxy_ ? g_dbus_proxy_get_name_owner(matcher_proxy_) : nullptr;
  bool has_owner = (owner != nullptr);
  g_free(owner);
  if (has_owner)
    StartAsyncRefresh();
}

std::vector<BamfAppInfo> BamfClient::GetLauncherApps() const
{
  return apps_;
}

BamfAppInfo const* BamfClient::GetActiveApp() const
{
  for (auto const& a : apps_)
  {
    if (a.active)
      return &a;
  }
  return nullptr;
}

} // namespace shell
} // namespace unity
