// Title screen and pause menu overlay.
#include "game/render.h"
#include <cmath>

namespace ff {

void Renderer::menu(const char* heading, const std::vector<MenuRow>& rows, int sel, const std::string& status, bool big) {
  const SDL_Color gold{255, 214, 96, 255}, white{232, 238, 246, 255}, dim{120, 134, 152, 255}, hi{255, 240, 180, 255};
  fill(0, 0, SCREEN_W, SCREEN_H, SDL_Color{4, 8, 16, (Uint8)(big ? 120 : 175)});
  int y;
  if (big) {   // logo: big title with a gear-ish accent bar
    const char* a = "FACTORY"; const char* b = "FRONTIER";
    text(SCREEN_W / 2 - textW(a, 10) / 2, 70, a, 10, gold);
    text(SCREEN_W / 2 - textW(b, 8) / 2, 70 + 90, b, 8, white);
    for (int i = 0; i < 24; i++) fill(SCREEN_W / 2 - 240 + i * 20, 70 + 90 + 74, 12, 6, (i + (int)(time_ * 6)) % 4 == 0 ? gold : SDL_Color{70, 80, 96, 255});
    y = 330;
  } else y = SCREEN_H / 2 - (int)rows.size() * 18 - 20;
  const int pw = 520, ph = (int)rows.size() * 40 + 64, px = SCREEN_W / 2 - pw / 2;
  panel(px, y - 20, pw, ph);
  if (heading && *heading) text(SCREEN_W / 2 - textW(heading, 3) / 2, y - 10, heading, 3, gold);
  y += heading && *heading ? 34 : 6;
  for (size_t i = 0; i < rows.size(); i++, y += 40) {
    const bool on = (int)i == sel;
    if (on) { fill(px + 14, y - 6, pw - 28, 34, SDL_Color{70, 92, 128, 200}); text(px + 22, y, ">", 3, hi); }
    const SDL_Color c = !rows[i].enabled ? dim : on ? hi : white;
    text(px + 56, y, rows[i].label.c_str(), 3, c);
    if (!rows[i].value.empty()) text(px + pw - 28 - textW(rows[i].value.c_str(), 3), y, rows[i].value.c_str(), 3, c);
  }
  if (!status.empty()) text(SCREEN_W / 2 - textW(status.c_str(), 2) / 2, SCREEN_H - 110, status.c_str(), 2, gold);
  const char* h = "UP/DOWN  MOVE     A / ENTER  SELECT     LEFT/RIGHT  ADJUST     B / ESC  BACK";
  text(SCREEN_W / 2 - textW(h, 1) / 2 , SCREEN_H - 46, h, 1, dim);
}

void Renderer::versionTag(const char* v) { const SDL_Color dim{120, 134, 152, 255}; text(SCREEN_W - 16 - textW(v, 1), SCREEN_H - 20, v, 1, dim); }

}  // namespace ff
