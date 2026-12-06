#include "unity/settings/I18n.h"

#include <gtk/gtk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>

#include <algorithm>
#include <cctype>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{

using unity::i18n::Tr;

struct SettingsApp
{
  GtkApplication* app = nullptr;
  GtkWidget* window = nullptr;
  GtkWidget* header = nullptr;
  GtkWidget* back_btn = nullptr;
  GtkWidget* search_entry = nullptr;
  GtkWidget* stack = nullptr;
  GtkWidget* appearance_nb = nullptr;

  GtkWidget* preview_da = nullptr;
  GdkPixbuf* preview_pb = nullptr;
  GtkWidget* wp_flow = nullptr;
  GtkWidget* theme_combo = nullptr;
  GtkWidget* icon_scale = nullptr;
  GtkWidget* opacity_scale = nullptr;

  GtkWidget* autohide_switch = nullptr;
  GtkWidget* sens_scale = nullptr;
  GtkWidget* workspaces_chk = nullptr;
  GtkWidget* show_desktop_chk = nullptr;
  GtkWidget* menu_top_radio = nullptr;
  GtkWidget* menu_title_radio = nullptr;
  GtkWidget* always_show_chk = nullptr;

  GSettings* gs_unity = nullptr;
  GSettings* gs_unity_iface = nullptr;
  GSettings* gs_launcher = nullptr;
  GSettings* gs_unityshell = nullptr;
  GSettings* gs_bg = nullptr;
  GSettings* gs_iface = nullptr;
  GSettings* gs_locale = nullptr;

  bool updating_ui = false;
  std::vector<std::pair<GtkWidget*, std::string>> overview_tiles;
  std::string initial_panel = "overview";
  int demo_icon_size = 0;
};

void RebuildStackPages(SettingsApp* sa, std::string const& active_page);

std::string ToLower(std::string s)
{
  for (char& c : s)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

void SpawnGccPanel(char const* panel_id)
{
  if (panel_id && *panel_id)
  {
    gchar* argv[] = {const_cast<gchar*>("env"), const_cast<gchar*>("XDG_CURRENT_DESKTOP=ubuntu:GNOME"), const_cast<gchar*>("gnome-control-center"), const_cast<gchar*>(panel_id), nullptr};
    g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
  }
  else
  {
    gchar* argv[] = {const_cast<gchar*>("env"), const_cast<gchar*>("XDG_CURRENT_DESKTOP=ubuntu:GNOME"), const_cast<gchar*>("gnome-control-center"), nullptr};
    g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
  }
}

GSettings* OpenUnitySchema(char const* schema_id, char const* path)
{
  GSettingsSchemaSource* def_src = g_settings_schema_source_get_default();
  std::vector<std::string> dirs;
  if (char const* uenv = g_getenv("UNITY_GSETTINGS_SCHEMA_DIR"); uenv && *uenv)
    dirs.emplace_back(uenv);
  if (char const* env = g_getenv("GSETTINGS_SCHEMA_DIR"); env && *env)
    dirs.emplace_back(env);
  dirs.emplace_back("/usr/local/share/unity7-wayland/schemas");
#ifdef UNITY_GSETTINGS_SCHEMA_DIR
  dirs.emplace_back(UNITY_GSETTINGS_SCHEMA_DIR);
#endif

  GSettingsSchemaSource* custom_src = nullptr;
  for (auto const& d : dirs)
  {
    std::error_code ec;
    if (!fs::exists(fs::path(d) / "gschemas.compiled", ec))
      continue;
    custom_src = g_settings_schema_source_new_from_directory(d.c_str(), def_src, FALSE, nullptr);
    if (custom_src)
      break;
  }

  GSettingsSchemaSource* use_src = custom_src ? custom_src : def_src;
  GSettings* gs = nullptr;
  if (use_src)
  {
    GSettingsSchema* schema = g_settings_schema_source_lookup(use_src, schema_id, TRUE);
    if (schema)
    {
      gs = path ? g_settings_new_full(schema, nullptr, path)
                : g_settings_new_full(schema, nullptr, nullptr);
      g_settings_schema_unref(schema);
    }
  }
  if (custom_src)
    g_settings_schema_source_unref(custom_src);
  return gs;
}

void ShowPanelPage(SettingsApp* sa, std::string const& page_name, char const* title_msgid)
{
  bool is_home = (page_name == "overview");
  gtk_widget_set_visible(sa->back_btn, !is_home);
  gtk_widget_set_visible(sa->search_entry, is_home);
  gtk_header_bar_set_title(GTK_HEADER_BAR(sa->header), Tr("System Settings"));
  gtk_header_bar_set_subtitle(GTK_HEADER_BAR(sa->header),
                              is_home ? Tr("All Settings") : Tr(title_msgid));
  gtk_stack_set_visible_child_name(GTK_STACK(sa->stack), page_name.c_str());
}

gboolean OnPreviewDraw(GtkWidget*, cairo_t* cr, gpointer ud)
{
  auto* sa = static_cast<SettingsApp*>(ud);
  int const w = 248;
  int const h = 148;

  if (sa->preview_pb)
  {
    gdk_cairo_set_source_pixbuf(cr, sa->preview_pb, 0, 0);
    cairo_paint(cr);
  }
  else
  {
    cairo_pattern_t* pat = cairo_pattern_create_radial(w * 0.65, h * 0.45, 10, w * 0.65, h * 0.45, w * 0.75);
    cairo_pattern_add_color_stop_rgb(pat, 0.0, 0.86, 0.28, 0.08);
    cairo_pattern_add_color_stop_rgb(pat, 0.55, 0.36, 0.14, 0.30);
    cairo_pattern_add_color_stop_rgb(pat, 1.0, 0.15, 0.06, 0.14);
    cairo_set_source(cr, pat);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_fill(cr);
    cairo_pattern_destroy(pat);
  }

  cairo_set_source_rgba(cr, 0.18, 0.17, 0.16, 0.92);
  cairo_rectangle(cr, 0, 0, w, 12);
  cairo_fill(cr);

  double icon_sz = sa->icon_scale ? gtk_range_get_value(GTK_RANGE(sa->icon_scale)) : 48.0;
  double opac = sa->opacity_scale ? gtk_range_get_value(GTK_RANGE(sa->opacity_scale)) : 0.6667;
  double lw = std::clamp(icon_sz * 0.48, 16.0, 34.0);
  cairo_set_source_rgba(cr, 0.16, 0.09, 0.17, opac);
  cairo_rectangle(cr, 0, 12, lw, h - 12);
  cairo_fill(cr);

  int sq = static_cast<int>(lw - 6);
  for (int i = 0; i < 4; ++i)
  {
    int sy = 16 + i * (sq + 3);
    if (sy + sq > h - 4) break;
    if (i == 0)
      cairo_set_source_rgba(cr, 0.87, 0.28, 0.08, 0.92);
    else
      cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.28);
    cairo_rectangle(cr, 3, sy, sq, sq);
    cairo_fill(cr);
  }

  cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45);
  cairo_set_line_width(cr, 1.0);
  cairo_rectangle(cr, 0.5, 0.5, w - 1.0, h - 1.0);
  cairo_stroke(cr);
  return FALSE;
}

