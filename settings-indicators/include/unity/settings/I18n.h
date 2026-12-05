#pragma once

#include <ctime>
#include <string>

namespace unity
{
namespace i18n
{

// Initializes setlocale(LC_ALL, "") and GNU gettext domain ("unity7-wayland")
void Init(std::string const& locale_dir_override = "");

// Sets explicit UI language override ("tr", "tr_TR.UTF-8", "en", "en_US.UTF-8", or "" for system auto)
void SetLanguageOverride(std::string const& lang_spec);

// Optional fallback region/locale hint from org.gnome.system.locale when override is empty
void SetSystemRegionHint(std::string const& region_spec);

// Returns true when Turkish ("tr*") is active via override, region hint, LC_ALL, LC_MESSAGES, or LANG
bool IsTurkish();

// Returns active language code ("tr" or "en")
std::string ActiveLanguageCode();

// Translates an English msgid via embedded Turkish catalog + GNU dgettext("unity7-wayland", msgid)
char const* Tr(char const* msgid);
inline std::string TrS(char const* msgid) { return Tr(msgid); }

// Locale-aware strftime helpers for Top Panel & Calendar Popup
std::string FormatTopBarDateTime(std::tm const& tm_now);
std::string FormatCalendarFullDate(std::tm const& tm_now);
std::string FormatCalendarMonthYear(std::tm const& tm_month);
std::string FormatLockScreenTime(std::tm const& tm_now);

} // namespace i18n
} // namespace unity
