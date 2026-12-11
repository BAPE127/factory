// Phase 8 UI: the technology tree screen, the research HUD box and the completion banner.
#include "game/render.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ff {

namespace {
struct Layout { int col[64], row[64], ncol = 0, nrow[16] = {}; };
const Layout& layout() {
  static const Layout L = [] {
    Layout l; const auto& T = techs(); int depth[64] = {};
    for (int i = 0; i < (int)T.size(); i++) {
      int d = 0; for (int p : T[i].pre) if (p >= 0) d = std::max(d, depth[p] + 1);
      depth[i] = d; l.col[i] = d; l.row[i] = l.nrow[d]++; l.ncol = std::max(l.ncol, d + 1);
    }
    return l;
  }();
  return L;
}
constexpr int NW = 140, NH = 40, CX = 152, CY = 50;
}  // namespace

// D-pad navigation in the tree: left / right switch column (nearest row), up / down walk the column.
int researchMove(int sel, int ddx, int ddy) {
  const Layout& L = layout(); const int n = (int)techs().size();
  sel = std::clamp(sel, 0, n - 1);
  if (ddy) {
    int best = -1;
    for (int i = 0; i < n; i++) if (L.col[i] == L.col[sel] && (ddy > 0 ? L.row[i] > L.row[sel] : L.row[i] < L.row[sel]))
      if (best < 0 || (ddy > 0 ? L.row[i] < L.row[best] : L.row[i] > L.row[best])) best = i;
    return best < 0 ? sel : best;
  }
  if (ddx) {
    const int c = L.col[sel] + ddx; int best = -1;
    for (int i = 0; i < n; i++) if (L.col[i] == c && (best < 0 || std::abs(L.row[i] - L.row[sel]) < std::abs(L.row[best] - L.row[sel]))) best = i;
    return best < 0 ? sel : best;
  }
  return sel;
}