void UpdatePreviewFromUri(SettingsApp* sa, std::string const& uri)
{
  if (sa->preview_pb)
  {
    g_object_unref(sa->preview_pb);
    sa->preview_pb = nullptr;
  }
  std::string path = uri;
  if (path.rfind("file://", 0) == 0)
  {
    gchar* unesc = g_filename_from_uri(path.c_str(), nullptr, nullptr);
    path = unesc ? unesc : uri.substr(7);
    g_free(unesc);
  }
  std::error_code ec;
  if (!path.empty() && fs::exists(path, ec))
    sa->preview_pb = gdk_pixbuf_new_from_file_at_scale(path.c_str(), 248, 148, FALSE, nullptr);
  if (sa->preview_da)
    gtk_widget_queue_draw(sa->preview_da);
}

void SetFavoritePresent(GSettings* launcher_gs, char const* special_uri, bool present)
{
  if (!launcher_gs || !special_uri) return;
  gchar** cur = g_settings_get_strv(launcher_gs, "favorites");
  std::vector<std::string> next;
  bool found = false;
  for (int i = 0; cur && cur[i]; ++i)
  {
    if (g_strcmp0(cur[i], special_uri) == 0)
    {
      found = true;
      if (present)
        next.emplace_back(cur[i]);
    }
    else
    {
      next.emplace_back(cur[i]);
    }
  }
  g_strfreev(cur);
  if (present && !found)
    next.emplace_back(special_uri);

  std::vector<gchar const*> ptrs;
  for (auto const& s : next) ptrs.push_back(s.c_str());
  ptrs.push_back(nullptr);
  g_settings_set_strv(launcher_gs, "favorites", ptrs.data());
  g_settings_sync();
}

bool HasFavorite(GSettings* launcher_gs, char const* special_uri)
{
  if (!launcher_gs || !special_uri) return false;
  gchar** cur = g_settings_get_strv(launcher_gs, "favorites");
  bool found = false;
  for (int i = 0; cur && cur[i]; ++i)
  {
    if (g_strcmp0(cur[i], special_uri) == 0)
    {
      found = true;
      break;
    }
  }
  g_strfreev(cur);
  return found;
}

std::vector<std::string> DiscoverWallpapers()
{
  std::vector<std::string> out;
  for (char const* dir : {"/usr/share/backgrounds/ubuntu-unity", "/usr/share/backgrounds"})
  {
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec))
      continue;
    for (auto const& ent : fs::directory_iterator(dir, ec))
    {
      if (!ent.is_regular_file(ec)) continue;
      std::string ext = ToLower(ent.path().extension().string());
      if (ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".webp")
      {
        out.push_back(ent.path().string());
        if (out.size() >= 12)
          return out;
      }
    }
  }
  return out;
}

