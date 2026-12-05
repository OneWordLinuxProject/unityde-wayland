#include "unity/settings/I18n.h"

#include <algorithm>
#include <cctype>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <libintl.h>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace unity
{
namespace i18n
{

namespace
{

std::string g_lang_override;
std::string g_region_hint;
bool g_initialized = false;

bool StartsWithTr(char const* s)
{
  if (!s || !*s)
    return false;
  return (s[0] == 't' || s[0] == 'T') && (s[1] == 'r' || s[1] == 'R') &&
         (s[2] == '\0' || s[2] == '_' || s[2] == '.' || s[2] == '-' || s[2] == ':');
}

bool StartsWithEnOrC(char const* s)
{
  if (!s || !*s)
    return false;
  if ((s[0] == 'C' || s[0] == 'c') && (s[1] == '\0' || s[1] == '.'))
    return true;
  return (s[0] == 'e' || s[0] == 'E') && (s[1] == 'n' || s[1] == 'N') &&
         (s[2] == '\0' || s[2] == '_' || s[2] == '.' || s[2] == '-' || s[2] == ':');
}

char const* const kTrMonths[12] = {
  "Ocak", "Şubat", "Mart", "Nisan", "Mayıs", "Haziran",
  "Temmuz", "Ağustos", "Eylül", "Ekim", "Kasım", "Aralık"
};

char const* const kTrWeekdays[7] = {
  "Pazar", "Pazartesi", "Salı", "Çarşamba", "Perşembe", "Cuma", "Cumartesi"
};

char const* const kTrShortWeekdays[7] = {
  "Paz", "Pzt", "Sal", "Çar", "Per", "Cum", "Cmt"
};

char const* const kEnShortMonths[12] = {
  "Jan", "Feb", "Mar", "Apr", "May", "Jun",
  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

char const* const kEnFullMonths[12] = {
  "January", "February", "March", "April", "May", "June",
  "July", "August", "September", "October", "November", "December"
};

char const* const kEnShortWeekdays[7] = {
  "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
};

char const* const kEnFullWeekdays[7] = {
  "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};

std::unordered_map<std::string_view, char const*> const& TurkishCatalog()
{
  static std::unordered_map<std::string_view, char const*> const kMap = {
    // Top Panel & Global Menu
    {"Ubuntu Desktop", "Ubuntu Masaüstü"},
    {"Dash Home", "Başlangıç"},
    {"HUD", "HUD"},
    {"File", "Dosya"},
    {"Edit", "Düzen"},
    {"View", "Görünüm"},
    {"Window", "Pencere"},
    {"Help", "Yardım"},

    // Dash & Scopes
    {"Search your computer", "Bilgisayarınızda arayın"},
    {"Home", "Başlangıç"},
    {"Applications", "Uygulamalar"},
    {"Files", "Dosyalar"},
    {"Music", "Müzik"},
    {"Video", "Video"},
    {"Videos", "Video"},
    {"Launch", "Başlat"},
    {"Application", "Uygulama"},
    {"Folder", "Klasör"},
    {"Home File", "Ev Dosyası"},
    {"Music File", "Müzik Dosyası"},
    {"Video File", "Video Dosyası"},
    {"Run command: ", "Komut çalıştır: "},
    {"Execute in shell", "Kabukta çalıştır"},

    // HUD & Run Command (Alt / Alt+F2)
    {"Desktop", "Masaüstü"},
    {"Type a command...", "Komut yazın..."},
    {"Run a command", "Komut çalıştır"},
    {"File > New Window", "Dosya > Yeni Pencere"},
    {"File > New Tab", "Dosya > Yeni Sekme"},
    {"File > Open File...", "Dosya > Dosya Aç..."},
    {"File > Save", "Dosya > Kaydet"},
    {"File > Save As...", "Dosya > Farklı Kaydet..."},
    {"File > Close Window", "Dosya > Pencereyi Kapat"},
    {"Edit > Undo", "Düzen > Geri Al"},
    {"Edit > Redo", "Düzen > Yinele"},
    {"Edit > Cut", "Düzen > Kes"},
    {"Edit > Copy", "Düzen > Kopyala"},
    {"Edit > Paste", "Düzen > Yapıştır"},
    {"Edit > Preferences", "Düzen > Tercihler"},
    {"View > Zoom In", "Görünüm > Yakınlaştır"},
    {"View > Zoom Out", "Görünüm > Uzaklaştır"},
    {"View > Fullscreen", "Görünüm > Tam Ekran"},
    {"Window > Maximize", "Pencere > Ekranı Kapla"},
    {"Window > Minimize", "Pencere > Küçült"},
    {"Help > About", "Yardım > Hakkında"},

    // Desktop Right-Click Menu
    {"New Folder", "Yeni Klasör"},
    {"Untitled Folder", "Adsız Klasör"},
    {"Open in Terminal", "Uçbirimde Aç"},
    {"Change Desktop Background...", "Masaüstü Arka Planını Değiştir..."},

    // Launcher Quicklist & Shortcut Hints Overlay
    {"Unlock from Launcher", "Başlatıcıdan Kaldır"},
    {"Lock to Launcher", "Başlatıcıya Sabitle"},
    {"Quit", "Çıkış"},
    {"Keyboard Shortcuts", "Klavye Kısayolları"},
    {"Open the Dash", "Başlangıç Ekranını (Dash) Aç"},
    {"Open Launcher & Shortcut Numbers (1-9, 0)", "Başlatıcıyı ve Kısayol Numaralarını Göster (1-9, 0)"},
    {"Open the HUD (Head-Up Display)", "HUD Komut Arama Ekranını Aç"},
    {"Workspace Switcher (Expo)", "Çalışma Alanı Değiştirici (Expo)"},
    {"Spread Windows in Current Workspace", "Mevcut Çalışma Alanındaki Pencereleri Yay"},
    {"Spread Windows of Active Application", "Etkin Uygulamanın Pencerelerini Yay"},
    {"Lock the Screen", "Ekranı Kilitle"},
    {"Switch Applications", "Uygulamalar Arasında Geçiş Yap"},
    {"Show Desktop", "Masaüstünü Göster"},
    {"Grid Snap Window", "Pencereyi Izgaraya Hizala"},

    // Lock Screen
    {"Ubuntu Unity Lock Screen", "Ubuntu Unity Kilit Ekranı"},
    {"Password", "Parola"},
    {"Invalid password, please try again.", "Geçersiz parola, lütfen tekrar deneyin."},

    // System Indicators (Sound, Network, Power, DateTime, Session, SNI)
    {"Hide Tray Item", "Sistem Tepsisi Öğesini Gizle"},
    {"Sound Settings...", "Ses Ayarları..."},
    {"Muted", "Sessiz"},
    {"Mute", "Sessiz"},
    {"Unmute", "Sesi Aç"},
    {"Volume Up (+5%)", "Sesi Artır (+%5)"},
    {"Volume Down (-5%)", "Sesi Azalt (-%5)"},
    {"Media Player", "Medya Oynatıcı"},
    {"Wi-Fi", "Wi-Fi Ağları"},
    {"Wi-Fi Networks", "Wi-Fi Ağları"},
    {"No Wi-Fi networks found", "Wi-Fi ağı bulunamadı"},
    {"Wi-Fi Disabled", "Wi-Fi Kapalı"},
    {"Connected: ", "Bağlı: "},
    {"Offline", "Çevrimdışı"},
    {"VPN Connections", "VPN Bağlantıları"},
    {"Connection Information", "Bağlantı Bilgileri"},
    {"Edit Connections...", "Ağ Ayarları..."},
    {"Network Settings...", "Ağ Ayarları..."},
    {"Charging", "Şarj Oluyor"},
    {"Discharging", "Pil Kullanılıyor"},
    {"Full", "Tam Dolu"},
    {"Not charging", "Şarj Olmuyor"},
    {"AC Power", "Şebeke Gücü"},
    {"AC Power (100%)", "Pil Durumu: Şebeke Gücü (%100)"},
    {"Battery Status", "Pil Durumu"},
    {"Power Settings...", "Güç Ayarları..."},
    {"Open Calendar", "Takvimi Aç"},
    {"Time & Date Settings...", "Tarih ve Saat Ayarları..."},
    {"Local Time: ", "Yerel Saat: "},
    {"About This Computer", "Bu Bilgisayar Hakkında"},
    {"System Settings...", "Sistem Ayarları..."},
    {"Lock Screen  (Super+L)", "Ekranı Kilitle  (Super+L)"},
    {"Lock Screen", "Ekranı Kilitle"},
    {"Log Out...", "Oturumu Kapat..."},
    {"Suspend", "Askıya Al"},
    {"Restart...", "Yeniden Başlat..."},
    {"Shut Down...", "Bilgisayarı Kapat..."},

    // unity-wayland-settings (System Settings GTK3 UI)
    {"System Settings", "Sistem Ayarları"},
    {"All Settings", "Tüm Ayarlar"},
    {"< All Settings", "< Tüm Ayarlar"},
    {"Search settings...", "Ayarlarda ara..."},
    {"Personal", "Kişisel"},
    {"Hardware", "Donanım"},
    {"System", "Sistem"},
    {"Appearance", "Görünüm"},
    {"Desktop & Launcher", "Masaüstü ve Başlatıcı"},
    {"Language Support", "Dil Desteği"},
    {"Displays", "Ekranlar"},
    {"Keyboard & Shortcuts", "Klavye ve Kısayollar"},
    {"Sound", "Ses"},
    {"Power", "Güç"},
    {"Network", "Ağ"},
    {"User Accounts", "Kullanıcı Hesapları"},
    {"Details / About", "Hakkında"},
    {"Look", "Görünüm"},
    {"Behavior", "Davranış"},
    {"Theme:", "Tema:"},
    {"Launcher icon size (32px - 64px):", "Başlatıcı simge boyutu (32px - 64px):"},
    {"Launcher opacity:", "Başlatıcı saydamlığı:"},
    {"Desktop Wallpapers", "Masaüstü Duvar Kâğıtları"},
    {"Auto-hide the Launcher:", "Başlatıcıyı otomatik gizle:"},
    {"Reveal sensitivity:", "Belirme hassasiyeti:"},
    {"Enable workspaces", "Çalışma alanlarını etkinleştir"},
    {"Add show desktop icon to the Launcher", "Başlatıcıya masaüstünü göster simgesi ekle"},
    {"Show the menus for a window:", "Pencere menülerini şurada göster:"},
    {"In the menu bar", "Üst menü çubuğunda"},
    {"In the window's title bar", "Pencere başlık çubuğunda"},
    {"Always show menus", "Menüleri her zaman göster"},
    {"Open GNOME Keyboard & Layout Settings...", "GNOME Klavye ve Düzen Ayarlarını Aç..."},
    {"Open GNOME Region & Language Settings...", "GNOME Bölge ve Dil Ayarlarını Aç..."},
    {"Desktop Interface Language:", "Masaüstü Arayüz Dili:"},
    {"System Default (Automatic)", "Sistem Varsayılanı (Otomatik)"},
    {"Turkish (Türkiye) — tr_TR.UTF-8", "Türkçe (Türkiye) — tr_TR.UTF-8"},
    {"English (United States) — en_US.UTF-8", "İngilizce (ABD) — en_US.UTF-8"},
    {"Changes apply live across the Unity 7 Wayland Panel, Dash, HUD, Indicators, and System Settings.",
     "Değişiklikler Unity 7 Wayland Üst Panel, Başlangıç (Dash), HUD, Göstergeler ve Sistem Ayarları genelinde anında uygulanır."},
    {"Open Dash Home", "Başlangıç (Dash) Ekranını Aç"},
    {"Show Launcher & Numbered Shortcuts", "Başlatıcıyı ve Numaralı Kısayolları Göster"},
    {"Open HUD Menu Search", "HUD Menü Aramasını Aç"},
    {"Run a Command Dialog", "Komut Çalıştır Penceresi"},
    {"Switch Windows", "Pencereler Arasında Geçiş Yap"},
    {"Open Terminal", "Uçbirimi Aç"},
    {"Open Files (Nautilus)", "Dosya Yöneticisini Aç"},
    {"Window Spread", "Pencere Yayma (Spread)"},
    {"Tile / Snap Window", "Pencereyi Izgaraya Hizala"},
  };
  return kMap;
}

void RefreshCLocale()
{
  if (IsTurkish())
  {
    if (!std::setlocale(LC_ALL, "tr_TR.UTF-8"))
    {
      if (!std::setlocale(LC_ALL, "tr_TR.utf8"))
        std::setlocale(LC_ALL, "");
    }
  }
  else if (!g_lang_override.empty() && StartsWithEnOrC(g_lang_override.c_str()))
  {
    if (!std::setlocale(LC_ALL, "C.UTF-8"))
      std::setlocale(LC_ALL, "C");
  }
  else
  {
    std::setlocale(LC_ALL, "");
  }
}

} // namespace

void Init(std::string const& locale_dir_override)
{
  std::setlocale(LC_ALL, "");

  std::vector<std::string> candidates;
  if (!locale_dir_override.empty())
    candidates.push_back(locale_dir_override);
  if (char const* env_dir = std::getenv("UNITY_LOCALE_DIR"); env_dir && *env_dir)
    candidates.emplace_back(env_dir);
#ifdef UNITY_COMPILE_LOCALE_DIR
  candidates.emplace_back(UNITY_COMPILE_LOCALE_DIR);
#endif
  candidates.emplace_back("/usr/local/share/locale");
  candidates.emplace_back("/opt/unity7-wayland/share/locale");
  candidates.emplace_back("/usr/share/locale");

  std::string chosen = "/usr/share/locale";
  for (auto const& d : candidates)
  {
    std::error_code ec;
    if (fs::exists(d, ec))
    {
      chosen = d;
      break;
    }
  }

  bindtextdomain("unity7-wayland", chosen.c_str());
  bind_textdomain_codeset("unity7-wayland", "UTF-8");
  g_initialized = true;
  RefreshCLocale();
}

void SetLanguageOverride(std::string const& lang_spec)
{
  if (!g_initialized)
    Init();
  g_lang_override = lang_spec;
  if (StartsWithTr(lang_spec.c_str()))
  {
    setenv("LANGUAGE", "tr_TR:tr", 1);
  }
  else if (StartsWithEnOrC(lang_spec.c_str()))
  {
    setenv("LANGUAGE", "en_US:en", 1);
  }
  RefreshCLocale();
}

void SetSystemRegionHint(std::string const& region_spec)
{
  g_region_hint = region_spec;
  if (g_lang_override.empty())
    RefreshCLocale();
}

bool IsTurkish()
{
  if (!g_initialized)
    Init();

  if (!g_lang_override.empty())
  {
    if (StartsWithTr(g_lang_override.c_str()))
      return true;
    if (StartsWithEnOrC(g_lang_override.c_str()))
      return false;
  }

  for (char const* env_name : {"LC_ALL", "LC_MESSAGES", "LANGUAGE", "LANG"})
  {
    char const* val = std::getenv(env_name);
    if (val && *val)
    {
      if (StartsWithTr(val))
        return true;
      if (StartsWithEnOrC(val))
        return false;
    }
  }

  if (!g_region_hint.empty() && StartsWithTr(g_region_hint.c_str()))
    return true;

  return false;
}

std::string ActiveLanguageCode()
{
  return IsTurkish() ? "tr" : "en";
}

char const* Tr(char const* msgid)
{
  if (!msgid || !*msgid)
    return "";
  if (!IsTurkish())
    return msgid;

  auto const& cat = TurkishCatalog();
  if (auto it = cat.find(msgid); it != cat.end())
    return it->second;

  char const* gt = dgettext("unity7-wayland", msgid);
  if (gt && gt != msgid)
    return gt;
  return msgid;
}

std::string FormatTopBarDateTime(std::tm const& tm_now)
{
  int mon = std::clamp(tm_now.tm_mon, 0, 11);
  int wday = std::clamp(tm_now.tm_wday, 0, 6);
  char hm[16]{};
  std::snprintf(hm, sizeof(hm), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);

  if (IsTurkish())
  {
    // Exact Turkish format: "5 Aralık Cumartesi, 23:14" (via setlocale strftime with UTF-8 fallback)
    RefreshCLocale();
    char buf[96]{};
    if (std::strftime(buf, sizeof(buf), "%e %B %A, %H:%M", &tm_now) > 0)
    {
      char const* p = buf;
      while (*p == ' ') ++p;
      // Verify locale actually formatted Turkish (not English "December"/"Saturday")
      if (std::strstr(p, kEnFullMonths[mon]) == nullptr &&
          std::strstr(p, kEnFullWeekdays[wday]) == nullptr)
      {
        return p;
      }
    }
    return std::to_string(tm_now.tm_mday) + " " + kTrMonths[mon] + " " +
           kTrWeekdays[wday] + ", " + hm;
  }

  return std::string(kEnShortWeekdays[wday]) + " " + kEnShortMonths[mon] + " " +
         std::to_string(tm_now.tm_mday) + ", " + hm;
}

std::string FormatCalendarFullDate(std::tm const& tm_now)
{
  int mon = std::clamp(tm_now.tm_mon, 0, 11);
  int wday = std::clamp(tm_now.tm_wday, 0, 6);
  int year = tm_now.tm_year + 1900;
  if (IsTurkish())
  {
    return std::to_string(tm_now.tm_mday) + " " + kTrMonths[mon] + " " +
           std::to_string(year) + " " + kTrWeekdays[wday];
  }
  return std::string(kEnFullWeekdays[wday]) + ", " + std::to_string(tm_now.tm_mday) + " " +
         kEnFullMonths[mon] + " " + std::to_string(year);
}

std::string FormatCalendarMonthYear(std::tm const& tm_month)
{
  int mon = std::clamp(tm_month.tm_mon, 0, 11);
  int year = tm_month.tm_year + 1900;
  if (IsTurkish())
    return std::string(kTrMonths[mon]) + " " + std::to_string(year);
  return std::string(kEnFullMonths[mon]) + " " + std::to_string(year);
}

std::string FormatLockScreenTime(std::tm const& tm_now)
{
  int mon = std::clamp(tm_now.tm_mon, 0, 11);
  int wday = std::clamp(tm_now.tm_wday, 0, 6);
  char hm[16]{};
  std::snprintf(hm, sizeof(hm), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
  if (IsTurkish())
  {
    return std::to_string(tm_now.tm_mday) + " " + kTrMonths[mon] + " " +
           kTrShortWeekdays[wday] + "  " + hm;
  }
  return std::string(kEnShortWeekdays[wday]) + " " + kEnShortMonths[mon] + " " +
         std::to_string(tm_now.tm_mday) + "  " + hm;
}

} // namespace i18n
} // namespace unity
