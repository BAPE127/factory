// Drawing for pipes, pumps, tanks, boilers, engines, pumpjacks, refineries and chemical plants.
// All geometry is drawn with filled rectangles in a "native" frame (32 px per tile, machine facing east) that is
// rotated by the machine's direction and scaled to the footprint, so there are no extra textures.
#include "game/render.h"
#include <algorithm>
#include <cmath>

namespace ff {

static SDL_Color col(int r, int g, int b, int a = 255) { return SDL_Color{(Uint8)r, (Uint8)g, (Uint8)b, (Uint8)a}; }
static SDL_Color fluidCol(FluidId f, int a = 255) { uint32_t c = fluidInfo(f).rgb; return col((c >> 16) & 255, (c >> 8) & 255, c & 255, a); }

// Port stubs: a short collar on the footprint edge at every active port, tinted by the fluid inside and by how full it is.
void Renderer::drawFluidPorts(const World& w, const Entity& e, int ox, int oy, float alpha, bool ghost, float S) {
  const int n = footprint(e.kind).w;
  const float sk = S / n;                       // screen px per native px: the footprint is n tiles of 32 native px
  World::PortPos pp[8];
  const int np = w.portsOf(e, pp);
  for (int i = 0; i < np; i++) {
    const int cap = w.fluidCap(e, pp[i].box);
    if (cap <= 0 && !ghost) continue;
    const int vx = pp[i].ox - pp[i].ix, vy = pp[i].oy - pp[i].iy;
    float cx = ((pp[i].ix - e.x) * 32 + 16 + vx * 16) * sk, cy = ((pp[i].iy - e.y) * 32 + 16 + vy * 16) * sk;
    float lw = (vx ? 8 : 14) * sk, lh = (vy ? 8 : 14) * sk;
    SDL_Color base = col(104, 112, 128, (int)(255 * alpha));
    fill(ox + (int)(cx - lw / 2), oy + (int)(cy - lh / 2), std::max(2, (int)lw), std::max(2, (int)lh), base);
    const Entity& ee = e;
    if (cap > 0 && ee.fl[pp[i].box] > 0 && !ghost) {
      float f = std::min(1.0f, ee.fl[pp[i].box] / (float)cap);
      fill(ox + (int)(cx - lw / 2) + 1, oy + (int)(cy - lh / 2) + 1, std::max(1, (int)lw - 2), std::max(1, (int)lh - 2), fluidCol((FluidId)ee.ft[pp[i].box], 90 + (int)(165 * f)));
    }
  }
}

void Renderer::drawFluidEntity(const World& w, const Entity& e, int ox, int oy, float alpha, bool ghost, float S) {
  const int n = footprint(e.kind).w;
  const float sk = S / n;                       // native px -> screen px
  const int N = 32 * n;                         // native frame size
  const int a = (int)(alpha * 255);
  const double t = w.tick() / (double)TICKS_PER_SEC;
  // rectangle in the east-facing native frame, rotated by e.dir (clockwise quarter turns)
  auto R = [&](int lx, int ly, int lw, int lh, SDL_Color c) {
    int x = lx, y = ly, ww = lw, hh = lh;
    for (int i = 0; i < e.dir; i++) { int nx = N - (y + hh), ny = x; int nw = hh, nh = ww; x = nx; y = ny; ww = nw; hh = nh; }
    c.a = (Uint8)(c.a * alpha);
    fill(ox + (int)(x * sk), oy + (int)(y * sk), std::max(1, (int)(ww * sk + 0.99f)), std::max(1, (int)(hh * sk + 0.99f)), c);
  };
  auto P = [&](float lx, float ly, int& sx, int& sy) {   // point in the rotated frame
    for (int i = 0; i < e.dir; i++) { float nx = N - ly, ny = lx; lx = nx; ly = ny; }
    sx = ox + (int)(lx * sk); sy = oy + (int)(ly * sk);
  };
  auto bevel = [&](int x, int y, int ww, int hh, SDL_Color base, SDL_Color hi, SDL_Color lo) {
    R(x, y, ww, hh, base); R(x, y, ww, 2, hi); R(x, y, 2, hh, hi); R(x, y + hh - 2, ww, 2, lo); R(x + ww - 2, y, 2, hh, lo);
  };
  const SDL_Color steel = col(120, 130, 146), steelHi = col(184, 194, 210), steelLo = col(62, 70, 86), dark = col(30, 34, 44);
  auto fluidFill = [&](int box) { return e.fl[box] > 0 ? std::min(1.0f, e.fl[box] / (float)std::max(1, w.fluidCap(e, box))) : 0.0f; };
  auto led = [&](int lx, int ly) {
    SDL_Color c = e.working ? col(90, 235, 120) : (e.status == MS_NO_POWER || e.status == MS_NO_FUEL || e.status == MS_NO_ORE) ? col(230, 70, 60) : col(240, 190, 60);
    if (!ghost) R(lx, ly, 6, 4, c);
  };

  switch (e.kind) {
    case E_PIPE: case E_PIPE_UG: {
      uint8_t m = w.pipeMask(e);
      if (e.kind == E_PIPE_UG) m = (uint8_t)(1u << e.dir);            // an underground pipe shows only its open end
      const int dxs[4] = {1, 0, -1, 0}, dys[4] = {0, 1, 0, -1};
      auto piece = [&](int px, int py, int pw, int ph, SDL_Color c) { fill(ox + (int)(px * sk), oy + (int)(py * sk), std::max(1, (int)(pw * sk + 0.99f)), std::max(1, (int)(ph * sk + 0.99f)), c); };
      SDL_Color lo = steelLo, base = steel, hi = steelHi; lo.a = base.a = hi.a = (Uint8)a;
      const float f = e.fl[0] > 0 ? std::min(1.0f, e.fl[0] / (float)std::max(1, w.fluidCap(e, 0))) : 0.f;
      SDL_Color fc = e.ft[0] ? fluidCol((FluidId)e.ft[0], (int)((70 + 185 * f) * alpha)) : col(0, 0, 0, 0);
      for (int pass = 0; pass < 3; pass++) {
        const int inset = pass == 0 ? 0 : pass == 1 ? 2 : 5;   // outline, body, fluid core
        SDL_Color c = pass == 0 ? lo : pass == 1 ? base : fc;
        if (pass == 2 && !e.ft[0]) break;
        const int lo0 = 9 + inset, w0 = 14 - 2 * inset;
        if (e.kind == E_PIPE_UG) { if (pass < 2) piece(5 + inset, 5 + inset, 22 - 2 * inset, 22 - 2 * inset, pass == 0 ? dark : col(86, 94, 110, a)); }
        piece(lo0, lo0, w0, w0, c);
        for (int d = 0; d < 4; d++) if (m & (1u << d)) {
          if (d == 0) piece(16, lo0, 16, w0, c); else if (d == 2) piece(0, lo0, 16, w0, c);
          else if (d == 1) piece(lo0, 16, w0, 16, c); else piece(lo0, 0, w0, 16, c);
        }
        (void)dxs; (void)dys;
      }
      piece(11, 10, 3, 2, hi);   // glint
      if (e.kind == E_PIPE_UG) { int ex = e.dir == D_E ? 22 : e.dir == D_W ? 4 : 12, ey = e.dir == D_S ? 22 : e.dir == D_N ? 4 : 12; piece(ex, ey, 6, 6, col(200, 210, 224, a)); }
    } break;
    case E_OFFSHORE_PUMP: {
      bevel(5, 5, 20, 22, steel, steelHi, steelLo);
      R(0, 9, 6, 14, col(40, 90, 170));                                  // intake on the water side (west)
      R(22, 12, 10, 8, fluidCol(F_WATER));                               // outlet
      if (!ghost) { int rp = (int)(t * 14) % 8; R(2, 11 + rp % 4 * 2, 2, 2, col(220, 240, 255)); }
      R(10, 11, 8, 10, e.working ? col(90, 235, 120) : col(60, 70, 90));
    } break;
    case E_TANK: {
      R(4, 6, 88, 86, dark);
      bevel(6, 6, 84, 84, steel, steelHi, steelLo);
      R(10, 38, 76, 3, steelLo); R(10, 62, 76, 3, steelLo);              // bands
      R(34, 12, 28, 72, dark);                                           // level window
      const float f = fluidFill(0);
      if (e.ft[0] && f > 0) { int hgt = (int)(68 * f); R(36, 14 + 68 - hgt, 24, hgt, fluidCol((FluidId)e.ft[0])); R(36, 14 + 68 - hgt, 24, 2, col(255, 255, 255, 110)); }
      for (int i = 1; i < 4; i++) R(60, 14 + i * 17, 6, 1, steelHi);
    } break;
    case E_PUMPJACK: {
      R(2, 56, 92, 36, col(64, 56, 48)); R(2, 56, 92, 2, col(120, 108, 92));   // skid
      R(70, 50, 12, 14, steelLo); R(72, 48, 8, 4, steelHi);                    // well head
      R(80, 54, 16, 6, steel);                                                 // flowline to the east port
      int px, py, qx, qy;
      P(30, 62, px, py); P(48, 22, qx, qy);
      SDL_SetRenderDrawColor(rd_, 150, 160, 176, (Uint8)a);
      for (int o = -1; o <= 1; o++) { SDL_RenderDrawLine(rd_, px + o, py, qx + o, qy); }
      P(66, 62, px, py); for (int o = -1; o <= 1; o++) SDL_RenderDrawLine(rd_, px + o, py, qx + o, qy);
      const float ang = e.working ? (float)std::sin(t * 2.4) * 0.30f : 0.10f;
      int bx0, by0, bx1, by1;
      P(48 - 40 * std::cos(ang), 22 - 40 * std::sin(ang), bx0, by0); P(48 + 36 * std::cos(ang), 22 + 36 * std::sin(ang), bx1, by1);
      SDL_SetRenderDrawColor(rd_, 230, 150, 40, (Uint8)a);
      for (int o = -2; o <= 2; o++) SDL_RenderDrawLine(rd_, bx0, by0 + o, bx1, by1 + o);
      fill(bx0 - 3, by0 - 3, 7, 9, col(240, 200, 70, a));                       // horse head
      fill(bx1 - 4, by1 - 2, 9, 9, col(70, 76, 90, a));                          // counterweight
      fill(qx - 2, qy - 2, 5, 5, col(255, 240, 160, a));
      R(8, 80, 6, 4, e.working ? col(90, 235, 120) : e.status == MS_NO_ORE ? col(230, 70, 60) : col(240, 190, 60));
    } break;
    case E_BOILER: {
      R(2, 6, 60, 54, dark); bevel(4, 8, 56, 50, col(110, 70, 60), col(168, 116, 98), col(58, 34, 30));
      R(10, 8, 3, 50, col(70, 44, 38)); R(26, 8, 3, 50, col(70, 44, 38)); R(42, 8, 3, 50, col(70, 44, 38));
      R(44, 0, 10, 10, steelLo); R(45, 0, 8, 3, steelHi);                      // flue
      R(10, 44, 22, 12, dark);                                                  // fire door
      if (e.working && !ghost) { int fl = 150 + (int)(90 * std::sin(t * 13)); R(12, 46, 18, 8, col(255, 150 + fl / 8, 40, fl)); }
      R(4, 28, 56, 4, steelLo);
      led(50, 50);
    } break;
    case E_STEAM_ENGINE: {
      R(0, 30, 96, 36, steelLo); bevel(4, 32, 88, 32, col(150, 96, 56), col(214, 150, 96), col(84, 52, 30));
      R(62, 36, 28, 24, steel); R(64, 38, 24, 4, steelHi);                      // cylinder block
      R(0, 44, 8, 8, steelHi); R(88, 44, 8, 8, steelHi);                        // steam collars
      const float ang = e.working ? (float)(t * 9) : 0.f;
      int cx, cy; P(34, 48, cx, cy);
      fill(cx - (int)(18 * sk), cy - (int)(18 * sk), (int)(36 * sk), (int)(36 * sk), col(36, 40, 50, a));
      fill(cx - (int)(15 * sk), cy - (int)(15 * sk), (int)(30 * sk), (int)(30 * sk), col(104, 112, 128, a));
      SDL_SetRenderDrawColor(rd_, 220, 226, 236, (Uint8)a);
      for (int s = 0; s < 3; s++) { float th = ang + s * 1.0472f; int dxp = (int)(std::cos(th) * 14 * sk), dyp = (int)(std::sin(th) * 14 * sk); SDL_RenderDrawLine(rd_, cx - dxp, cy - dyp, cx + dxp, cy + dyp); }
      fill(cx - 3, cy - 3, 6, 6, col(230, 190, 70, a));
      if (e.working && !ghost) { int px = 66 + (int)(std::sin(ang) * 6); R(px, 42, 8, 12, col(210, 216, 226)); }
      led(8, 56);
    } break;
    case E_REFINERY: {
      R(2, 70, 92, 22, steelLo); bevel(4, 72, 88, 18, steel, steelHi, steelLo);   // base manifold
      const int tw[3] = {22, 24, 20}, tx[3] = {8, 36, 68}, ty[3] = {18, 6, 26};
      for (int i = 0; i < 3; i++) {
        bevel(tx[i], ty[i], tw[i], 70 - ty[i], col(176, 184, 198), col(228, 234, 244), col(100, 108, 126));
        for (int b = 0; b < 3; b++) R(tx[i], ty[i] + 12 + b * 16, tw[i], 3, col(120, 128, 146));
      }
      R(46, 0, 4, 8, steelLo);
      if (e.working && !ghost) { int fl = 170 + (int)(80 * std::sin(t * 12)); R(45, -2, 6, 6, col(255, 170, 50, fl)); }
      for (int i = 0; i < 3 && !ghost; i++) if (e.recipe && w.fluidCap(e, 2 + i) > 0 && e.ft[2 + i]) R(tx[i] + 4, 62, tw[i] - 8, 6, fluidCol((FluidId)e.ft[2 + i]));
      led(4, 62);
    } break;
    case E_CHEM_PLANT: {
      R(4, 8, 88, 82, dark); bevel(6, 10, 84, 78, col(56, 116, 112), col(110, 176, 168), col(28, 66, 64));
      R(14, 16, 30, 40, dark); R(52, 16, 30, 40, dark);                                  // vessel windows
      for (int v = 0; v < 2; v++) {
        int box = v == 0 ? 0 : 2; float f = (e.recipe && w.fluidCap(e, box) > 0) ? fluidFill(box) : 0.f;
        if (e.ft[box] && f > 0) { int hgt = (int)(36 * f); R(16 + v * 38, 18 + 36 - hgt, 26, hgt, fluidCol((FluidId)e.ft[box])); }
        if (e.working && !ghost) { int sw = (int)(t * 20) % 24; R(18 + v * 38 + sw, 24, 2, 28, col(255, 255, 255, 120)); }
      }
      R(20, 62, 56, 6, steelLo); R(20, 72, 56, 6, steelLo);
      if (e.recipe) { SDL_Rect d{ox + (int)(36 * sk), oy + (int)(60 * sk), (int)(24 * sk), (int)(24 * sk)}; int it = e.recipe->nOut ? e.recipe->out[0].item : I_NONE; if (it && !ghost) SDL_RenderCopy(rd_, art_.itemUI[it], nullptr, &d); }
      led(10, 80);
    } break;
    default: break;
  }
  if (e.kind != E_PIPE && e.kind != E_PIPE_UG) drawFluidPorts(w, e, ox, oy, alpha, ghost, S);
}

}  // namespace ff