GtkWidget* BuildAppearancePage(SettingsApp* sa)
{
  GtkWidget* nb = gtk_notebook_new();
  sa->appearance_nb = nb;

  // --- Tab 1: Look / Görünüm ---
  GtkWidget* look_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
  gtk_container_set_border_width(GTK_CONTAINER(look_box), 14);

  GtkWidget* left_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_widget_set_size_request(left_col, 260, -1);

  sa->preview_da = gtk_drawing_area_new();
  gtk_widget_set_size_request(sa->preview_da, 248, 148);
  g_signal_connect(sa->preview_da, "draw", G_CALLBACK(OnPreviewDraw), sa);
  gtk_box_pack_start(GTK_BOX(left_col), sa->preview_da, FALSE, FALSE, 0);

  GtkWidget* theme_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_box_pack_start(GTK_BOX(theme_row), gtk_label_new(Tr("Theme:")), FALSE, FALSE, 0);
  sa->theme_combo = gtk_combo_box_text_new();
  static char const* const kThemes[] = {"Ambiance", "Radiance", "Yaru-dark", "Yaru"};
  for (char const* t : kThemes)
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(sa->theme_combo), t, t);
  gtk_box_pack_start(GTK_BOX(theme_row), sa->theme_combo, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(left_col), theme_row, FALSE, FALSE, 0);

  GtkWidget* isz_lbl = gtk_label_new(Tr("Launcher icon size (32px - 64px):"));
  gtk_widget_set_halign(isz_lbl, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(left_col), isz_lbl, FALSE, FALSE, 0);
  sa->icon_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 32.0, 64.0, 2.0);
  gtk_scale_set_digits(GTK_SCALE(sa->icon_scale), 0);
  gtk_scale_set_value_pos(GTK_SCALE(sa->icon_scale), GTK_POS_RIGHT);
  gtk_box_pack_start(GTK_BOX(left_col), sa->icon_scale, FALSE, FALSE, 0);

  GtkWidget* op_lbl = gtk_label_new(Tr("Launcher opacity:"));
  gtk_widget_set_halign(op_lbl, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(left_col), op_lbl, FALSE, FALSE, 0);
  sa->opacity_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.20, 1.0, 0.05);
  gtk_scale_set_digits(GTK_SCALE(sa->opacity_scale), 2);
  gtk_scale_set_value_pos(GTK_SCALE(sa->opacity_scale), GTK_POS_RIGHT);
  gtk_box_pack_start(GTK_BOX(left_col), sa->opacity_scale, FALSE, FALSE, 0);

  gtk_box_pack_start(GTK_BOX(look_box), left_col, FALSE, FALSE, 0);

  // Right column: Wallpaper gallery
  GtkWidget* right_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget* wp_hdr = gtk_label_new(Tr("Desktop Wallpapers"));
  gtk_widget_set_halign(wp_hdr, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(right_col), wp_hdr, FALSE, FALSE, 0);

  GtkWidget* sc = gtk_scrolled_window_new(nullptr, nullptr);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  sa->wp_flow = gtk_flow_box_new();
  gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(sa->wp_flow), 3);
  gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(sa->wp_flow), GTK_SELECTION_SINGLE);

  for (auto const& wp : DiscoverWallpapers())
  {
    GdkPixbuf* thumb = gdk_pixbuf_new_from_file_at_scale(wp.c_str(), 108, 64, TRUE, nullptr);
    if (!thumb) continue;
    GtkWidget* img = gtk_image_new_from_pixbuf(thumb);
    g_object_unref(thumb);
    GtkWidget* tile = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_box_pack_start(GTK_BOX(tile), img, FALSE, FALSE, 0);
    g_object_set_data_full(G_OBJECT(tile), "wp-path", g_strdup(wp.c_str()), g_free);
    gtk_widget_set_tooltip_text(tile, fs::path(wp).filename().c_str());
    gtk_flow_box_insert(GTK_FLOW_BOX(sa->wp_flow), tile, -1);
  }
  gtk_container_add(GTK_CONTAINER(sc), sa->wp_flow);
  gtk_box_pack_start(GTK_BOX(right_col), sc, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(look_box), right_col, TRUE, TRUE, 0);

  gtk_notebook_append_page(GTK_NOTEBOOK(nb), look_box, gtk_label_new(Tr("Look")));

  // --- Tab 2: Behavior / Davranış ---
  GtkWidget* beh_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
  gtk_container_set_border_width(GTK_CONTAINER(beh_box), 18);

  GtkWidget* ah_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget* ah_lbl = gtk_label_new(Tr("Auto-hide the Launcher:"));
  gtk_widget_set_halign(ah_lbl, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(ah_row), ah_lbl, TRUE, TRUE, 0);
  sa->autohide_switch = gtk_switch_new();
  gtk_box_pack_end(GTK_BOX(ah_row), sa->autohide_switch, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(beh_box), ah_row, FALSE, FALSE, 0);

  GtkWidget* sens_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_box_pack_start(GTK_BOX(sens_row), gtk_label_new(Tr("Reveal sensitivity:")), FALSE, FALSE, 0);
  sa->sens_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.2, 8.0, 0.2);
  gtk_scale_set_value_pos(GTK_SCALE(sa->sens_scale), GTK_POS_RIGHT);
  gtk_box_pack_start(GTK_BOX(sens_row), sa->sens_scale, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(beh_box), sens_row, FALSE, FALSE, 0);

  sa->workspaces_chk = gtk_check_button_new_with_label(Tr("Enable workspaces"));
  gtk_box_pack_start(GTK_BOX(beh_box), sa->workspaces_chk, FALSE, FALSE, 0);

  sa->show_desktop_chk = gtk_check_button_new_with_label(Tr("Add show desktop icon to the Launcher"));
  gtk_box_pack_start(GTK_BOX(beh_box), sa->show_desktop_chk, FALSE, FALSE, 0);

  gtk_box_pack_start(GTK_BOX(beh_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 4);

  GtkWidget* mhdr = gtk_label_new(Tr("Show the menus for a window:"));
  gtk_widget_set_halign(mhdr, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(beh_box), mhdr, FALSE, FALSE, 0);

  sa->menu_top_radio = gtk_radio_button_new_with_label(nullptr, Tr("In the menu bar"));
  sa->menu_title_radio = gtk_radio_button_new_with_label_from_widget(
    GTK_RADIO_BUTTON(sa->menu_top_radio), Tr("In the window's title bar"));
  gtk_box_pack_start(GTK_BOX(beh_box), sa->menu_top_radio, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(beh_box), sa->menu_title_radio, FALSE, FALSE, 0);

  sa->always_show_chk = gtk_check_button_new_with_label(Tr("Always show menus"));
  gtk_box_pack_start(GTK_BOX(beh_box), sa->always_show_chk, FALSE, FALSE, 0);

  gtk_notebook_append_page(GTK_NOTEBOOK(nb), beh_box, gtk_label_new(Tr("Behavior")));

  // Sync initial widget state from GSettings
  sa->updating_ui = true;
  if (sa->gs_unityshell)
  {
    gtk_range_set_value(GTK_RANGE(sa->icon_scale),
                        g_settings_get_int(sa->gs_unityshell, "icon-size"));
    gtk_range_set_value(GTK_RANGE(sa->opacity_scale),
                        g_settings_get_double(sa->gs_unityshell, "launcher-opacity"));
    gtk_switch_set_active(GTK_SWITCH(sa->autohide_switch),
                          g_settings_get_int(sa->gs_unityshell, "launcher-hide-mode") != 0);
    gtk_range_set_value(GTK_RANGE(sa->sens_scale),
                        g_settings_get_double(sa->gs_unityshell, "edge-responsiveness"));
  }
  if (sa->gs_bg)
  {
    gchar* uri = g_settings_get_string(sa->gs_bg, "picture-uri");
    if (uri)
    {
      UpdatePreviewFromUri(sa, uri);
      g_free(uri);
    }
  }
  if (sa->gs_iface)
  {
    gchar* th = g_settings_get_string(sa->gs_iface, "gtk-theme");
    if (th)
    {
      gtk_combo_box_set_active_id(GTK_COMBO_BOX(sa->theme_combo), th);
      g_free(th);
    }
  }
  if (sa->gs_launcher)
  {
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sa->workspaces_chk),
                                 HasFavorite(sa->gs_launcher, "unity://expo-icon"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sa->show_desktop_chk),
                                 HasFavorite(sa->gs_launcher, "unity://desktop-icon"));
  }
  if (sa->gs_unity)
  {
    bool integ = g_settings_get_boolean(sa->gs_unity, "integrated-menus") != FALSE;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(integ ? sa->menu_title_radio : sa->menu_top_radio), TRUE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sa->always_show_chk),
                                 g_settings_get_boolean(sa->gs_unity, "always-show-menus"));
  }
  sa->updating_ui = false;

  // Connect live signals -> GSettings
  g_signal_connect(sa->icon_scale, "value-changed", G_CALLBACK(+[](GtkRange* r, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui) return;
    if (s->gs_unityshell)
    {
      g_settings_set_int(s->gs_unityshell, "icon-size", static_cast<int>(gtk_range_get_value(r)));
      g_settings_sync();
    }
    if (s->preview_da) gtk_widget_queue_draw(s->preview_da);
  }), sa);

  g_signal_connect(sa->opacity_scale, "value-changed", G_CALLBACK(+[](GtkRange* r, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui) return;
    if (s->gs_unityshell)
    {
      g_settings_set_double(s->gs_unityshell, "launcher-opacity", gtk_range_get_value(r));
      g_settings_sync();
    }
    if (s->preview_da) gtk_widget_queue_draw(s->preview_da);
  }), sa);

  g_signal_connect(sa->theme_combo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui || !s->gs_iface) return;
    if (gchar const* id = gtk_combo_box_get_active_id(cb))
    {
      g_settings_set_string(s->gs_iface, "gtk-theme", id);
      g_settings_sync();
    }
  }), sa);

  g_signal_connect(sa->wp_flow, "child-activated", G_CALLBACK(+[](GtkFlowBox*, GtkFlowBoxChild* child, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    GtkWidget* inner = gtk_bin_get_child(GTK_BIN(child));
    char const* wp = inner ? static_cast<char const*>(g_object_get_data(G_OBJECT(inner), "wp-path")) : nullptr;
    if (!wp) return;
    std::string uri = std::string("file://") + wp;
    if (s->gs_bg)
    {
      g_settings_set_string(s->gs_bg, "picture-uri", uri.c_str());
      g_settings_sync();
    }
    UpdatePreviewFromUri(s, uri);
  }), sa);

  g_signal_connect(sa->autohide_switch, "notify::active", G_CALLBACK(+[](GObject* sw, GParamSpec*, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui || !s->gs_unityshell) return;
    gboolean on = gtk_switch_get_active(GTK_SWITCH(sw));
    g_settings_set_int(s->gs_unityshell, "launcher-hide-mode", on ? 1 : 0);
    g_settings_sync();
  }), sa);

  g_signal_connect(sa->sens_scale, "value-changed", G_CALLBACK(+[](GtkRange* r, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui || !s->gs_unityshell) return;
    g_settings_set_double(s->gs_unityshell, "edge-responsiveness", gtk_range_get_value(r));
    g_settings_sync();
  }), sa);

  g_signal_connect(sa->workspaces_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui) return;
    SetFavoritePresent(s->gs_launcher, "unity://expo-icon", gtk_toggle_button_get_active(b) != FALSE);
  }), sa);

  g_signal_connect(sa->show_desktop_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui) return;
    SetFavoritePresent(s->gs_launcher, "unity://desktop-icon", gtk_toggle_button_get_active(b) != FALSE);
  }), sa);

  g_signal_connect(sa->menu_title_radio, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui || !s->gs_unity) return;
    g_settings_set_boolean(s->gs_unity, "integrated-menus", gtk_toggle_button_get_active(b));
    g_settings_sync();
  }), sa);

  g_signal_connect(sa->always_show_chk, "toggled", G_CALLBACK(+[](GtkToggleButton* b, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui || !s->gs_unity) return;
    g_settings_set_boolean(s->gs_unity, "always-show-menus", gtk_toggle_button_get_active(b));
    g_settings_sync();
  }), sa);

  return nb;
}

