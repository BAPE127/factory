// Save-file location, atomic file I/O and persisted settings. Pure std/SDL-free file code so it can be unit tested.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ff {

std::string saveDirectory();                                          // FF_SAVE_DIR if set, else the SDL pref path, else "."
bool writeFileAtomic(const std::string& path, const std::vector<uint8_t>& data);   // temp file + fsync + rename; the old file survives a failed write
bool readWholeFile(const std::string& path, std::vector<uint8_t>& out, size_t maxBytes = 64u << 20);
long fileMTime(const std::string& path);                              // seconds since epoch, 0 if missing

struct Settings {
  int volume = 7;      // 0..10 master volume
  int autosaveMin = 5; // 0 = off
};
bool loadSettings(const std::string& path, Settings& s);              // false: missing or unreadable (s keeps defaults)
bool saveSettings(const std::string& path, const Settings& s);

}  // namespace ff
