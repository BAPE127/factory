// Phase 9 UI: the launch countdown banner and the victory screen.
#include "game/render.h"
#include <algorithm>
#include <cstdio>

namespace ff {

void Renderer::drawLaunchHud(const World& w) {
  const Entity* s = nullptr;
  for (auto& e : w.entities()) if (e.alive && e.kind == E_SILO && e.siloState) { s = &e; break; }
  if (!s) return;
  char buf[64];
  if (s->siloState == 1) std::snprintf(buf, sizeof buf, "LAUNCH IN %d", (LAUNCH_COUNTDOWN_TICKS - (int)s->siloTimer) / 60 + 1);
  else std::snprintf(buf, sizeof buf, "LIFTOFF");
  const bool ok = s->working;
  const int tw = textW(buf, 3) + 40, bx = SCREEN_W / 2 - tw / 2;
  fill(bx, 46, tw, 40, SDL_Color{30, 14, 10, 210}); fill(bx, 46, tw, 3, ok ? SDL_Color{255, 170, 60, 255} : SDL_Color{230, 70, 60, 255});
  text(bx + 20, 58, buf, 3, ok ? SDL_Color{255, 214, 120, 255} : SDL_Color{230, 90, 80, 255});
  if (!ok) { const char* m = "NO POWER - SEQUENCE HELD"; text(SCREEN_W / 2 - textW(m, 2) / 2, 92, m, 2, SDL_Color{230, 90, 80, 255}); }
}

void Renderer::drawVictory(const World& w, const View&) {
  const SDL_Color gold{255, 214, 96, 255}, white{232, 238, 246, 255}, dim{150, 168, 188, 255};
  fill(0, 0, SCREEN_W, SCREEN_H, SDL_Color{0, 4, 14, 215});
  for (int i = 0; i < 90; i++) { const int sx = (i * 977 + 131) % SCREEN_W, sy = (i * 541 + 77) % SCREEN_H, a = 90 + (int)(120 * (0.5 + 0.5 * std::sin(time_ * 2 + i))); fill(sx, sy, i % 7 == 0 ? 2 : 1, i % 7 == 0 ? 2 : 1, SDL_Color{255, 255, 255, (Uint8)a}); }
  const int pw = 640, ph = 420, px = SCREEN_W / 2 - pw / 2, py = SCREEN_H / 2 - ph / 2;
  panel(px, py, pw, ph);
  const char* t1 = "LAUNCH SUCCESSFUL"; text(SCREEN_W / 2 - textW(t1, 4) / 2, py + 22, t1, 4, gold);
  const char* t2 = "THE SATELLITE REACHED ORBIT. YOU HAVE LEFT THE ISLAND."; text(SCREEN_W / 2 - textW(t2, 1) / 2, py + 66, t2, 1, white);
  char buf[96]; int y = py + 100;
  auto row = [&](const char* k, const char* v) { text(px + 60, y, k, 2, dim); text(px + pw - 60 - textW(v, 2), y, v, 2, white); y += 28; };
  const uint64_t s = w.winTick / TICKS_PER_SEC;
  std::snprintf(buf, sizeof buf, "%d:%02d:%02d", (int)(s / 3600), (int)(s / 60 % 60), (int)(s % 60)); row("TIME TO LAUNCH", buf);
  std::snprintf(buf, sizeof buf, "%d / %d", w.techsDone(), (int)techs().size()); row("TECHNOLOGIES RESEARCHED", buf);
  std::snprintf(buf, sizeof buf, "%d", w.rocketsLaunched); row("ROCKETS LAUNCHED", buf);
  unsigned long long made = 0; for (int i = 1; i < I_COUNT; i++) made += w.produced[i];
  std::snprintf(buf, sizeof buf, "%llu", made); row("ITEMS PRODUCED", buf);
  int machines = 0; for (auto& e : w.entities()) if (e.alive) machines++;
  std::snprintf(buf, sizeof buf, "%d", machines); row("STRUCTURES STANDING", buf);
  std::snprintf(buf, sizeof buf, "%llu", (unsigned long long)w.kills); row("CRAWLERS KILLED", buf);
  std::snprintf(buf, sizeof buf, "%llu", (unsigned long long)w.structuresLost); row("STRUCTURES LOST", buf);
  std::snprintf(buf, sizeof buf, "%d", w.player.deaths); row("TIMES KILLED", buf);
  const char* h = "A / B   KEEP PLAYING"; text(SCREEN_W / 2 - textW(h, 2) / 2, py + ph - 36, h, 2, gold);
}

}  // namespace ff