GtkWidget* BuildLanguagePage(SettingsApp* sa)
{
  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
  gtk_container_set_border_width(GTK_CONTAINER(box), 24);

  GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget* lbl = gtk_label_new(Tr("Desktop Interface Language:"));
  gtk_widget_set_halign(lbl, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(row), lbl, FALSE, FALSE, 0);

  GtkWidget* combo = gtk_combo_box_text_new();
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "auto", Tr("System Default (Automatic)"));
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "tr_TR.UTF-8", Tr("Turkish (Türkiye) — tr_TR.UTF-8"));
  gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "en_US.UTF-8", Tr("English (United States) — en_US.UTF-8"));

  std::string cur_lang;
  if (sa->gs_unity_iface)
  {
    GSettingsSchema* sc = nullptr;
    g_object_get(sa->gs_unity_iface, "settings-schema", &sc, nullptr);
    if (sc && g_settings_schema_has_key(sc, "ui-language"))
    {
      if (gchar* v = g_settings_get_string(sa->gs_unity_iface, "ui-language"))
      {
        cur_lang = v;
        g_free(v);
      }
    }
    if (sc) g_settings_schema_unref(sc);
  }
  if (cur_lang.rfind("tr", 0) == 0 || cur_lang.rfind("TR", 0) == 0)
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo), "tr_TR.UTF-8");
  else if (cur_lang.rfind("en", 0) == 0 || cur_lang.rfind("EN", 0) == 0 || cur_lang == "C")
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo), "en_US.UTF-8");
  else
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo), "auto");

  g_signal_connect(combo, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer ud) {
    auto* s = static_cast<SettingsApp*>(ud);
    if (s->updating_ui) return;
    gchar const* id = gtk_combo_box_get_active_id(cb);
    if (!id) return;
    std::string val = (std::strcmp(id, "auto") == 0) ? "" : id;
    if (s->gs_unity_iface)
    {
      GSettingsSchema* sc = nullptr;
      g_object_get(s->gs_unity_iface, "settings-schema", &sc, nullptr);
      if (sc && g_settings_schema_has_key(sc, "ui-language"))
      {
        g_settings_set_string(s->gs_unity_iface, "ui-language", val.c_str());
        g_settings_sync();
      }
      if (sc) g_settings_schema_unref(sc);
    }
    if (s->gs_locale && !val.empty())
    {
      GSettingsSchema* sc = nullptr;
      g_object_get(s->gs_locale, "settings-schema", &sc, nullptr);
      if (sc && g_settings_schema_has_key(sc, "region"))
      {
        g_settings_set_string(s->gs_locale, "region", val.c_str());
        g_settings_sync();
      }
      if (sc) g_settings_schema_unref(sc);
    }
    unity::i18n::SetLanguageOverride(val);
    g_idle_add(+[](gpointer p) -> gboolean {
      RebuildStackPages(static_cast<SettingsApp*>(p), "language");
      return G_SOURCE_REMOVE;
    }, s);
  }), sa);

  gtk_box_pack_start(GTK_BOX(row), combo, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);

  GtkWidget* note = gtk_label_new(
    Tr("Changes apply live across the Unity 7 Wayland Panel, Dash, HUD, Indicators, and System Settings."));
  gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);
  gtk_widget_set_halign(note, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(box), note, FALSE, FALSE, 4);

  GtkWidget* btn = gtk_button_new_with_label(Tr("Open GNOME Region & Language Settings..."));
  gtk_widget_set_halign(btn, GTK_ALIGN_START);
  g_signal_connect(btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
    SpawnGccPanel("region");
  }), nullptr);
  gtk_box_pack_start(GTK_BOX(box), btn, FALSE, FALSE, 8);

  return box;
}

