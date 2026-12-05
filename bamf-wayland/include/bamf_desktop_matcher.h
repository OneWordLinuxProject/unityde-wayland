#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace bamf
{

struct DesktopEntryInfo
{
  std::string desktop_file;   // Full path, e.g. /usr/share/applications/firefox.desktop
  std::string desktop_id;     // Basename without .desktop
  std::string name;           // Localized Display Name
  std::string icon;           // Icon name or path
  std::string exec_trimmed;   // Normalized executable token (per bamf-matcher.c)
  std::string startup_wm_class;
  std::vector<std::string> mime_types;
  bool no_display = false;
};

class DesktopMatcher
{
public:
  DesktopMatcher();

  void LoadIndexAndDirectories(std::vector<std::string> const& extra_dirs = {});
  void InsertDesktopFile(std::string const& path);
  void RegisterPidHint(std::int32_t pid, std::string const& desktop_file);

  // Implements bamf-matcher.c hierarchy:
  // 1) BAMF_DESKTOP_FILE_HINT / --desktop_file_hint / explicit PID hint
  // 2) Wayland app_id -> desktop_id / StartupWMClass
  // 3) libgtop-2.0 proc_args trimmed Exec lookup
  DesktopEntryInfo const* MatchWindow(std::string const& app_id,
                                      std::string const& title,
                                      std::int32_t pid) const;

  DesktopEntryInfo const* FindByDesktopFile(std::string const& desktop_file) const;

  static std::string TrimExec(std::string const& cmdline);
  static bool IsBadClassValue(std::string const& cls);
  static std::string GetProcessCmdline(std::int32_t pid);
  static std::string GetProcessDesktopHint(std::int32_t pid);

private:
  void ScanDirectory(std::string const& dir);
  void LoadBamfIndex(std::string const& index_path, std::string const& dir);

  std::unordered_map<std::string, DesktopEntryInfo> by_path_;
  std::unordered_map<std::string, std::string> by_id_lower_;
  std::unordered_map<std::string, std::string> by_wmclass_lower_;
  std::unordered_map<std::string, std::vector<std::string>> by_exec_lower_;
  std::unordered_map<std::int32_t, std::string> pid_hints_;
};

} // namespace bamf
