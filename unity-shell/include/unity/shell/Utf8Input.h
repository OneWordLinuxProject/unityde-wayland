#pragma once

#include <glib.h>
#include <string>
#include <xkbcommon/xkbcommon.h>

namespace unity
{
namespace shell
{

inline std::string KeysymToUtf8(std::uint32_t keysym)
{
  char buf[32]{};
  int n = xkb_keysym_to_utf8(keysym, buf, sizeof(buf));
  if (n <= 1)
    return "";
  // xkb_keysym_to_utf8 includes trailing '\0' in byte count n; skip ASCII control chars
  std::string out(buf, static_cast<std::size_t>(n - 1));
  if (out.size() == 1)
  {
    unsigned char ch = static_cast<unsigned char>(out[0]);
    if (ch < 0x20 || ch == 0x7f)
      return "";
  }
  return out;
}

inline void PopBackUtf8(std::string& s)
{
  while (!s.empty())
  {
    unsigned char c = static_cast<unsigned char>(s.back());
    s.pop_back();
    // Stop once we have removed the leading byte of the last UTF-8 sequence
    if ((c & 0xC0u) != 0x80u)
      break;
  }
}

inline std::string Utf8CaseFold(std::string const& s)
{
  if (s.empty())
    return "";
  gchar* folded = g_utf8_casefold(s.c_str(), static_cast<gssize>(s.size()));
  if (!folded)
    return s;
  std::string out(folded);
  g_free(folded);
  return out;
}

} // namespace shell
} // namespace unity