GtkWidget* BuildKeyboardPage()
{
  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_container_set_border_width(GTK_CONTAINER(box), 18);

  GtkWidget* grid = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
  gtk_grid_set_column_spacing(GTK_GRID(grid), 24);

  static std::pair<char const*, char const*> const kShortcuts[] = {
    {"Super (Tap)", "Open Dash Home"},
    {"Super (Hold)", "Show Launcher & Numbered Shortcuts"},
    {"Alt (Tap)", "Open HUD Menu Search"},
    {"Alt + F2", "Run a Command Dialog"},
    {"Ctrl + Alt + T", "Open Terminal"},
    {"Super + E", "Open Files (Nautilus)"},
    {"Super + D", "Show Desktop"},
    {"Super + S", "Workspace Switcher (Expo)"},
    {"Super + W", "Window Spread"},
    {"Super + L", "Lock Screen"},
    {"Ctrl + Alt + Numpad 1-9", "Tile / Snap Window"},
  };

  for (int i = 0; i < static_cast<int>(sizeof(kShortcuts) / sizeof(kShortcuts[0])); ++i)
  {
    GtkWidget* kl = gtk_label_new(kShortcuts[i].first);
    GtkWidget* dl = gtk_label_new(Tr(kShortcuts[i].second));
    gtk_widget_set_halign(kl, GTK_ALIGN_START);
    gtk_widget_set_halign(dl, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), kl, 0, i, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), dl, 1, i, 1, 1);
  }
  gtk_box_pack_start(GTK_BOX(box), grid, TRUE, TRUE, 0);

  GtkWidget* btn = gtk_button_new_with_label(Tr("Open GNOME Keyboard & Layout Settings..."));
  gtk_widget_set_halign(btn, GTK_ALIGN_START);
  g_signal_connect(btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
    SpawnGccPanel("keyboard");
  }), nullptr);
  gtk_box_pack_start(GTK_BOX(box), btn, FALSE, FALSE, 0);
  return box;
}

