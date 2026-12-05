#include "bamf_desktop_matcher.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <gio/gdesktopappinfo.h>
#include <glibtop/procargs.h>
#include <regex>
#include <sstream>

namespace fs = std::filesystem;

namespace bamf
{
namespace
{

std::string ToLower(std::string s)
{
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

// Exact regex rules from bamf-matcher.c lines 57-82
std::vector<std::regex> const& BadPrefixes()
{
  static std::vector<std::regex> const kList = {
    std::regex("^gksu(do)?$"),
    std::regex("^sudo$"),
    std::regex("^su-to-root$"),
    std::regex("^amdxdg-su$"),
    std::regex("^java(ws)?$"),
    std::regex("^cli$"),
    std::regex("^mono$"),
    std::regex("^ruby$"),
    std::regex("^padsp$"),
    std::regex("^aoss$"),
    std::regex("^python(\\d(\\.\\d)?)?$"),
    std::regex("^(ba)?sh$"),
    std::regex("^perl$"),
    std::regex("^env$"),
    std::regex("^xdg-open$"),
    std::regex("^qmlscene$"),
    std::regex("^qmlviewer$"),
    std::regex("^unity-webapps-runner$"),
    std::regex("^webapp-container$"),
    std::regex("^net\\.sourceforge\\.jnlp\\.runtime\\.Boot$"),
    std::regex("^rt\\.jar$"),
    std::regex("^com\\.sun\\.javaws\\.Main$"),
    std::regex("^deploy\\.jar$"),
  };
  return kList;
}

std::vector<std::regex> const& GoodPrefixes()
{
  static std::vector<std::regex> const kList = {
    std::regex("^unity-control-center$"),
    std::regex("^libreoffice$"),
    std::regex("^ooffice$"),
    std::regex("^wine$"),
    std::regex("^steam$"),
    std::regex("^sol$"),
  };
  return kList;
}

std::regex const& BadSuffixRegex()
{
  static std::regex const kRe("(\\.bin|\\.py|\\.pl|\\.qml)$");
  return kRe;
}

std::vector<std::string> SplitWhitespace(std::string const& s)
{
  std::istringstream iss(s);
  std::vector<std::string> tokens;
  std::string tok;
  while (iss >> tok)
    tokens.push_back(tok);
  return tokens;
}

} // namespace

DesktopMatcher::DesktopMatcher() = default;

bool DesktopMatcher::IsBadClassValue(std::string const& cls)
{
  return cls == "sun-awt-X11-XFramePeer" ||
         cls == "net-sourceforge-jnlp-runtime-Boot" ||
         cls == "com-sun-javaws-Main" ||
         cls == "VCLSalFrame";
}

std::string DesktopMatcher::TrimExec(std::string const& cmdline)
{
  if (cmdline.empty())
    return "";

  auto tokens = SplitWhitespace(cmdline);
  for (std::string tok : tokens)
  {
    // Strip quotes & field codes (%U, %F, etc.)
    if (tok.size() >= 2 && tok[0] == '%')
      continue;
    while (!tok.empty() && (tok.front() == '"' || tok.front() == '\''))
      tok.erase(tok.begin());
    while (!tok.empty() && (tok.back() == '"' || tok.back() == '\''))
      tok.pop_back();
    if (tok.empty())
      continue;

    // Skip KEY=VAL env assignments after 'env'
    if (tok.find('=') != std::string::npos && tok[0] != '/')
      continue;

    // Skip CLI flags unless we've matched something
    if (tok[0] == '-')
      continue;

    std::string base = fs::path(tok).filename().string();
    std::string base_lower = ToLower(base);

    bool is_bad = false;
    for (auto const& re : BadPrefixes())
    {
      if (std::regex_match(base_lower, re))
      {
        is_bad = true;
        break;
      }
    }
    if (is_bad)
      continue;

    base_lower = std::regex_replace(base_lower, BadSuffixRegex(), "");
    for (auto const& re : GoodPrefixes())
    {
      if (std::regex_match(base_lower, re))
        return base_lower;
    }
    return base_lower;
  }

  return "";
}

std::string DesktopMatcher::GetProcessCmdline(std::int32_t pid)
{
  if (pid <= 0)
    return "";
  glibtop_proc_args buf{};
  gchar** argv = glibtop_get_proc_argv(&buf, static_cast<pid_t>(pid), 1024);
  if (!argv)
    return "";
  std::string joined;
  for (int i = 0; argv[i]; ++i)
  {
    if (i > 0)
      joined += ' ';
    joined += argv[i];
  }
  g_strfreev(argv);
  return joined;
}

std::string DesktopMatcher::GetProcessDesktopHint(std::int32_t pid)
{
  if (pid <= 0)
    return "";

  // 1) Check --desktop_file_hint in proc args
  std::string cmdline = GetProcessCmdline(pid);
  if (!cmdline.empty())
  {
    auto pos = cmdline.find("--desktop_file_hint=");
    if (pos != std::string::npos)
    {
      auto start = pos + std::string("--desktop_file_hint=").size();
      auto end = cmdline.find(' ', start);
      return cmdline.substr(start, end == std::string::npos ? std::string::npos : end - start);
    }
  }

  // 2) Check BAMF_DESKTOP_FILE_HINT in /proc/<pid>/environ
  std::string env_path = "/proc/" + std::to_string(pid) + "/environ";
  std::ifstream ifs(env_path, std::ios::binary);
  if (ifs)
  {
    std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    std::size_t idx = 0;
    constexpr char const kKey[] = "BAMF_DESKTOP_FILE_HINT=";
    constexpr std::size_t kKeyLen = sizeof(kKey) - 1;
    while (idx < raw.size())
    {
      std::size_t nul = raw.find('\0', idx);
      std::string entry = raw.substr(idx, nul == std::string::npos ? std::string::npos : nul - idx);
      if (entry.compare(0, kKeyLen, kKey) == 0)
        return entry.substr(kKeyLen);
      if (nul == std::string::npos)
        break;
      idx = nul + 1;
    }
  }

  return "";
}

void DesktopMatcher::LoadIndexAndDirectories(std::vector<std::string> const& extra_dirs)
{
  std::vector<std::string> dirs;
  if (char const* extra_env = g_getenv("BAMF_EXTRA_APPLICATIONS_DIR"))
  {
    if (*extra_env)
      dirs.emplace_back(extra_env);
  }
  for (auto const& d : extra_dirs)
    dirs.push_back(d);

  if (char const* data_home = g_get_user_data_dir())
    dirs.push_back(std::string(data_home) + "/applications");
  dirs.emplace_back("/usr/local/share/applications");
  dirs.emplace_back("/usr/share/applications");

  for (auto const& d : dirs)
  {
    std::error_code ec;
    if (!fs::exists(d, ec) || !fs::is_directory(d, ec))
      continue;
    std::string index_file = d + "/bamf-2.index";
    if (fs::exists(index_file, ec))
      LoadBamfIndex(index_file, d);
    ScanDirectory(d);
  }
}

void DesktopMatcher::LoadBamfIndex(std::string const& index_path, std::string const& dir)
{
  std::ifstream ifs(index_path);
  if (!ifs)
    return;

  std::string line;
  while (std::getline(ifs, line))
  {
    if (line.empty())
      continue;
    // Order: 0 Desktop-Id, 1 Exec, 2 StartupWMClass, 3 ShowIn, 4 NoDisplay
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (int col = 0; col < 4; ++col)
    {
      auto tab = line.find('\t', start);
      if (tab == std::string::npos)
        break;
      parts.push_back(line.substr(start, tab - start));
      start = tab + 1;
    }
    parts.push_back(line.substr(start));
    if (parts.size() < 2)
      continue;

    std::string full_path = dir + "/" + parts[0];
    if (by_path_.count(full_path))
      continue;

    std::error_code ec;
    if (fs::exists(full_path, ec))
      InsertDesktopFile(full_path);
  }
}

void DesktopMatcher::ScanDirectory(std::string const& dir)
{
  std::error_code ec;
  for (auto const& entry : fs::directory_iterator(dir, ec))
  {
    if (!entry.is_regular_file(ec))
      continue;
    if (entry.path().extension() == ".desktop")
      InsertDesktopFile(entry.path().string());
  }
}

void DesktopMatcher::InsertDesktopFile(std::string const& path)
{
  GDesktopAppInfo* app = g_desktop_app_info_new_from_filename(path.c_str());
  if (!app)
    return;

  DesktopEntryInfo info;
  info.desktop_file = path;
  info.desktop_id = fs::path(path).stem().string();
  if (char const* disp_name = g_app_info_get_display_name(G_APP_INFO(app)))
    info.name = disp_name;
  else
    info.name = info.desktop_id;

  if (GIcon* gicon = g_app_info_get_icon(G_APP_INFO(app)))
  {
    gchar* s = g_icon_to_string(gicon);
    if (s)
    {
      info.icon = s;
      g_free(s);
    }
  }
  if (info.icon.empty())
    info.icon = "application-default-icon";

  if (char const* cmd = g_app_info_get_commandline(G_APP_INFO(app)))
    info.exec_trimmed = TrimExec(cmd);

  if (gchar* wmclass = g_desktop_app_info_get_string(app, "StartupWMClass"))
  {
    info.startup_wm_class = wmclass;
    g_free(wmclass);
  }

  info.no_display = g_desktop_app_info_get_nodisplay(app);

  if (char const* const* mimes = g_app_info_get_supported_types(G_APP_INFO(app)))
  {
    for (int i = 0; mimes[i]; ++i)
      info.mime_types.emplace_back(mimes[i]);
  }

  g_object_unref(app);

  by_path_[path] = info;
  by_id_lower_[ToLower(info.desktop_id)] = path;

  if (!info.startup_wm_class.empty() && !IsBadClassValue(info.startup_wm_class))
    by_wmclass_lower_[ToLower(info.startup_wm_class)] = path;

  if (!info.exec_trimmed.empty())
  {
    auto& vec = by_exec_lower_[info.exec_trimmed];
    if (std::find(vec.begin(), vec.end(), path) == vec.end())
    {
      // Prefer exact desktop_id == exec_trimmed and non-NoDisplay entries
      if (!info.no_display && ToLower(info.desktop_id) == info.exec_trimmed)
        vec.insert(vec.begin(), path);
      else
        vec.push_back(path);
    }
  }
}

void DesktopMatcher::RegisterPidHint(std::int32_t pid, std::string const& desktop_file)
{
  if (pid > 0 && !desktop_file.empty())
    pid_hints_[pid] = desktop_file;
}

DesktopEntryInfo const* DesktopMatcher::FindByDesktopFile(std::string const& desktop_file) const
{
  auto it = by_path_.find(desktop_file);
  if (it != by_path_.end())
    return &it->second;
  return nullptr;
}

DesktopEntryInfo const* DesktopMatcher::MatchWindow(std::string const& app_id,
                                                    std::string const&,
                                                    std::int32_t pid) const
{
  // 1) Explicit PID registration or BAMF_DESKTOP_FILE_HINT / --desktop_file_hint
  if (pid > 0)
  {
    auto pit = pid_hints_.find(pid);
    if (pit != pid_hints_.end())
    {
      if (auto const* found = FindByDesktopFile(pit->second))
        return found;
    }
    std::string hint = GetProcessDesktopHint(pid);
    if (!hint.empty())
    {
      if (auto const* found = FindByDesktopFile(hint))
        return found;
      auto id_it = by_id_lower_.find(ToLower(fs::path(hint).stem().string()));
      if (id_it != by_id_lower_.end())
        return FindByDesktopFile(id_it->second);
    }
  }

  // 2) Wayland app_id -> desktop_id / StartupWMClass / suffix component
  if (!app_id.empty() && !IsBadClassValue(app_id))
  {
    std::string lower = ToLower(app_id);
    if (lower.size() > 8 && lower.substr(lower.size() - 8) == ".desktop")
      lower.resize(lower.size() - 8);

    if (auto it = by_id_lower_.find(lower); it != by_id_lower_.end())
      return FindByDesktopFile(it->second);

    if (auto wit = by_wmclass_lower_.find(lower); wit != by_wmclass_lower_.end())
      return FindByDesktopFile(wit->second);

    // Reverse-DNS app_id fallback: e.g. org.gnome.Nautilus -> nautilus
    auto dot = lower.rfind('.');
    if (dot != std::string::npos && dot + 1 < lower.size())
    {
      std::string tail = lower.substr(dot + 1);
      if (auto tit = by_id_lower_.find(tail); tit != by_id_lower_.end())
        return FindByDesktopFile(tit->second);
      if (auto eit = by_exec_lower_.find(tail); eit != by_exec_lower_.end() && !eit->second.empty())
        return FindByDesktopFile(eit->second.front());
    }
  }

  // 3) Process Exec via libgtop-2.0
  if (pid > 0)
  {
    std::string cmdline = GetProcessCmdline(pid);
    std::string exec = TrimExec(cmdline);
    if (!exec.empty())
    {
      if (auto eit = by_exec_lower_.find(exec); eit != by_exec_lower_.end() && !eit->second.empty())
        return FindByDesktopFile(eit->second.front());
      if (auto iit = by_id_lower_.find(exec); iit != by_id_lower_.end())
        return FindByDesktopFile(iit->second);
    }
  }

  return nullptr;
}

} // namespace bamf