void Renderer::drawResearch(const World& w, const View& v) {
  const auto& T = techs(); const Layout& L = layout();
  const SDL_Color gold{255, 214, 96, 255}, white{232, 238, 246, 255}, dim{150, 168, 188, 255};
  fill(0, 0, SCREEN_W, SCREEN_H, SDL_Color{0, 0, 0, 150});
  const int px = 12, py = 12, pw = SCREEN_W - 24, ph = SCREEN_H - 24;
  const int CX = std::min(152, (pw - 40) / L.ncol), NW = CX - 12;   // columns shrink to fit deeper trees
  panel(px, py, pw, ph);
  text(px + 12, py + 10, "RESEARCH", 2, gold);
  char buf[160];
  std::snprintf(buf, sizeof buf, "%d / %d DONE", w.techsDone(), (int)T.size());
  text(px + pw - 12 - textW(buf, 2), py + 10, buf, 2, dim);
  const int gx = px + 20, gy = py + 44;
  auto nodeX = [&](int i) { return gx + L.col[i] * CX; };
  auto nodeY = [&](int i) { return gy + L.row[i] * CY; };
  // links first, so nodes cover their ends
  for (int i = 0; i < (int)T.size(); i++) for (int p : T[i].pre) if (p >= 0) {
    const int x0 = nodeX(p) + NW, y0 = nodeY(p) + NH / 2, x1 = nodeX(i), y1 = nodeY(i) + NH / 2, xm = x1 - (CX - NW) / 2;
    const SDL_Color c = w.techDone(p) ? SDL_Color{90, 200, 120, 255} : SDL_Color{70, 82, 100, 255};
    fill(x0, y0, xm - x0 + 1, 2, c); fill(xm, std::min(y0, y1), 2, std::abs(y1 - y0) + 2, c); fill(xm, y1, x1 - xm, 2, c);
  }
  for (int i = 0; i < (int)T.size(); i++) {
    const bool done = w.techDone(i), cur = w.curTech == i, avail = w.techAvailable(i), sel = v.techSel == i;
    const int x = nodeX(i), y = nodeY(i);
    fill(x, y, NW, NH, done ? SDL_Color{30, 62, 42, 255} : cur ? SDL_Color{66, 56, 24, 255} : avail ? SDL_Color{40, 50, 66, 255} : SDL_Color{22, 26, 34, 255});
    SDL_Color bc = done ? SDL_Color{90, 200, 120, 255} : cur ? gold : avail ? SDL_Color{150, 176, 210, 255} : SDL_Color{60, 70, 86, 255};
    SDL_SetRenderDrawColor(rd_, bc.r, bc.g, bc.b, 255); SDL_Rect r{x, y, NW, NH}; SDL_RenderDrawRect(rd_, &r);
    if (sel) { SDL_SetRenderDrawColor(rd_, 255, 255, 255, 255); SDL_Rect r2{x - 2, y - 2, NW + 4, NH + 4}; SDL_RenderDrawRect(rd_, &r2); }
    std::snprintf(buf, sizeof buf, "%.*s", std::max(6, (NW - 10) / 6), T[i].name);
    text(x + 5, y + 5, buf, 1, done ? SDL_Color{150, 230, 170, 255} : avail || cur ? white : SDL_Color{110, 122, 140, 255});
    for (int p = 0; p < NUM_PACKS; p++) if (T[i].packs[p]) {
      SDL_Rect d{x + 5 + p * 14, y + 17, 12, 12}; SDL_Texture* tx = art_.itemUI[packItem(p)];
      SDL_SetTextureAlphaMod(tx, (done || avail || cur) ? 255 : 110); SDL_RenderCopy(rd_, tx, nullptr, &d); SDL_SetTextureAlphaMod(tx, 255);
    }
    if (done) text(x + NW - 18, y + 20, "OK", 1, SDL_Color{150, 230, 170, 255});
    else { std::snprintf(buf, sizeof buf, "%d", T[i].units); text(x + NW - 5 - textW(buf, 1), y + 20, buf, 1, dim); }
    if (cur || (!done && w.techProgressOf(i) > 0)) { const float f = std::min(1.0f, w.techProgressOf(i) / T[i].units); fill(x + 1, y + NH - 4, NW - 2, 3, SDL_Color{20, 22, 28, 255}); fill(x + 1, y + NH - 4, (int)((NW - 2) * f), 3, gold); }
  }
  // detail panel
  const int sel = std::clamp(v.techSel, 0, (int)T.size() - 1); const Tech& t = T[sel];
  const int dy0 = py + ph - 150;
  fill(px + 10, dy0 - 6, pw - 20, 1, SDL_Color{70, 86, 110, 255});
  text(px + 14, dy0 + 2, t.name, 2, gold);
  const bool done = w.techDone(sel), avail = w.techAvailable(sel);
  const char* st = done ? "RESEARCHED" : w.curTech == sel ? "IN PROGRESS" : avail ? "AVAILABLE - PRESS A TO START" : "LOCKED - NEEDS PREREQUISITES";
  text(px + pw - 14 - textW(st, 2), dy0 + 2, st, 2, done ? SDL_Color{150, 230, 170, 255} : avail || w.curTech == sel ? white : SDL_Color{230, 110, 90, 255});
  text(px + 14, dy0 + 24, t.desc, 1, white);
  std::snprintf(buf, sizeof buf, "%d UNITS X %.0f S", t.units, t.sec); text(px + 14, dy0 + 40, buf, 1, dim);
  int ix = px + 14 + textW(buf, 1) + 20;
  for (int p = 0; p < NUM_PACKS; p++) if (t.packs[p]) {
    SDL_Rect d{ix, dy0 + 36, 16, 16}; SDL_RenderCopy(rd_, art_.itemUI[packItem(p)], nullptr, &d);
    std::snprintf(buf, sizeof buf, "X%d", t.units); text(ix + 20, dy0 + 40, buf, 1, white); ix += 20 + textW(buf, 1) + 12;
  }
  int ty = dy0 + 60;
  text(px + 14, ty, "REQUIRES", 1, dim); ix = px + 14 + 70;
  bool any = false;
  for (int p : t.pre) if (p >= 0) { any = true; text(ix, ty, T[p].name, 1, w.techDone(p) ? SDL_Color{150, 230, 170, 255} : SDL_Color{230, 110, 90, 255}); ix += textW(T[p].name, 1) + 16; }
  if (!any) text(ix, ty, "NOTHING", 1, dim);
  ty += 14; text(px + 14, ty, "UNLOCKS", 1, dim); ix = px + 14 + 70; any = false;
  for (const char* n : t.unlock) if (n) { any = true; std::snprintf(buf, sizeof buf, "%s", n); text(ix, ty, buf, 1, white); ix += textW(buf, 1) + 12; if (ix > px + pw - 200) { ix = px + 14 + 70; ty += 12; } }
  if (t.bonus == TB_TURRET_DMG) { any = true; std::snprintf(buf, sizeof buf, "+%d%% TURRET AND PISTOL DAMAGE", (int)std::lround(t.bonusV * 100)); text(ix, ty, buf, 1, SDL_Color{240, 190, 90, 255}); }
  if (!any) text(ix, ty, "-", 1, dim);
  int labs = 0, powered = 0;
  for (auto& e : w.entities()) if (e.alive && e.kind == E_LAB) { labs++; if (e.sat > 0) powered++; }
  std::snprintf(buf, sizeof buf, "LABS %d  POWERED %d", labs, powered); text(px + 14, py + ph - 24, buf, 1, labs ? dim : SDL_Color{230, 110, 90, 255});
  const char* hint = "DPAD / ARROWS SELECT   A START   B / G CLOSE";
  text(px + pw - 14 - textW(hint, 1), py + ph - 24, hint, 1, dim);
}

