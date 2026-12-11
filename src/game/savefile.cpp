#include "game/savefile.h"
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

namespace ff {

std::string saveDirectory() {
  std::string dir;
  if (const char* e = std::getenv("FF_SAVE_DIR"); e && *e) dir = e;
  else if (char* p = SDL_GetPrefPath("factoryfrontier", "FactoryFrontier")) { dir = p; SDL_free(p); }
  else dir = ".";
  while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
  ::mkdir(dir.c_str(), 0755);   // fine if it already exists
  return dir;
}

bool writeFileAtomic(const std::string& path, const std::vector<uint8_t>& data) {
  const std::string tmp = path + ".tmp";
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return false;
  bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
  ok = std::fflush(f) == 0 && ok;
  if (ok) ::fsync(fileno(f));
  ok = std::fclose(f) == 0 && ok;
  if (!ok || std::rename(tmp.c_str(), path.c_str()) != 0) { std::remove(tmp.c_str()); return false; }
  return true;
}

bool readWholeFile(const std::string& path, std::vector<uint8_t>& out, size_t maxBytes) {
  out.clear();
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  uint8_t buf[1 << 15]; size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
    if (out.size() + n > maxBytes) { std::fclose(f); out.clear(); return false; }
    out.insert(out.end(), buf, buf + n);
  }
  const bool err = std::ferror(f) != 0;
  std::fclose(f);
  if (err) out.clear();
  return !err;
}

long fileMTime(const std::string& path) {
  struct stat st;
  return ::stat(path.c_str(), &st) == 0 ? (long)st.st_mtime : 0;
}

bool loadSettings(const std::string& path, Settings& s) {
  FILE* f = std::fopen(path.c_str(), "r");
  if (!f) return false;
  char line[128]; int v;
  while (std::fgets(line, sizeof line, f)) {
    if (std::sscanf(line, "volume=%d", &v) == 1) s.volume = std::clamp(v, 0, 10);
    else if (std::sscanf(line, "autosave=%d", &v) == 1) s.autosaveMin = std::clamp(v, 0, 60);
  }
  std::fclose(f);
  return true;
}

bool saveSettings(const std::string& path, const Settings& s) {
  char buf[96]; const int n = std::snprintf(buf, sizeof buf, "volume=%d\nautosave=%d\n", s.volume, s.autosaveMin);
  return writeFileAtomic(path, std::vector<uint8_t>(buf, buf + n));
}

}  // namespace ff