GtkWidget* BuildAboutPage()
{
  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
  gtk_container_set_border_width(GTK_CONTAINER(box), 24);

  std::string os_name = "Ubuntu";
  std::ifstream ifs("/etc/os-release");
  std::string line;
  while (std::getline(ifs, line))
  {
    if (line.rfind("PRETTY_NAME=", 0) == 0)
    {
      os_name = line.substr(12);
      if (os_name.size() >= 2 && os_name.front() == '"' && os_name.back() == '"')
        os_name = os_name.substr(1, os_name.size() - 2);
      break;
    }
  }

  GtkWidget* logo = gtk_image_new_from_icon_name("distributor-logo", GTK_ICON_SIZE_DIALOG);
  gtk_box_pack_start(GTK_BOX(box), logo, FALSE, FALSE, 4);

  std::string summary = unity::i18n::IsTurkish()
    ? (os_name + "\nMasaüstü Ortamı: Unity 7.4.5 (Wayland + wlroots 0.20 + nux-wayland GLES2)\nOturum IPC: org.ayatana.bamf + D-Bus AppMenu + GSettings")
    : (os_name + "\nDesktop: Unity 7.4.5 (Wayland + wlroots 0.20 + nux-wayland GLES2)\nSession IPC: org.ayatana.bamf + D-Bus AppMenu + GSettings");
  GtkWidget* lbl = gtk_label_new(summary.c_str());
  gtk_label_set_justify(GTK_LABEL(lbl), GTK_JUSTIFY_CENTER);
  gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 8);
  return box;
}

GtkWidget* BuildOverviewPage(SettingsApp* sa)
{
  sa->overview_tiles.clear();
  GtkWidget* sc = gtk_scrolled_window_new(nullptr, nullptr);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
  gtk_container_set_border_width(GTK_CONTAINER(outer), 18);

  struct TileDef
  {
    char const* cat;
    char const* label;
    char const* icon;
    char const* internal_page;
    int notebook_tab;
    char const* gcc_panel;
  };

  static TileDef const kDefs[] = {
    {"Personal", "Appearance", "preferences-desktop-wallpaper", "appearance", 0, nullptr},
    {"Personal", "Desktop & Launcher", "preferences-desktop", "appearance", 1, nullptr},
    {"Personal", "Language Support", "preferences-desktop-locale", "language", 0, "region"},

    {"Hardware", "Displays", "preferences-desktop-display", nullptr, 0, "display"},
    {"Hardware", "Keyboard & Shortcuts", "input-keyboard", "keyboard", 0, nullptr},
    {"Hardware", "Sound", "multimedia-volume-control", nullptr, 0, "sound"},
    {"Hardware", "Power", "gnome-power-manager", nullptr, 0, "power"},

    {"System", "Network", "network-workgroup", nullptr, 0, "network"},
    {"System", "User Accounts", "system-users", nullptr, 0, "users"},
    {"System", "Details / About", "help-about", "about", 0, nullptr},
  };

  static char const* const kCats[] = {"Personal", "Hardware", "System"};
  for (char const* cat : kCats)
  {
    GtkWidget* frame = gtk_frame_new(Tr(cat));
    GtkWidget* flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 5);
    gtk_container_set_border_width(GTK_CONTAINER(flow), 8);

    for (auto const& d : kDefs)
    {
      if (std::strcmp(d.cat, cat) != 0)
        continue;
      GtkWidget* btn = gtk_button_new();
      gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
      gtk_widget_set_size_request(btn, 134, 88);
      GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
      GtkWidget* ic = gtk_image_new_from_icon_name(d.icon, GTK_ICON_SIZE_DND);
      gtk_image_set_pixel_size(GTK_IMAGE(ic), 42);
      char const* loc_lbl = Tr(d.label);
      GtkWidget* tx = gtk_label_new(loc_lbl);
      gtk_label_set_line_wrap(GTK_LABEL(tx), TRUE);
      gtk_label_set_justify(GTK_LABEL(tx), GTK_JUSTIFY_CENTER);
      gtk_box_pack_start(GTK_BOX(vbox), ic, FALSE, FALSE, 0);
      gtk_box_pack_start(GTK_BOX(vbox), tx, FALSE, FALSE, 0);
      gtk_container_add(GTK_CONTAINER(btn), vbox);

      struct ClickCtx { SettingsApp* sa; TileDef def; };
      auto* ctx = new ClickCtx{sa, d};
      g_signal_connect_data(
        btn, "clicked",
        G_CALLBACK(+[](GtkButton*, gpointer ud) {
          auto* c = static_cast<ClickCtx*>(ud);
          if (c->def.internal_page)
          {
            ShowPanelPage(c->sa, c->def.internal_page, c->def.label);
            if (std::strcmp(c->def.internal_page, "appearance") == 0 && c->sa->appearance_nb)
              gtk_notebook_set_current_page(GTK_NOTEBOOK(c->sa->appearance_nb), c->def.notebook_tab);
          }
          else if (c->def.gcc_panel)
          {
            SpawnGccPanel(c->def.gcc_panel);
          }
        }),
        ctx,
        +[](gpointer ud, GClosure*) { delete static_cast<ClickCtx*>(ud); },
        static_cast<GConnectFlags>(0));

      gtk_flow_box_insert(GTK_FLOW_BOX(flow), btn, -1);
      GtkWidget* fb_child = gtk_widget_get_parent(btn);
      sa->overview_tiles.emplace_back(fb_child ? fb_child : btn,
                                      ToLower(std::string(d.label) + " " + loc_lbl));
    }

    gtk_container_add(GTK_CONTAINER(frame), flow);
    gtk_box_pack_start(GTK_BOX(outer), frame, FALSE, FALSE, 0);
  }

  gtk_container_add(GTK_CONTAINER(sc), outer);
  return sc;
}