void Renderer::drawResearchHud(const World& w) {
  if (!w.researchOn) return;
  const auto& T = techs();
  const SDL_Color gold{255, 214, 96, 255}, dim{150, 168, 188, 255};
  const int x = 12, y = 118, pw = 250;
  if (w.curTech >= 0) {
    panel(x, y, pw, 40);
    char buf[64]; std::snprintf(buf, sizeof buf, "%.24s", T[w.curTech].name); text(x + 8, y + 7, buf, 1, gold);
    const float f = std::min(1.0f, w.techProgress / T[w.curTech].units);
    std::snprintf(buf, sizeof buf, "%d%%", (int)(f * 100)); text(x + pw - 8 - textW(buf, 1), y + 7, buf, 1, dim);
    fill(x + 8, y + 22, pw - 16, 8, SDL_Color{20, 24, 32, 255}); fill(x + 8, y + 22, (int)((pw - 16) * f), 8, SDL_Color{110, 220, 200, 255});
  } else if (((int)(time_ * 1.5)) % 2 == 0) { panel(x, y, pw, 26); text(x + 8, y + 9, "NO RESEARCH - PRESS G", 1, dim); }
  if (w.lastTechDone >= 0 && w.tick() - w.lastTechTick < 420) {   // completion banner
    const int a = (int)std::min<uint64_t>(255, (420 - (w.tick() - w.lastTechTick)) * 4);
    char buf[96]; std::snprintf(buf, sizeof buf, "RESEARCH COMPLETE: %s", T[w.lastTechDone].name);
    const int tw = textW(buf, 2) + 28, bx = SCREEN_W / 2 - tw / 2;
    fill(bx, 84, tw, 30, SDL_Color{16, 40, 30, (Uint8)(a * 0.9f)}); fill(bx, 84, tw, 2, SDL_Color{110, 230, 150, (Uint8)a});
    text(bx + 14, 92, buf, 2, SDL_Color{150, 240, 180, (Uint8)a});
  }
}

}  // namespace ff