void RebuildStackPages(SettingsApp* sa, std::string const& active_page)
{
  if (!sa->stack)
    return;

  GList* children = gtk_container_get_children(GTK_CONTAINER(sa->stack));
  for (GList* l = children; l != nullptr; l = l->next)
    gtk_widget_destroy(GTK_WIDGET(l->data));
  g_list_free(children);

  gtk_stack_add_named(GTK_STACK(sa->stack), BuildOverviewPage(sa), "overview");
  gtk_stack_add_named(GTK_STACK(sa->stack), BuildAppearancePage(sa), "appearance");
  gtk_stack_add_named(GTK_STACK(sa->stack), BuildLanguagePage(sa), "language");
  gtk_stack_add_named(GTK_STACK(sa->stack), BuildKeyboardPage(), "keyboard");
  gtk_stack_add_named(GTK_STACK(sa->stack), BuildAboutPage(), "about");
  gtk_widget_show_all(sa->stack);

  gtk_window_set_title(GTK_WINDOW(sa->window), Tr("System Settings"));
  gtk_button_set_label(GTK_BUTTON(sa->back_btn), Tr("< All Settings"));
  gtk_entry_set_placeholder_text(GTK_ENTRY(sa->search_entry), Tr("Search settings..."));

  if (active_page == "appearance")
    ShowPanelPage(sa, "appearance", "Appearance");
  else if (active_page == "behavior")
  {
    ShowPanelPage(sa, "appearance", "Desktop & Launcher");
    if (sa->appearance_nb)
      gtk_notebook_set_current_page(GTK_NOTEBOOK(sa->appearance_nb), 1);
  }
  else if (active_page == "language")
    ShowPanelPage(sa, "language", "Language Support");
  else if (active_page == "keyboard")
    ShowPanelPage(sa, "keyboard", "Keyboard & Shortcuts");
  else if (active_page == "about")
    ShowPanelPage(sa, "about", "Details / About");
  else
    ShowPanelPage(sa, "overview", "All Settings");
}

void OnActivate(GtkApplication* app, gpointer ud)
{
  auto* sa = static_cast<SettingsApp*>(ud);
  sa->app = app;
  sa->gs_unity = OpenUnitySchema("com.canonical.Unity", nullptr);
  sa->gs_unity_iface = OpenUnitySchema("com.canonical.Unity.Interface", nullptr);
  sa->gs_launcher = OpenUnitySchema("com.canonical.Unity.Launcher", nullptr);
  sa->gs_unityshell = OpenUnitySchema("org.compiz.unityshell",
                                      "/org/compiz/profiles/unity/plugins/unityshell/");
  sa->gs_bg = OpenUnitySchema("org.gnome.desktop.background", nullptr);
  sa->gs_iface = OpenUnitySchema("org.gnome.desktop.interface", nullptr);
  sa->gs_locale = OpenUnitySchema("org.gnome.system.locale", nullptr);

  if (sa->gs_locale)
  {
    GSettingsSchema* sc = nullptr;
    g_object_get(sa->gs_locale, "settings-schema", &sc, nullptr);
    if (sc && g_settings_schema_has_key(sc, "region"))
    {
      if (gchar* reg = g_settings_get_string(sa->gs_locale, "region"))
      {
        unity::i18n::SetSystemRegionHint(reg);
        g_free(reg);
      }
    }
    if (sc) g_settings_schema_unref(sc);
  }
  if (sa->gs_unity_iface)
  {
    GSettingsSchema* sc = nullptr;
    g_object_get(sa->gs_unity_iface, "settings-schema", &sc, nullptr);
    if (sc && g_settings_schema_has_key(sc, "ui-language"))
    {
      if (gchar* ul = g_settings_get_string(sa->gs_unity_iface, "ui-language"))
      {
        unity::i18n::SetLanguageOverride(ul);
        g_free(ul);
      }
    }
    if (sc) g_settings_schema_unref(sc);
  }

  gtk_window_set_default_icon_name("preferences-system");
  sa->window = gtk_application_window_new(app);
  gtk_window_set_default_size(GTK_WINDOW(sa->window), 780, 520);
  gtk_window_set_icon_name(GTK_WINDOW(sa->window), "preferences-system");

  sa->header = gtk_header_bar_new();
  gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(sa->header), TRUE);
  gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(sa->header), "close,minimize,maximize:");
  gtk_header_bar_set_title(GTK_HEADER_BAR(sa->header), Tr("System Settings"));
  gtk_header_bar_set_subtitle(GTK_HEADER_BAR(sa->header), Tr("All Settings"));

  sa->back_btn = gtk_button_new_with_label(Tr("< All Settings"));
  gtk_header_bar_pack_start(GTK_HEADER_BAR(sa->header), sa->back_btn);

  sa->search_entry = gtk_search_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(sa->search_entry), Tr("Search settings..."));
  gtk_widget_set_size_request(sa->search_entry, 210, -1);
  gtk_header_bar_pack_end(GTK_HEADER_BAR(sa->header), sa->search_entry);
  gtk_window_set_titlebar(GTK_WINDOW(sa->window), sa->header);

  sa->stack = gtk_stack_new();
  gtk_stack_set_transition_type(GTK_STACK(sa->stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
  gtk_container_add(GTK_CONTAINER(sa->window), sa->stack);

  g_signal_connect(sa->back_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer p) {
    ShowPanelPage(static_cast<SettingsApp*>(p), "overview", "All Settings");
  }), sa);

  g_signal_connect(sa->search_entry, "search-changed", G_CALLBACK(+[](GtkSearchEntry* e, gpointer p) {
    auto* s = static_cast<SettingsApp*>(p);
    std::string q = ToLower(gtk_entry_get_text(GTK_ENTRY(e)));
    for (auto const& [tile, lbl] : s->overview_tiles)
      gtk_widget_set_visible(tile, q.empty() || lbl.find(q) != std::string::npos);
  }), sa);

  gtk_widget_show_all(sa->window);
  RebuildStackPages(sa, sa->initial_panel);

  if (sa->demo_icon_size >= 32 && sa->demo_icon_size <= 64)
  {
    g_timeout_add(150, +[](gpointer p) -> gboolean {
      auto* s = static_cast<SettingsApp*>(p);
      if (s->icon_scale)
        gtk_range_set_value(GTK_RANGE(s->icon_scale), static_cast<double>(s->demo_icon_size));
      return G_SOURCE_REMOVE;
    }, sa);
  }
}

} // namespace

int main(int argc, char** argv)
{
  unity::i18n::Init();

  // Bind BAMF_DESKTOP_FILE_HINT and Wayland app_id ("unity-wayland-settings") to pinned gear icon
#ifdef UNITY_WAYLAND_SETTINGS_DESKTOP
  {
    std::error_code ec;
    if (fs::exists(UNITY_WAYLAND_SETTINGS_DESKTOP, ec))
      setenv("BAMF_DESKTOP_FILE_HINT", UNITY_WAYLAND_SETTINGS_DESKTOP, 0);
  }
#endif
  for (char const* p : {"/usr/local/share/applications/unity-wayland-settings.desktop",
                        "/opt/unity7-wayland/share/applications/unity-wayland-settings.desktop"})
  {
    std::error_code ec;
    if (fs::exists(p, ec))
    {
      setenv("BAMF_DESKTOP_FILE_HINT", p, 0);
      break;
    }
  }

  g_set_prgname("unity-wayland-settings");
  gdk_set_program_class("unity-wayland-settings");

  SettingsApp sa;
  std::vector<char*> gtk_argv;
  gtk_argv.push_back(argv[0]);
  for (int i = 1; i < argc; ++i)
  {
    if (std::strcmp(argv[i], "--panel") == 0 && i + 1 < argc)
      sa.initial_panel = argv[++i];
    else if (std::strcmp(argv[i], "--demo-icon-size") == 0 && i + 1 < argc)
      sa.demo_icon_size = std::atoi(argv[++i]);
    else
      gtk_argv.push_back(argv[i]);
  }
  int gtk_argc = static_cast<int>(gtk_argv.size());
  gtk_argv.push_back(nullptr);

  // Use nullptr application_id so GTK3 Wayland uses g_get_prgname() == "unity-wayland-settings" as xdg_toplevel app_id
  GtkApplication* app = gtk_application_new(nullptr, G_APPLICATION_NON_UNIQUE);
  g_signal_connect(app, "activate", G_CALLBACK(OnActivate), &sa);
  int rc = g_application_run(G_APPLICATION(app), gtk_argc, gtk_argv.data());

  if (sa.preview_pb) g_object_unref(sa.preview_pb);
  if (sa.gs_unity) g_object_unref(sa.gs_unity);
  if (sa.gs_unity_iface) g_object_unref(sa.gs_unity_iface);
  if (sa.gs_launcher) g_object_unref(sa.gs_launcher);
  if (sa.gs_unityshell) g_object_unref(sa.gs_unityshell);
  if (sa.gs_bg) g_object_unref(sa.gs_bg);
  if (sa.gs_iface) g_object_unref(sa.gs_iface);
  if (sa.gs_locale) g_object_unref(sa.gs_locale);
  g_object_unref(app);
  return rc;
}
