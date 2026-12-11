#include "game/render.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ff {

const Hotbar kHotbar[] = {
  {E_BURNER_DRILL}, {E_BELT}, {E_INSERTER}, {E_FURNACE}, {E_CHEST}, {E_ASSEMBLER},
  {E_FAST_BELT}, {E_EXPRESS_BELT}, {E_UNDERGROUND}, {E_SPLITTER},
  {E_LONG_INSERTER}, {E_FAST_INSERTER}, {E_FILTER_INSERTER},
  {E_POLE}, {E_GENERATOR}, {E_SOLAR}, {E_ACCUMULATOR},
  {E_MEDIUM_POLE}, {E_ELECTRIC_DRILL}, {E_ELECTRIC_FURNACE},
  {E_PIPE}, {E_PIPE_UG}, {E_OFFSHORE_PUMP}, {E_TANK}, {E_PUMPJACK}, {E_BOILER}, {E_STEAM_ENGINE}, {E_REFINERY}, {E_CHEM_PLANT},
  {E_RAIL}, {E_TRAIN_STOP}, {E_LOCOMOTIVE}, {E_CARGO_WAGON},
  {E_GUN_TURRET}, {E_WALL}, {E_ARTILLERY},
  {E_LAB}, {E_BEACON}, {E_SILO},
};
const int kHotbarCount = 39;
const int kHotbarPage = 10;

static const char* kDirName[4] = {"EAST", "SOUTH", "WEST", "NORTH"};
static const int CH = 16;  // tiles per chunk side

static uint32_t hashTile(int x, int y) {
  uint32_t h = (uint32_t)x * 0x9E3779B1u ^ (uint32_t)y * 0x85EBCA77u;
  h ^= h >> 15; h *= 0x2c1b3c6dU; h ^= h >> 12; return h;
}
static int groundPriority(int g) {
  switch (g) { case G_SAND: return 1; case G_DIRT: return 2; case G_GRASS: return 3; case G_DARK_GRASS: return 4; case G_ROCK: return 5; default: return 0; }
}
static float dirAngle(Dir d) { return d == D_E ? 90.f : d == D_S ? 180.f : d == D_W ? 270.f : 0.f; }  // 0 = north, clockwise

Renderer::Renderer(SDL_Renderer* rd) : rd_(rd) {
  art_.build(rd);
  parts_.reserve(512);
  mini_ = SDL_CreateTexture(rd, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 256, 256);
  miniPx_.assign(256 * 256, 0);
  big_ = SDL_CreateTexture(rd, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 256, 256); bigPx_.assign(256 * 256, 0);
}
Renderer::~Renderer() {
  for (auto& kv : chunks_) if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
  if (mini_) SDL_DestroyTexture(mini_);
  if (big_) SDL_DestroyTexture(big_);
  art_.destroy();
}

void Renderer::blit(SDL_Texture* t, int x, int y, double angle, SDL_RendererFlip f) {
  SDL_Rect d{x, y, texW(t), texH(t)};
  if (angle == 0 && f == SDL_FLIP_NONE) SDL_RenderCopy(rd_, t, nullptr, &d);
  else SDL_RenderCopyEx(rd_, t, nullptr, &d, angle, nullptr, f);
}
void Renderer::fill(int x, int y, int w, int h, SDL_Color c) {
  SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(rd_, c.r, c.g, c.b, c.a);
  SDL_Rect r{x, y, w, h}; SDL_RenderFillRect(rd_, &r);
}
int Renderer::textW(const char* s, int scale) const { return (int)std::strlen(s) * 6 * scale; }
void Renderer::text(int x, int y, const char* s, int scale, SDL_Color c, bool shadow) {
  for (int pass = shadow ? 0 : 1; pass < 2; pass++) {
    if (pass == 0) SDL_SetTextureColorMod(art_.font, 8, 10, 14); else SDL_SetTextureColorMod(art_.font, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(art_.font, c.a);
    int cx = x + (pass == 0 ? scale : 0), cy = y + (pass == 0 ? scale : 0);
    for (const char* p = s; *p; p++) {
      int idx = std::toupper((unsigned char)*p) - 32;
      if (idx < 0 || idx > 63) idx = '?' - 32;
      SDL_Rect src{(idx % 16) * 6, (idx / 16) * 8, 5, 7}, dst{cx, cy, 5 * scale, 7 * scale};
      SDL_RenderCopy(rd_, art_.font, &src, &dst);
      cx += 6 * scale;
    }
  }
}
void Renderer::panel(int x, int y, int w, int h) {
  fill(x + 1, y + 1, w, h, SDL_Color{0, 0, 0, 90});
  fill(x, y, w, h, SDL_Color{16, 20, 28, 222});
  fill(x, y, w, 1, SDL_Color{110, 132, 154, 255}); fill(x, y, 1, h, SDL_Color{110, 132, 154, 255});
  fill(x, y + h - 1, w, 1, SDL_Color{46, 58, 72, 255}); fill(x + w - 1, y, 1, h, SDL_Color{46, 58, 72, 255});
  fill(x + 2, y + 2, w - 4, 1, SDL_Color{40, 52, 68, 255});
}

// ----------------------------------------------------------------------------- terrain
void Renderer::bakeChunk(const World& w, int cx, int cy, Chunk& c) {
  c.tex = SDL_CreateTexture(rd_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, CH * TILE_PX, CH * TILE_PX);
  SDL_SetTextureBlendMode(c.tex, SDL_BLENDMODE_BLEND);
  SDL_SetRenderTarget(rd_, c.tex);
  SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_NONE);
  SDL_SetRenderDrawColor(rd_, 0, 0, 0, 0);
  SDL_RenderClear(rd_);
  static const int dxs[4] = {0, 1, 0, -1}, dys[4] = {-1, 0, 1, 0};  // N E S W; strip angle = side * 90
  for (int ty = 0; ty < CH; ty++)
    for (int tx = 0; tx < CH; tx++) {
      int x = cx * CH + tx, y = cy * CH + ty;
      if (!w.inBounds(x, y)) continue;
      const Tile& t = w.tile(x, y);
      if (t.ground == G_WATER) continue;
      SDL_Rect d{tx * TILE_PX, ty * TILE_PX, TILE_PX, TILE_PX};
      SDL_RenderCopy(rd_, art_.ground[t.ground][hashTile(x, y) & 3], nullptr, &d);
    }
  for (int ty = 0; ty < CH; ty++)
    for (int tx = 0; tx < CH; tx++) {
      int x = cx * CH + tx, y = cy * CH + ty;
      if (!w.inBounds(x, y)) continue;
      const Tile& t = w.tile(x, y);
      if (t.ground == G_WATER) continue;
      SDL_Rect d{tx * TILE_PX, ty * TILE_PX, TILE_PX, TILE_PX};
      for (int s = 0; s < 4; s++) {
        int nx = x + dxs[s], ny = y + dys[s];
        if (!w.inBounds(nx, ny)) continue;
        int ng = w.tile(nx, ny).ground;
        if (ng == G_WATER || groundPriority(ng) <= groundPriority(t.ground)) continue;
        SDL_RenderCopyEx(rd_, art_.edge[ng], nullptr, &d, s * 90.0, nullptr, SDL_FLIP_NONE);
      }
    }
  SDL_SetRenderTarget(rd_, nullptr);
}

void Renderer::drawTerrain(const World& w, int x0, int y0, int x1, int y1, int camX, int camY) {
  const int wf = (int)((w.tick() / 9) & 3);
  static const int dxs[4] = {0, 1, 0, -1}, dys[4] = {-1, 0, 1, 0};
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      bool in = w.inBounds(x, y);
      if (in && w.tile(x, y).ground != G_WATER) continue;
      SDL_Rect d{x * TILE_PX - camX, y * TILE_PX - camY, TILE_PX, TILE_PX};
      SDL_RenderCopy(rd_, art_.ground[G_WATER][(wf + (hashTile(x, y) & 1) * 2 + ((x + y) & 1)) & 3], nullptr, &d);
      if (!in) continue;
      for (int s = 0; s < 4; s++) {
        int nx = x + dxs[s], ny = y + dys[s];
        if (w.inBounds(nx, ny) && w.tile(nx, ny).ground != G_WATER) SDL_RenderCopyEx(rd_, art_.shore, nullptr, &d, s * 90.0, nullptr, SDL_FLIP_NONE);
      }
    }
  for (int cy = y0 / CH; cy <= y1 / CH; cy++)
    for (int cx = x0 / CH; cx <= x1 / CH; cx++) {
      if (cx < 0 || cy < 0 || cx * CH >= w.width() || cy * CH >= w.height()) continue;
      Chunk& c = chunks_[cy * 1024 + cx];
      c.used = frameNo_;
      SDL_Rect d{cx * CH * TILE_PX - camX, cy * CH * TILE_PX - camY, CH * TILE_PX, CH * TILE_PX};
      SDL_RenderCopy(rd_, c.tex, nullptr, &d);
    }
  // ore overlays
  for (int y = std::max(0, y0); y <= std::min(w.height() - 1, y1); y++)
    for (int x = std::max(0, x0); x <= std::min(w.width() - 1, x1); x++) {
      const Tile& t = w.tile(x, y);
      if (t.ore == I_NONE || t.oreAmount == 0) continue;
      int k = t.ore == I_IRON_ORE ? 0 : t.ore == I_COPPER_ORE ? 1 : t.ore == I_COAL ? 2 : 3;
      int dens = t.oreAmount > 900 ? 2 : t.oreAmount > 300 ? 1 : 0;
      SDL_Rect d{x * TILE_PX - camX, y * TILE_PX - camY, TILE_PX, TILE_PX};
      SDL_RenderCopy(rd_, art_.ore[k][dens][(hashTile(x, y) >> 5) % 6], nullptr, &d);
    }
}

// ----------------------------------------------------------------------------- belts
static void tierTint(EntityKind k, Uint8& r, Uint8& g, Uint8& b) {
  r = g = b = 255;
  if (k == E_FAST_BELT) { g = 120; b = 105; } else if (k == E_EXPRESS_BELT) { r = 110; g = 170; }
}

// Hood of an underground piece / body of a splitter half, drawn over the plain belt tile.
void Renderer::beltOverlay(EntityKind k, Dir d, int ug, int sx, int sy, Uint8 a) {
  const int T = TILE_PX;
  if (k == E_UNDERGROUND) {
    // entrance: the belt dives under a hood on its front half; exit: the hood covers the back half
    int side = ug == 0 ? d : (d + 2) & 3;   // direction the hood sits toward
    SDL_Rect r{sx, sy, T, T};
    if (side == D_E) { r.x += T / 2; r.w = T / 2; } else if (side == D_W) { r.w = T / 2; }
    else if (side == D_S) { r.y += T / 2; r.h = T / 2; } else { r.h = T / 2; }
    fill(r.x, r.y, r.w, r.h, SDL_Color{74, 66, 66, a});
    fill(r.x + 2, r.y + 2, r.w - 4, r.h - 4, SDL_Color{104, 94, 90, a});
    // dark mouth on the open edge
    SDL_Rect m = r;
    if (side == D_E) { m.x = sx + T / 2 - 2; m.w = 3; m.y += 4; m.h -= 8; } else if (side == D_W) { m.x = sx + T / 2 - 1; m.w = 3; m.y += 4; m.h -= 8; }
    else if (side == D_S) { m.y = sy + T / 2 - 2; m.h = 3; m.x += 4; m.w -= 8; } else { m.y = sy + T / 2 - 1; m.h = 3; m.x += 4; m.w -= 8; }
    fill(m.x, m.y, m.w, m.h, SDL_Color{20, 18, 22, a});
  } else if (k == E_SPLITTER) {
    // metal housing across the middle of the tile; the two halves read as one 2-wide machine
    SDL_Rect r{sx, sy, T, T};
    if (d == D_E || d == D_W) { r.x += 8; r.w = T - 16; } else { r.y += 8; r.h = T - 16; }
    fill(r.x, r.y, r.w, r.h, SDL_Color{66, 82, 104, a});
    fill(r.x + 1, r.y + 1, r.w - 2, r.h - 2, SDL_Color{98, 120, 150, a});
    SDL_Rect hl = r; if (d == D_E || d == D_W) { hl.h = 3; hl.y += 2; } else { hl.w = 3; hl.x += 2; }
    fill(hl.x, hl.y, hl.w, hl.h, SDL_Color{150, 176, 208, a});
    SDL_Rect dk = r; if (d == D_E || d == D_W) { dk.h = 3; dk.y += r.h - 5; } else { dk.w = 3; dk.x += r.w - 5; }
    fill(dk.x, dk.y, dk.w, dk.h, SDL_Color{40, 52, 70, a});
  }
}

void Renderer::drawBelts(const World& w, int x0, int y0, int x1, int y1, int camX, int camY) {
  x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, w.width() - 1); y1 = std::min(y1, w.height() - 1);
  for (int y = y0; y <= y1; y++)   // track lies flat on the ground, under belts' items and every car
    for (int x = x0; x <= x1; x++) {
      const Entity* e = w.entityAt(x, y);
      if (!e || !isRail(e->kind)) continue;
      SDL_Rect d{x * TILE_PX - camX, y * TILE_PX - camY, TILE_PX, TILE_PX};
      SDL_RenderCopy(rd_, art_.rail[w.railMask(x, y)], nullptr, &d);
    }
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      const Entity* e = w.entityAt(x, y);
      if (!e || !isBelt(e->kind)) continue;
      BeltGeo g = w.beltGeometry(*e);
      SDL_Rect d{x * TILE_PX - camX, y * TILE_PX - camY, TILE_PX, TILE_PX};
      // animation phase advances faster on faster tiers
      int bph = (int)((w.tick() * (uint64_t)(beltSpeed(e->kind) / BELT_SPEED)) & 15);
      Uint8 tr, tg, tb; tierTint(e->kind, tr, tg, tb);
      SDL_Texture* tex = g.curve ? art_.beltCurve[bph] : art_.beltStraight[bph];
      SDL_SetTextureColorMod(tex, tr, tg, tb);
      if (!g.curve) SDL_RenderCopyEx(rd_, tex, nullptr, &d, e->dir * 90.0, nullptr, SDL_FLIP_NONE);
      else SDL_RenderCopyEx(rd_, tex, nullptr, &d, g.rot * 90.0, nullptr, g.flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
      SDL_SetTextureColorMod(tex, 255, 255, 255);
      beltOverlay(e->kind, e->dir, e->ug, d.x, d.y, 255);
    }
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      const Entity* e = w.entityAt(x, y);
      if (!e || !isBelt(e->kind) || !e->beltCount()) continue;
      BeltGeo g = w.beltGeometry(*e);
      const int lx = dy(e->dir), ly = -dx(e->dir);   // left-of-travel unit vector: (d+3)&3
      for (int lane = 0; lane < 2; lane++)
        for (int i = 0; i < e->beltN[lane]; i++) {
          float f = e->belt[lane][i].pos / (float)BELT_LEN, px, py;
          if (!g.curve) {
            float off = lane == 0 ? 8.0f : -8.0f;   // lane 0 = left
            px = 16 + (dx(e->dir) ? (f - 0.5f) * 32 * dx(e->dir) : 0) + lx * off;
            py = 16 + (dy(e->dir) ? (f - 0.5f) * 32 * dy(e->dir) : 0) + ly * off;
          } else {
            // canonical curve: enters from the west edge, leaves south, pivoting about (0,32): a right turn,
            // so the right lane (1) is the inner arc. A flipped curve is a left turn: lane 0 is inner.
            float rad = (lane == 1) != g.flip ? 8.0f : 24.0f;
            float th = 1.5707963f * (1 - f), cx = rad * std::cos(th), cy = 32 - rad * std::sin(th);
            if (g.flip) cx = 32 - cx;
            float rx = cx - 16, ry = cy - 16;
            for (int r = 0; r < g.rot; r++) { float t = rx; rx = -ry; ry = t; }
            px = 16 + rx; py = 16 + ry;
          }
          if (e->kind == E_UNDERGROUND) {   // buried half: items are hidden under the hood
            int pos = e->belt[lane][i].pos;
            if (e->ug == 0 ? pos > BELT_LEN / 2 : pos < BELT_LEN / 2) continue;
          }
          SDL_Rect d{x * TILE_PX - camX + (int)px - 4, y * TILE_PX - camY + (int)py - 4, 9, 9};
          SDL_RenderCopy(rd_, art_.itemWorld[e->belt[lane][i].item], nullptr, &d);
        }
    }
}

// ----------------------------------------------------------------------------- entities
void Renderer::drawEntity(const World& w, const Entity& e, int ox, int oy, float alpha, bool ghost, float sc) {
  const float S = sc > 0 ? sc : (float)footprint(e.kind).w;   // placeholder art is 32px: scaled up to the footprint
  uint64_t tick = w.tick();
  int a = (int)(alpha * 255);
  auto A = [&](SDL_Texture* t) { SDL_SetTextureAlphaMod(t, (Uint8)a); };
  auto B = [&](SDL_Texture* t, int x, int y, double ang = 0, const SDL_Point* c = nullptr, int tw = 0, int th = 0) {
    SDL_Rect d{ox + (int)(x * S), oy + (int)(y * S), (int)((tw ? tw : texW(t)) * S), (int)((th ? th : texH(t)) * S)};
    SDL_Point cs; if (c) cs = {(int)(c->x * S), (int)(c->y * S)};
    SDL_RenderCopyEx(rd_, t, nullptr, &d, ang, c ? &cs : nullptr, SDL_FLIP_NONE);
  };
  if (fluidDef(e.kind) && e.kind != E_ASSEMBLER) { drawFluidEntity(w, e, ox, oy, alpha, ghost, S); return; }
  switch (e.kind) {
    // Machine art is authored at native resolution (32 px per tile); K maps native px to screen px so 2x2 / 3x3 machines keep crisp, detailed pixels.
    case E_BURNER_DRILL: case E_ELECTRIC_DRILL: {
      const bool el = e.kind == E_ELECTRIC_DRILL;
      const float K = S / 2.0f;
      auto BK = [&](SDL_Texture* t, float x, float y, double ang = 0, const SDL_Point* c = nullptr) {
        SDL_Rect d{ox + (int)(x * K), oy + (int)(y * K), (int)(texW(t) * K + 0.5f), (int)(texH(t) * K + 0.5f)};
        SDL_Point cs; if (c) cs = {(int)(c->x * K), (int)(c->y * K)};
        SDL_RenderCopyEx(rd_, t, nullptr, &d, ang, c ? &cs : nullptr, SDL_FLIP_NONE);
      };
      if (el) { SDL_SetTextureColorMod(art_.drillBody, 150, 190, 255); SDL_SetTextureColorMod(art_.drillHead, 205, 225, 255); }
      A(art_.drillBody); A(art_.drillHead); A(art_.drillChute);
      BK(art_.drillBody, 0, 0);
      double ang = e.working ? std::fmod((double)tick * (el ? 14.0 * e.sat : 9.0), 360.0) : (e.x * 53 + e.y * 29) % 360;
      BK(art_.drillHead, 9.5f, 8, ang);
      SDL_Point cen{-12, 14};
      BK(art_.drillChute, 44, 18, e.dir * 90.0, &cen);
      A(art_.drillBody); A(art_.drillHead); A(art_.drillChute);
      SDL_SetTextureColorMod(art_.drillBody, 255, 255, 255); SDL_SetTextureColorMod(art_.drillHead, 255, 255, 255);
      if (!ghost) {
        SDL_Color led = el ? (e.status == MS_NO_POWER || e.status == MS_NO_ORE ? SDL_Color{230, 60, 50, 255} : e.working ? SDL_Color{90, 230, 110, 255} : SDL_Color{240, 190, 60, 255})
                           : (!e.working && e.inv[0].n == 0 && e.fuelMJ <= 0) ? SDL_Color{230, 60, 50, 255} : e.working ? SDL_Color{90, 230, 110, 255} : SDL_Color{240, 190, 60, 255};
        fill(ox + (int)(9 * K), oy + (int)(9 * K), std::max(2, (int)(6 * K)), std::max(2, (int)(4 * K)), led);
      }
    } break;
    case E_FURNACE: case E_ELECTRIC_FURNACE: {
      const bool el = e.kind == E_ELECTRIC_FURNACE;
      const float K = S / 2.0f;
      const int st = el ? 0 : e.working ? 1 + (int)((tick / 6) % 3) : 0;
      if (el) SDL_SetTextureColorMod(art_.furnace[0], 165, 200, 255);
      A(art_.furnace[st]);
      SDL_Rect d{ox, oy, (int)(64 * K + 0.5f), (int)(64 * K + 0.5f)}; SDL_RenderCopy(rd_, art_.furnace[st], nullptr, &d);
      A(art_.furnace[st]); SDL_SetTextureColorMod(art_.furnace[0], 255, 255, 255);
      if (el && !ghost) {
        if (e.working) { int pulse = 150 + (int)(90 * std::sin(time_ * 9)); fill(ox + (int)(19 * K), oy + (int)(32 * K), (int)(26 * K), (int)(14 * K), SDL_Color{80, (Uint8)(170 + pulse / 6), 255, (Uint8)pulse}); }
        else fill(ox + (int)(19 * K), oy + (int)(32 * K), (int)(26 * K), (int)(14 * K), SDL_Color{20, 30, 50, 255});
      }
    } break;
    case E_ASSEMBLER: {
      const float K = S / 3.0f;
      A(art_.assembler); A(art_.gear);
      { SDL_Rect d{ox, oy, (int)(96 * K + 0.5f), (int)(96 * K + 0.5f)}; SDL_RenderCopy(rd_, art_.assembler, nullptr, &d); }
      double ang = e.working ? std::fmod((double)tick * 3.0, 360.0) : (e.x * 37 + e.y * 91) % 360;
      { SDL_Rect d{ox + (int)(28 * K), oy + (int)(20 * K), (int)(40 * K + 0.5f), (int)(40 * K + 0.5f)}; SDL_RenderCopyEx(rd_, art_.gear, nullptr, &d, ang, nullptr, SDL_FLIP_NONE); }
      SDL_SetTextureAlphaMod(art_.assembler, 255); SDL_SetTextureAlphaMod(art_.gear, 255);
      if (!ghost) {
        SDL_Color led = e.working ? SDL_Color{90, 235, 120, 255} : e.recipe ? SDL_Color{240, 190, 60, 255} : SDL_Color{230, 70, 60, 255};
        fill(ox + (int)(55 * K), oy + (int)(74 * K), std::max(2, (int)(3 * K)), std::max(2, (int)(5 * K)), led);
        if (e.recipe && e.recipe->nOut) { SDL_Rect d{ox + (int)(21 * K), oy + (int)(16 * K), (int)(15 * K), (int)(15 * K)}; SDL_RenderCopy(rd_, art_.itemWorld[e.recipe->out[0].item], nullptr, &d); }
        drawFluidPorts(w, e, ox, oy, alpha, ghost, S);
      }
    } break;
    case E_RAIL: {
      int m = S > 1.0f || alpha < 1.0f ? w.railMask(e.x, e.y) : 0;
      A(art_.rail[m ? m : 5]); B(art_.rail[m ? m : 5], 0, 0); A(art_.rail[m ? m : 5]);
    } break;
    case E_TRAIN_STOP: {
      if (ghost) { int m = alpha < 1.0f ? w.railMask(e.x, e.y) : 0; A(art_.rail[m ? m : 5]); B(art_.rail[m ? m : 5], 0, 0); A(art_.rail[m ? m : 5]); }
      A(art_.trainStop); B(art_.trainStop, 0, 0); A(art_.trainStop);
      char nb[4]; std::snprintf(nb, sizeof nb, "%d", e.station);
      text(ox + (int)(7 * S) - (int)(textW(nb, 1) / 2 * S), oy + (int)(5 * S), nb, 1, SDL_Color{40, 30, 30, 255}, false);
    } break;
    case E_LOCOMOTIVE: case E_CARGO_WAGON: {   // ghost / hotbar icon: the car centred on the tile
      SDL_Texture* ct = e.kind == E_LOCOMOTIVE ? art_.locoCar : art_.wagonCar;
      const float cs = alpha < 1.0f ? 1.0f : 0.5f;   // world ghost at full size, hotbar icon halved to fit its slot
      A(ct);
      const float back = alpha < 1.0f ? 32.0f : 0.0f;   // the placed locomotive's centre is one tile behind its head tile
      SDL_Rect d{ox + (int)((16 - 32 * cs - dx(e.dir) * back) * S), oy + (int)((16 - 16 * cs - dy(e.dir) * back) * S), (int)(64 * cs * S), (int)(32 * cs * S)};
      SDL_RenderCopyEx(rd_, ct, nullptr, &d, e.dir * 90.0, nullptr, SDL_FLIP_NONE);
      A(ct);
    } break;
    case E_GUN_TURRET: {
      const float K = S / 2.0f; A(art_.turretBase); A(art_.turretGun);
      { SDL_Rect d{ox, oy, (int)(64 * K + 0.5f), (int)(64 * K + 0.5f)}; SDL_RenderCopy(rd_, art_.turretBase, nullptr, &d); }
      const double ang = ghost ? e.dir * 90.0 : e.charge * 57.29578;
      { SDL_Rect d{ox + (int)((32 - 16) * K), oy + (int)((31 - 20) * K), (int)(40 * K + 0.5f), (int)(40 * K + 0.5f)}; SDL_Point pv{(int)(16 * K), (int)(20 * K)}; SDL_RenderCopyEx(rd_, art_.turretGun, nullptr, &d, ang, &pv, SDL_FLIP_NONE); }
      if (!ghost && e.working && (w.tick() & 2)) { const double r = e.charge; SDL_Rect f{ox + (int)((32 + std::cos(r) * 24) * K) - 4, oy + (int)((31 + std::sin(r) * 24) * K) - 4, 9, 9}; SDL_SetTextureAlphaMod(art_.glow, 255); SDL_RenderCopy(rd_, art_.glow, nullptr, &f); }
      if (!ghost && e.inv[0].n == 0 && e.mineProgress <= 0) fill(ox + (int)(8 * K), oy + (int)(8 * K), std::max(2, (int)(6 * K)), std::max(2, (int)(4 * K)), SDL_Color{230, 60, 50, 255});
      A(art_.turretBase); A(art_.turretGun);
    } break;
    case E_ARTILLERY: {
      const float K = S / 3.0f; A(art_.artilleryBase); A(art_.artilleryGun);
      { SDL_Rect d{ox, oy, (int)(96 * K + 0.5f), (int)(96 * K + 0.5f)}; SDL_RenderCopy(rd_, art_.artilleryBase, nullptr, &d); }
      const double ang = ghost ? e.dir * 90.0 : e.charge * 57.29578;
      const float recoil = (!ghost && e.pacc > 150) ? (e.pacc - 150) * 0.12f : 0.0f;
      { SDL_Rect d{ox + (int)((48 - 24 - recoil * std::cos(e.charge)) * K), oy + (int)((46 - 24 - recoil * std::sin(e.charge)) * K), (int)(72 * K + 0.5f), (int)(48 * K + 0.5f)}; SDL_Point pv{(int)(24 * K), (int)(24 * K)}; SDL_RenderCopyEx(rd_, art_.artilleryGun, nullptr, &d, ang, &pv, SDL_FLIP_NONE); }
      if (!ghost && e.inv[0].n == 0) fill(ox + (int)(10 * K), oy + (int)(10 * K), std::max(2, (int)(6 * K)), std::max(2, (int)(4 * K)), SDL_Color{230, 60, 50, 255});
      A(art_.artilleryBase); A(art_.artilleryGun);
    } break;
    case E_LAB: case E_BEACON: {
      const float K = S / 3.0f; SDL_Texture* tx = e.kind == E_LAB ? art_.lab : art_.beacon; A(tx);
      { SDL_Rect d{ox, oy, (int)(96 * K + 0.5f), (int)(96 * K + 0.5f)}; SDL_RenderCopy(rd_, tx, nullptr, &d); }
      A(tx);
      if (!ghost && e.working) {
        const int pulse = 70 + (int)(60 * std::sin(time_ * (e.kind == E_LAB ? 6 : 4)));
        if (e.kind == E_LAB) fill(ox + (int)(33 * K), oy + (int)(21 * K), (int)(30 * K), (int)(30 * K), SDL_Color{110, 240, 215, (Uint8)(pulse / 2)});
        else for (int r = 0; r < 3; r++) { const int rr = (int)(((int)(time_ * 14) + r * 9) % 27); fill(ox + (int)((48 - rr) * K), oy + (int)(3 * K), std::max(1, (int)(2 * rr * K)), 1, SDL_Color{214, 120, 255, (Uint8)(200 - rr * 6)}); }
      }
      if (!ghost) {
        SDL_Color led = e.status == MS_NO_POWER ? SDL_Color{230, 70, 60, 255} : e.working ? SDL_Color{90, 235, 120, 255} : SDL_Color{240, 190, 60, 255};
        fill(ox + (int)((e.kind == E_LAB ? 56 : 46) * K), oy + (int)((e.kind == E_LAB ? 77 : 82) * K), std::max(2, (int)(3 * K)), std::max(2, (int)(3 * K)), led);
        const int mb = moduleBase(e.kind);   // module slots show as coloured chips
        for (int i = 0; i < MODULE_SLOTS; i++) if (e.inv[mb + i].n) {
          const ItemId m = e.inv[mb + i].item; const SDL_Color mc = m == I_SPEED_MODULE ? SDL_Color{70, 170, 255, 255} : m == I_PROD_MODULE ? SDL_Color{190, 90, 230, 255} : SDL_Color{80, 220, 110, 255};
          fill(ox + (int)((e.kind == E_LAB ? 70 + i * 8 : 20 + i * 48) * K), oy + (int)((e.kind == E_LAB ? 77 : 66) * K), std::max(2, (int)(5 * K)), std::max(2, (int)(5 * K)), mc);
        }
      }
    } break;
    case E_SILO: {
      const float K = S / 5.0f; A(art_.silo);
      { SDL_Rect d{ox, oy, (int)(160 * K + 0.5f), (int)(160 * K + 0.5f)}; SDL_RenderCopy(rd_, art_.silo, nullptr, &d); }
      A(art_.silo);
      const int st = ghost ? 0 : e.siloState; const float tm = (float)e.siloTimer;
      const float open = st == 2 ? 1.0f : st == 1 ? std::clamp((tm - 120.0f) / 240.0f, 0.0f, 1.0f) : 0.0f;
      const bool rocketUp = !ghost && (st > 0 || e.inv[0].n >= ROCKET_PARTS_NEEDED);
      auto R = [&](float x, float y, float w, float h) { return SDL_Rect{ox + (int)(x * K), oy + (int)(y * K), std::max(1, (int)(w * K + 0.5f)), std::max(1, (int)(h * K + 0.5f))}; };
      if (rocketUp) {
        const float t = st == 2 ? tm : 0.0f, climb = 0.0016f * t * t;   // px climbed since liftoff (accelerating)
        if (st == 2) for (int j = 0; j < 14; j++) { const float back = j * 14.0f; SDL_Rect d = R(80 - 14 - j * 0.6f, 124 - climb + back, 28 + j * 1.2f, 26 + j * 1.2f); SDL_SetTextureAlphaMod(art_.smoke, (Uint8)std::max(0.0f, 150.0f - j * 11.0f)); SDL_RenderCopy(rd_, art_.smoke, nullptr, &d); SDL_SetTextureAlphaMod(art_.smoke, 255); }
        SDL_Rect d = R(80 - 21, 124 - 144 - climb, 42, 144); SDL_SetTextureAlphaMod(art_.rocketTex, 255); SDL_RenderCopy(rd_, art_.rocketTex, nullptr, &d);
        if (st == 2 || (st == 1 && tm > LAUNCH_COUNTDOWN_TICKS - 180)) {   // engines
          const int fl = 14 + (int)(10 * std::sin(time_ * 40)) + (st == 2 ? 14 : 0);
          fill(ox + (int)((80 - 7) * K), oy + (int)((124 - climb) * K), std::max(2, (int)(14 * K)), std::max(2, (int)(fl * K)), SDL_Color{255, 190, 60, 230});
          fill(ox + (int)((80 - 4) * K), oy + (int)((124 - climb) * K), std::max(2, (int)(8 * K)), std::max(2, (int)((fl - 6) * K)), SDL_Color{255, 245, 190, 255});
        }
      }
      A(art_.siloDoorTex);
      { SDL_Rect l = R(37 - open * 43, 33, 43, 94), r = R(80 + open * 43, 33, 43, 94); SDL_RenderCopy(rd_, art_.siloDoorTex, nullptr, &l); SDL_RenderCopyEx(rd_, art_.siloDoorTex, nullptr, &r, 0, nullptr, SDL_FLIP_HORIZONTAL); }
      A(art_.siloDoorTex);
      if (!ghost) {
        SDL_Color led = st && !e.working ? SDL_Color{230, 70, 60, 255} : st ? SDL_Color{90, 235, 120, 255} : e.inv[0].n >= ROCKET_PARTS_NEEDED ? SDL_Color{240, 190, 60, 255} : SDL_Color{110, 120, 140, 255};
        fill(ox + (int)(76 * K), oy + (int)(140 * K), std::max(3, (int)(8 * K)), std::max(3, (int)(5 * K)), led);
      }
    } break;
    case E_WALL: {
      A(art_.wall); B(art_.wall, 0, 0);
      if (alpha >= 1.0f || ghost) for (int d4 = 0; d4 < 4; d4++) {   // masonry bridges to neighbouring walls
        const Entity* nb = w.entityAt(e.x + dx((Dir)d4), e.y + dy((Dir)d4));
        if (!nb || nb->kind != E_WALL) continue;
        SDL_Rect r = (d4 == 0) ? SDL_Rect{(int)(26 * S), (int)(10 * S), (int)(6 * S), (int)(12 * S)} : (d4 == 2) ? SDL_Rect{0, (int)(10 * S), (int)(6 * S), (int)(12 * S)} : (d4 == 1) ? SDL_Rect{(int)(10 * S), (int)(26 * S), (int)(12 * S), (int)(6 * S)} : SDL_Rect{(int)(10 * S), 0, (int)(12 * S), (int)(6 * S)};
        fill(ox + r.x, oy + r.y, r.w, r.h, SDL_Color{150, 142, 128, (Uint8)a});
        fill(ox + r.x, oy + r.y, (d4 & 1) ? r.w : 1, (d4 & 1) ? 1 : r.h, SDL_Color{212, 204, 186, (Uint8)a});
      }
      A(art_.wall);
    } break;
    case E_NEST: { const float K = S / 2.0f; A(art_.nest); SDL_Rect d{ox, oy, (int)(64 * K + 0.5f), (int)(64 * K + 0.5f)}; SDL_RenderCopy(rd_, art_.nest, nullptr, &d); A(art_.nest); } break;
    case E_CHEST: { const float K = S; A(art_.chest); B(art_.chest, 0, 0); A(art_.chest); (void)K; } break;
    case E_POLE: A(art_.pole); B(art_.pole, 0, 0); A(art_.pole); break;
    case E_MEDIUM_POLE: SDL_SetTextureColorMod(art_.pole, 190, 205, 230); A(art_.pole); B(art_.pole, 0, 0); A(art_.pole); SDL_SetTextureColorMod(art_.pole, 255, 255, 255); break;
    case E_GENERATOR: case E_ACCUMULATOR: {
      SDL_Texture* gt = e.kind == E_GENERATOR ? art_.generator : art_.accumulator;
      const float K = S / 2.0f; A(gt);
      SDL_Rect d{ox, oy, (int)(64 * K + 0.5f), (int)(64 * K + 0.5f)}; SDL_RenderCopy(rd_, gt, nullptr, &d); A(gt);
      if (e.kind == E_ACCUMULATOR && !ghost) {   // the bar graph drains from the right as charge falls
        float f = std::min(1.0f, e.charge / 5000.0f);
        for (int i = 0; i < 5; i++) { int full = i < 4 ? 40 : 22; int keep = (int)(full * f); fill(ox + (int)((10 + keep) * K), oy + (int)((23 + i * 6) * K), std::max(1, (int)((full - keep) * K)), std::max(1, (int)(3 * K)), SDL_Color{20, 40, 30, 255}); }
      }
      if (e.kind == E_GENERATOR && !ghost && e.working) { int pulse = 90 + (int)(60 * std::sin(time_ * 11)); fill(ox + (int)(11 * K), oy + (int)(33 * K), (int)(18 * K), (int)(16 * K), SDL_Color{255, 160, 40, (Uint8)pulse}); }
    } break;
    case E_SOLAR: { const float K = S / 3.0f; A(art_.solar); SDL_Rect d{ox, oy, (int)(96 * K + 0.5f), (int)(96 * K + 0.5f)}; SDL_RenderCopy(rd_, art_.solar, nullptr, &d); A(art_.solar); } break;
    case E_INSERTER: case E_LONG_INSERTER: case E_FAST_INSERTER: case E_FILTER_INSERTER: {
      const int half = inserterHalf(e.kind), reach = inserterReach(e.kind);
      Uint8 tr = 255, tg = 255, tb = 255;   // arm tint tells the variants apart
      if (e.kind == E_LONG_INSERTER) { tg = 110; tb = 100; } else if (e.kind == E_FAST_INSERTER) { tr = 110; tg = 160; } else if (e.kind == E_FILTER_INSERTER) { tr = 120; tb = 190; }
      SDL_SetTextureColorMod(art_.inserterArm, tr, tg, tb);
      A(art_.inserterBase); A(art_.inserterArm);
      B(art_.inserterBase, 6, 6);
      float dst = dirAngle(e.dir), src = dst + 180, ang = src;
      if (e.hand != I_NONE) ang = src + 180.f * std::min(1.0f, e.swing / (float)half);
      else if (e.ret) ang = dst + 180.f * (1.0f - e.ret / (float)half);
      SDL_Point cen{4, 14};
      B(art_.inserterArm, 16 - 4, 16 - 14, ang, &cen);
      if (reach == 2) {   // long-handed: a second arm segment reaching a full tile further
        float r2 = ang * 3.14159265f / 180.f;
        B(art_.inserterArm, 16 - 4 + (int)(std::sin(r2) * 16), 16 - 14 - (int)(std::cos(r2) * 16), ang, &cen);
      }
      if (e.hand != I_NONE) {
        float r = ang * 3.14159265f / 180.f;
        SDL_Rect d{ox + 16 + (int)(std::sin(r) * 11 * reach) - 4, oy + 16 - (int)(std::cos(r) * 11 * reach) - 4, 8, 8};
        SDL_RenderCopy(rd_, art_.itemWorld[e.hand], nullptr, &d);
      }
      A(art_.inserterBase); A(art_.inserterArm);
      SDL_SetTextureAlphaMod(art_.inserterBase, 255); SDL_SetTextureAlphaMod(art_.inserterArm, 255);
      SDL_SetTextureColorMod(art_.inserterArm, 255, 255, 255);
      if (e.kind == E_FILTER_INSERTER && !ghost && e.filter != I_NONE) { SDL_Rect d{ox + 11, oy + 22, 10, 10}; SDL_RenderCopy(rd_, art_.itemWorld[e.filter], nullptr, &d); }
    } break;
    default: break;
  }
  for (SDL_Texture* t : {art_.artilleryBase, art_.artilleryGun, art_.nest, art_.turretBase, art_.turretGun, art_.wall, art_.trainStop, art_.locoCar, art_.wagonCar, art_.drillBody, art_.drillHead, art_.drillChute, art_.assembler, art_.gear, art_.chest, art_.pole, art_.generator, art_.solar, art_.accumulator, art_.inserterBase, art_.inserterArm})
    SDL_SetTextureAlphaMod(t, 255);
  for (SDL_Texture* t : art_.furnace) SDL_SetTextureAlphaMod(t, 255);
}

// Cars sit on the rail graph at fractional poses; one 64x32 east-facing sprite per car type is rotated onto each pose.
void Renderer::drawTrains(const World& w, int camX, int camY) {
  const int sw = SCREEN_W, sh = SCREEN_H;
  for (const Train& tr : w.trains()) {
    for (int i = 0; i < (int)tr.cars.size(); i++) {
      const CarPose p = w.carPose(tr, i);
      const int cx = (int)(p.x * TILE_PX) - camX, cy = (int)(p.y * TILE_PX) - camY;
      if (cx < -64 || cy < -64 || cx > sw + 64 || cy > sh + 64) continue;
      const bool loco = tr.cars[i].kind == E_LOCOMOTIVE;
      SDL_Texture* ct = loco ? art_.locoCar : art_.wagonCar;
      SDL_Rect d{cx - 32, cy - 16, 64, 32};
      SDL_RenderCopyEx(rd_, ct, nullptr, &d, p.ang * 57.29578, nullptr, SDL_FLIP_NONE);
      if (loco && tr.state == TS_RUNNING && tr.speed > 0.01f) {   // headlight glow and exhaust
        const float fx = std::cos(p.ang), fy = std::sin(p.ang);
        SDL_Rect g{(int)(cx + fx * 36) - 14, (int)(cy + fy * 36) - 14, 28, 28};
        SDL_SetTextureAlphaMod(art_.glow, 120); SDL_RenderCopy(rd_, art_.glow, nullptr, &g); SDL_SetTextureAlphaMod(art_.glow, 255);
      }
      if (loco && (tr.state == TS_NO_FUEL || tr.state == TS_NO_PATH || tr.state == TS_BLOCKED)) {   // warning lamp
        const bool on = ((int)(time_ * 3)) & 1;
        fill(cx - 3, cy - 22, 6, 6, tr.state == TS_NO_FUEL ? (on ? SDL_Color{240, 70, 60, 255} : SDL_Color{110, 30, 30, 255}) : (on ? SDL_Color{250, 200, 60, 255} : SDL_Color{120, 90, 30, 255}));
      }
    }
  }
}

void Renderer::drawCombat(const World& w, int camX, int camY) {
  for (const Enemy& en : w.enemies()) {
    const int cx = (int)(en.x * TILE_PX) - camX, cy = (int)(en.y * TILE_PX) - camY;
    if (cx < -32 || cy < -32 || cx > SCREEN_W + 32 || cy > SCREEN_H + 32) continue;
    SDL_Texture* ct = art_.crawler[en.type][(en.anim / 5) & 3];
    const int sz = en.type ? 32 : 28;
    SDL_Rect d{cx - sz / 2, cy - sz / 2, sz, sz};
    SDL_RenderCopyEx(rd_, ct, nullptr, &d, en.ang * 57.29578, nullptr, SDL_FLIP_NONE);
    const float full = en.type ? 75.f : 15.f;
    if (en.hp < full) { fill(cx - 8, cy - 14, 16, 3, SDL_Color{20, 20, 24, 220}); fill(cx - 7, cy - 13, (int)(14 * en.hp / full), 1, SDL_Color{240, 90, 70, 255}); }
  }
  SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_BLEND);
  for (const Shot& s : w.shots()) {
    const int age = (int)(w.tick() - s.tick);
    if (s.kind == 2) {   // artillery shell: burst of light at the impact point
      const float f = age / 6.0f; const int r = (int)((20 + 60 * f)); SDL_Rect g{(int)(s.x1 * TILE_PX) - camX - r, (int)(s.y1 * TILE_PX) - camY - r, r * 2, r * 2};
      SDL_SetTextureAlphaMod(art_.glow, (Uint8)(230 - age * 35)); SDL_RenderCopy(rd_, art_.glow, nullptr, &g); SDL_SetTextureAlphaMod(art_.glow, 255); continue;
    }
    if (age > 4) continue;
    const Uint8 al = (Uint8)(255 - age * 50);
    SDL_SetRenderDrawColor(rd_, s.kind ? 255 : 255, s.kind ? 255 : 226, s.kind ? 255 : 120, al);
    const float f0 = 0.25f * age, f1 = std::min(1.0f, f0 + 0.35f);
    SDL_RenderDrawLine(rd_, (int)((s.x0 + (s.x1 - s.x0) * f0) * TILE_PX) - camX, (int)((s.y0 + (s.y1 - s.y0) * f0) * TILE_PX) - camY, (int)((s.x0 + (s.x1 - s.x0) * f1) * TILE_PX) - camX, (int)((s.y0 + (s.y1 - s.y0) * f1) * TILE_PX) - camY);
  }
}

void Renderer::drawProps(const World& w, int x0, int y0, int x1, int y1, int camX, int camY, const View& v) {
  x0 = std::max(x0 - 2, 0); y0 = std::max(y0, 0); x1 = std::min(x1, w.width() - 1); y1 = std::min(y1 + 2, w.height() - 1);   // x0-2: multi-tile anchors may sit just off-screen
  // glow + shadows first (once per entity, at its anchor tile)
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      const Tile& ot = w.tile(x, y);
      if (ot.oil && ot.ent < 0) { SDL_Rect d{x * TILE_PX - camX, y * TILE_PX - camY, TILE_PX, TILE_PX}; SDL_RenderCopy(rd_, art_.oil, nullptr, &d); }
      const Entity* e = w.entityAt(x, y);
      if (!e || e->x != x || e->y != y) continue;
      const Footprint fp = footprint(e->kind);
      int sx = x * TILE_PX - camX, sy = y * TILE_PX - camY;
      if (isFurnace(e->kind) || isCrafter(e->kind) || isDrill(e->kind) || e->kind == E_CHEST || e->kind == E_GENERATOR || e->kind == E_SOLAR || e->kind == E_ACCUMULATOR || e->kind == E_TANK || e->kind == E_PUMPJACK || e->kind == E_BOILER || e->kind == E_STEAM_ENGINE || e->kind == E_OFFSHORE_PUMP) {
        SDL_Rect d{sx - 4 + 2, sy - 4 + 3, fp.w * TILE_PX + 8, fp.h * TILE_PX + 8}; SDL_RenderCopy(rd_, art_.shadow, nullptr, &d);
      }
      if (e->working && (e->kind == E_FURNACE || e->kind == E_BURNER_DRILL || e->kind == E_GENERATOR)) {
        int fl = 70 + (int)(30 * std::sin(time_ * 11 + x * 3 + y)) + (int)(rnd() * 16);
        SDL_SetTextureAlphaMod(art_.glow, (Uint8)(e->kind == E_FURNACE ? fl : fl / 3));
        int gs = 96 * fp.w; SDL_Rect d{sx + fp.w * TILE_PX / 2 - gs / 2, sy + fp.h * TILE_PX / 2 - gs / 2, gs, gs}; SDL_RenderCopy(rd_, art_.glow, nullptr, &d);
      }
    }
  // z-sorted row pass: decorations (trees overlap rows above) and machines
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      const Tile& t = w.tile(x, y);
      int sx = x * TILE_PX - camX, sy = y * TILE_PX - camY;
      if (t.deco && t.ent < 0) {
        SDL_Texture* tx = nullptr; int ox = 0, oy = 0;
        switch (t.deco) {
          case DECO_TREE_A: case DECO_TREE_B: case DECO_TREE_C: tx = art_.tree[t.deco - DECO_TREE_A]; ox = 16 - texW(tx) / 2; oy = 31 - texH(tx) + 3; break;
          case DECO_BUSH: tx = art_.bush; ox = 16 - texW(tx) / 2; oy = 30 - texH(tx); break;
          case DECO_BOULDER: tx = art_.boulder; ox = 16 - texW(tx) / 2; oy = 30 - texH(tx); break;
          case DECO_FLOWERS: tx = art_.flowers[hashTile(x, y) & 1]; break;
        }
        if (tx) { SDL_Rect d{sx + ox, sy + oy, texW(tx), texH(tx)}; SDL_RenderCopy(rd_, tx, nullptr, &d); }
      }
      if (t.ent >= 0) {
        const Entity& e = w.entities()[t.ent];
        // z-sort by the bottom row of the footprint; draw once, from the anchor
        if (!isBelt(e.kind) && e.kind != E_RAIL && e.x == x && y == e.y + footprint(e.kind).h - 1) { drawEntity(w, e, sx, sy - (footprint(e.kind).h - 1) * TILE_PX, 1.0f, false);
          if (e.hp > 0 && e.hp < maxHp(e.kind) - 0.5f) { const int bw = footprint(e.kind).w * TILE_PX - 6, by = sy - (footprint(e.kind).h - 1) * TILE_PX - 5; fill(sx + 3, by, bw, 4, SDL_Color{20, 20, 24, 220}); fill(sx + 4, by + 1, (int)((bw - 2) * e.hp / maxHp(e.kind)), 2, e.hp / maxHp(e.kind) > 0.4f ? SDL_Color{110, 220, 120, 255} : SDL_Color{240, 90, 70, 255}); } }
      }
    }
    if (y == (int)std::floor(w.player.y)) drawPlayer(w, camX, camY);
  }
  drawTrains(w, camX, camY);
  drawCorpse(w, camX, camY);
  drawCombat(w, camX, camY);
  // power wires (all pole pairs within reach, with a little sag)
  SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_BLEND);
  for (auto& wr : w.wires()) {
    const Entity& a = w.entities()[wr.first]; const Entity& b = w.entities()[wr.second];
    float ax = (a.x + 0.5f) * TILE_PX - camX, ay = (a.y + 0.5f) * TILE_PX - camY - 22, bx = (b.x + 0.5f) * TILE_PX - camX, by = (b.y + 0.5f) * TILE_PX - camY - 22;
    if (std::max(ax, bx) < -8 || std::min(ax, bx) > SCREEN_W + 8 || std::max(ay, by) < -8 || std::min(ay, by) > SCREEN_H + 8) continue;
    float len = std::hypot(bx - ax, by - ay), sag = std::min(8.0f, len * 0.06f);
    SDL_Point pts[7];
    for (int i = 0; i < 7; i++) { float t = i / 6.0f; pts[i] = {(int)(ax + (bx - ax) * t), (int)(ay + (by - ay) * t + sag * 4 * t * (1 - t))}; }
    SDL_SetRenderDrawColor(rd_, 24, 20, 18, 220); SDL_RenderDrawLines(rd_, pts, 7);
  }
  // build-reach ring (follow mode only)
  if (v.camMode == CAM_FOLLOW) {
    SDL_Point pts[97]; float pcx = w.player.x * TILE_PX - camX, pcy = w.player.y * TILE_PX - camY;
    for (int i = 0; i <= 96; i++) { float a = i * 6.2831853f / 96; pts[i] = {(int)(pcx + std::cos(a) * BUILD_REACH * TILE_PX), (int)(pcy + std::sin(a) * BUILD_REACH * TILE_PX)}; }
    SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_BLEND); SDL_SetRenderDrawColor(rd_, 255, 255, 255, 38); SDL_RenderDrawLines(rd_, pts, 97);
  }
  // placement ghost
  {
    Entity g; g.kind = kHotbar[v.sel].kind; g.dir = (Dir)v.rot; g.alive = true;
    const Footprint gfp = footprint(g.kind);
    int gax, gay; World::anchorFor(g.kind, v.curX, v.curY, gax, gay);
    g.x = (int16_t)gax; g.y = (int16_t)gay;
    int sx = gax * TILE_PX - camX, sy = gay * TILE_PX - camY;
    World::PlaceStatus ps = w.placeStatus(g.kind, v.curX, v.curY, (Dir)v.rot);
    bool ok = ps == World::PLACE_OK;
    ghostStatus_ = ps; ghostX_ = v.curX; ghostY_ = v.curY; ghostOnEntity_ = cursorInteracts(w, v.curX, v.curY);
    if (ghostOnEntity_) {
      // cursor over an existing building: no placement ghost, just a neutral "interact" highlight
    } else if (isBelt(g.kind)) {
      SDL_SetTextureAlphaMod(art_.beltStraight[0], 150);
      SDL_Rect d{sx, sy, TILE_PX, TILE_PX}; SDL_RenderCopyEx(rd_, art_.beltStraight[w.tick() & 15], nullptr, &d, v.rot * 90.0, nullptr, SDL_FLIP_NONE);
      SDL_SetTextureAlphaMod(art_.beltStraight[0], 255);
      beltOverlay(g.kind, (Dir)v.rot, 0, sx, sy, 150);
      if (g.kind == E_SPLITTER) {
        int r = (v.rot + 1) & 3, sx2 = sx + dx((Dir)r) * TILE_PX, sy2 = sy + dy((Dir)r) * TILE_PX;
        SDL_SetTextureAlphaMod(art_.beltStraight[0], 150);
        SDL_Rect d2{sx2, sy2, TILE_PX, TILE_PX}; SDL_RenderCopyEx(rd_, art_.beltStraight[w.tick() & 15], nullptr, &d2, v.rot * 90.0, nullptr, SDL_FLIP_NONE);
        SDL_SetTextureAlphaMod(art_.beltStraight[0], 255);
        beltOverlay(E_SPLITTER, (Dir)v.rot, 0, sx2, sy2, 150);
        fill(sx2, sy2, TILE_PX, TILE_PX, ok ? SDL_Color{80, 240, 130, 70} : SDL_Color{255, 70, 60, 90});
      }
    } else drawEntity(w, g, sx, sy, 0.62f, true);
    SDL_Color tint = ghostOnEntity_ ? SDL_Color{255, 214, 96, 55} : ok ? SDL_Color{80, 240, 130, 70} : SDL_Color{255, 70, 60, 90};
    fill(sx, sy, gfp.w * TILE_PX, gfp.h * TILE_PX, tint);
    if (proto(g.kind).power == PW_POLE) {   // supply area + wire reach preview
      float half = proto(g.kind).supplyHalf; int sz = (int)(half * 2 * TILE_PX);
      fill(sx + TILE_PX / 2 - sz / 2, sy + TILE_PX / 2 - sz / 2, sz, sz, SDL_Color{110, 200, 255, 38});
      SDL_SetRenderDrawColor(rd_, 110, 200, 255, 150); SDL_Rect rr{sx + TILE_PX / 2 - sz / 2, sy + TILE_PX / 2 - sz / 2, sz, sz}; SDL_RenderDrawRect(rd_, &rr);
    }
    // direction arrow (not shown when interacting with an existing building)
    if (!ghostOnEntity_) {
    int cx = sx + gfp.w * 16, cy = sy + gfp.h * 16, ax = dx((Dir)v.rot), ay = dy((Dir)v.rot);
    SDL_SetRenderDrawColor(rd_, 255, 255, 255, 230);
    SDL_RenderDrawLine(rd_, cx - ax * 6, cy - ay * 6, cx + ax * 10, cy + ay * 10);
    SDL_RenderDrawLine(rd_, cx + ax * 10, cy + ay * 10, cx + ax * 5 - ay * 4, cy + ay * 5 + ax * 4);
    SDL_RenderDrawLine(rd_, cx + ax * 10, cy + ay * 10, cx + ax * 5 + ay * 4, cy + ay * 5 - ax * 4);
    }
  }
  // animated cursor brackets
  {
    int sx = v.curX * TILE_PX - camX, sy = v.curY * TILE_PX - camY, p = (int)(2 + 2 * std::sin(time_ * 6));
    SDL_SetRenderDrawColor(rd_, 255, 232, 120, 255);
    for (int cxn = 0; cxn < 2; cxn++) for (int cyn = 0; cyn < 2; cyn++) {
      int bx = sx - p + cxn * (TILE_PX + 2 * p - 1), by = sy - p + cyn * (TILE_PX + 2 * p - 1), sxg = cxn ? -1 : 1, syg = cyn ? -1 : 1;
      SDL_RenderDrawLine(rd_, bx, by, bx + 7 * sxg, by); SDL_RenderDrawLine(rd_, bx, by, bx, by + 7 * syg);
      SDL_RenderDrawLine(rd_, bx, by + syg, bx + 7 * sxg, by + syg); SDL_RenderDrawLine(rd_, bx + sxg, by, bx + sxg, by + 7 * syg);
    }
  }
}

void Renderer::updateParticles(double dt, const World& w, int x0, int y0, int x1, int y1, int camX, int camY) {
  (void)camX; (void)camY;
  for (int y = std::max(0, y0); y <= std::min(w.height() - 1, y1); y++)
    for (int x = std::max(0, x0); x <= std::min(w.width() - 1, x1); x++) {
      const Entity* e = w.entityAt(x, y);
      if (!e || e->x != x || e->y != y || !e->working || (e->kind != E_FURNACE && e->kind != E_BURNER_DRILL && e->kind != E_GENERATOR) || parts_.size() >= 480) continue;
      float rate = e->kind == E_FURNACE ? 7.0f : 5.0f;
      if (rnd() < rate * dt) {
        const float fs = (float)footprint(e->kind).w;
        float px = x * TILE_PX + (e->kind == E_GENERATOR ? 24 : e->kind == E_FURNACE ? 25 : 25.5f) * fs, py = y * TILE_PX + (e->kind == E_FURNACE ? 6 : 8) * fs;
        parts_.push_back({px + (rnd() - 0.5f) * 2, py, 6 + rnd() * 8, -16 - rnd() * 10, 0, 1.7f + rnd() * 1.2f, 0.5f + rnd() * 0.3f});
      }
    }
  for (size_t i = 0; i < parts_.size();) {
    Particle& p = parts_[i];
    p.age += (float)dt; p.x += p.vx * (float)dt; p.y += p.vy * (float)dt; p.vx += 3 * (float)dt; p.vy *= 1 - 0.25f * (float)dt;
    if (p.age >= p.life) { parts_[i] = parts_.back(); parts_.pop_back(); } else i++;
  }
}

// ----------------------------------------------------------------------------- HUD
static const char* kindName(EntityKind k) { return proto(k).label; }
static const char* groundName(int g) {
  switch (g) { case G_GRASS: return "GRASSLAND"; case G_DARK_GRASS: return "FOREST FLOOR"; case G_DIRT: return "BARREN DIRT"; case G_SAND: return "SAND"; case G_WATER: return "WATER"; default: return "ROCKY GROUND"; }
}

uint32_t Renderer::mapColour(const World& w, int tx, int ty) {
  const Tile& t = w.tile(tx, ty);
  uint32_t c;
  switch (t.ground) {
    case G_WATER: c = 0xFF1E5088; break; case G_SAND: c = 0xFFC8B478; break; case G_DIRT: c = 0xFF80603E; break;
    case G_ROCK: c = 0xFF70727A; break; case G_DARK_GRASS: c = 0xFF2A5C32; break; default: c = 0xFF4A8036; }
  if (t.oil) c = 0xFF2A1840;
  if (t.ore == I_IRON_ORE) c = 0xFF9CB0D8; else if (t.ore == I_COPPER_ORE) c = 0xFFE0804A; else if (t.ore == I_COAL) c = 0xFF181820; else if (t.ore == I_STONE) c = 0xFFD8C898;
  { const float pv = w.pollutionAt(tx, ty); if (pv > 1) { const int a = (int)std::min(150.0f, pv * 0.8f); c = 0xFF000000 | ((((c >> 16) & 255) * (255 - a) + 220 * a) / 255) << 16 | ((((c >> 8) & 255) * (255 - a) + 60 * a) / 255) << 8 | (((c & 255) * (255 - a) + 60 * a) / 255); } }
  if (t.ent >= 0) c = w.entities()[t.ent].kind == E_NEST ? 0xFFFF2090 : isBelt(w.entities()[t.ent].kind) ? 0xFFE6BE34 : 0xFFFFFFFF;
  return c;
}

void Renderer::drawMinimap(const World& w, const View& v, int camX, int camY, int x, int y) {
  int W = std::min(w.width(), 256), H = std::min(w.height(), 256);
  if ((frameNo_ % 20) == 0) {
    for (int ty = 0; ty < H; ty++)
      for (int tx = 0; tx < W; tx++) {
        const uint32_t c = mapColour(w, tx, ty);
        miniPx_[ty * 256 + tx] = c;
      }
    SDL_UpdateTexture(mini_, nullptr, miniPx_.data(), 256 * 4);
  }
  SDL_Rect src{0, 0, W, H}, dst{x, y, W, H};
  SDL_RenderCopy(rd_, mini_, &src, &dst);
  SDL_SetRenderDrawColor(rd_, 255, 255, 255, 220);
  SDL_Rect vr{x + camX / TILE_PX, y + camY / TILE_PX, (int)(SCREEN_W / zoomCur_ / TILE_PX), (int)(SCREEN_H / zoomCur_ / TILE_PX)};
  SDL_RenderDrawRect(rd_, &vr);
  if ((int)(time_ * 3) & 1) { SDL_Rect cur{x + v.curX - 1, y + v.curY - 1, 3, 3}; SDL_SetRenderDrawColor(rd_, 255, 80, 60, 255); SDL_RenderFillRect(rd_, &cur); }
  { SDL_Rect me{x + (int)w.player.x - 2, y + (int)w.player.y - 2, 5, 5}; SDL_SetRenderDrawColor(rd_, 20, 20, 20, 255); SDL_RenderFillRect(rd_, &me);
    SDL_Rect me2{me.x + 1, me.y + 1, 3, 3}; SDL_SetRenderDrawColor(rd_, 255, 170, 40, 255); SDL_RenderFillRect(rd_, &me2); }
}

void Renderer::drawMap(const World& w, const View& v) {
  const int W = std::min(w.width(), 256), H = std::min(w.height(), 256);
  if ((frameNo_ % 10) == 0 || frameNo_ < 3) {
    for (int ty = 0; ty < H; ty++) for (int tx = 0; tx < W; tx++) bigPx_[ty * 256 + tx] = mapColour(w, tx, ty);
    SDL_UpdateTexture(big_, nullptr, bigPx_.data(), 256 * 4);
  }
  fill(0, 0, SCREEN_W, SCREEN_H, SDL_Color{6, 9, 14, 235});
  const int sc = std::max(1, (SCREEN_H - 90) / H), mw = W * sc, mh = H * sc, mx = 36, my = (SCREEN_H - mh) / 2 + 8;
  panel(mx - 8, my - 8, mw + 16, mh + 16);
  SDL_Rect src{0, 0, W, H}, dst{mx, my, mw, mh};
  SDL_RenderCopy(rd_, big_, &src, &dst);
  auto dot = [&](float tx, float ty, int s, SDL_Color c) { fill(mx + (int)(tx * sc) - s / 2, my + (int)(ty * sc) - s / 2, s, s, c); };
  for (const Train& tr : w.trains()) for (int i = 0; i < (int)tr.cars.size(); i++) { const CarPose cp = w.carPose(tr, i); dot(cp.x, cp.y, std::max(2, sc), i == 0 ? SDL_Color{120, 220, 255, 255} : SDL_Color{80, 160, 200, 255}); }
  for (const Enemy& e : w.enemies()) dot(e.x, e.y, 2, SDL_Color{255, 70, 70, 255});
  // camera view and cursor
  SDL_SetRenderDrawColor(rd_, 255, 255, 255, 190);
  SDL_Rect vr{mx + (int)(mapView_.x * sc), my + (int)(mapView_.y * sc), (int)(mapView_.w * sc), (int)(mapView_.h * sc)}; SDL_RenderDrawRect(rd_, &vr);
  if ((int)(time_ * 3) & 1) dot(w.player.x, w.player.y, std::max(5, sc + 2), SDL_Color{255, 170, 40, 255});
  SDL_SetRenderDrawColor(rd_, 255, 80, 60, 255);
  SDL_Rect cr{mx + v.mapX * sc - 3, my + v.mapY * sc - 3, sc + 6, sc + 6}; SDL_RenderDrawRect(rd_, &cr);
  // side panel
  const int px = mx + mw + 22, pw = SCREEN_W - px - 24;
  panel(px, my - 8, pw, mh + 16);
  SDL_Color white{232, 238, 246, 255}, dim{150, 168, 188, 255}, gold{255, 214, 96, 255};
  char buf[96]; int ty = my + 6;
  text(px + 12, ty, "MAP", 3, gold); ty += 34;
  std::snprintf(buf, sizeof buf, "YOU  %d, %d", (int)w.player.x, (int)w.player.y); text(px + 12, ty, buf, 2, white); ty += 22;
  std::snprintf(buf, sizeof buf, "CURSOR  %d, %d", v.mapX, v.mapY); text(px + 12, ty, buf, 2, white); ty += 22;
  const Tile& ct = w.tile(std::clamp(v.mapX, 0, w.width() - 1), std::clamp(v.mapY, 0, w.height() - 1));
  std::snprintf(buf, sizeof buf, "%s", ct.ent >= 0 ? kindName(w.entities()[ct.ent].kind) : ct.oil ? "CRUDE OIL" : ct.ore != I_NONE ? itemDef(ct.ore).name : groundName(ct.ground)); text(px + 12, ty, buf, 2, gold); ty += 22;
  std::snprintf(buf, sizeof buf, "POLLUTION %.0f", w.pollutionAt(std::clamp(v.mapX, 0, w.width() - 1), std::clamp(v.mapY, 0, w.height() - 1))); text(px + 12, ty, buf, 1, dim); ty += 20;
  struct Key { uint32_t c; const char* n; } keys[] = {{0xFF9CB0D8, "IRON"}, {0xFFE0804A, "COPPER"}, {0xFF181820, "COAL"}, {0xFFD8C898, "STONE"}, {0xFF2A1840, "OIL"}, {0xFFFF2090, "ENEMY NEST"}, {0xFFE6BE34, "BELT"}, {0xFFFFFFFF, "BUILDING"}};
  for (auto& k : keys) { fill(px + 12, ty, 10, 10, SDL_Color{(Uint8)(k.c >> 16), (Uint8)(k.c >> 8), (Uint8)k.c, 255}); text(px + 30, ty + 1, k.n, 1, dim); ty += 15; }
  fill(px + 12, ty, 10, 10, SDL_Color{120, 220, 255, 255}); text(px + 30, ty + 1, "TRAIN", 1, dim); ty += 15;
  fill(px + 12, ty, 10, 10, SDL_Color{255, 70, 70, 255}); text(px + 30, ty + 1, "CRAWLER", 1, dim); ty += 15;
  fill(px + 12, ty, 10, 10, SDL_Color{220, 60, 60, 160}); text(px + 30, ty + 1, "POLLUTION", 1, dim); ty += 22;
  text(px + 12, ty, "ARROWS / DPAD  MOVE CURSOR", 1, white); ty += 13;
  text(px + 12, ty, "A  LOOK HERE (FREE CAMERA)", 1, white); ty += 13;
  text(px + 12, ty, "B / M  CLOSE", 1, white);
}

void Renderer::drawInspect(const World& w, const View& v, int x, int y, int ww, int hh) {
  panel(x, y, ww, hh);
  const Tile& t = w.tile(v.curX, v.curY);
  char buf[96];
  SDL_Color white{232, 238, 246, 255}, dim{150, 168, 188, 255}, gold{255, 214, 96, 255};
  const Entity* e = w.entityAt(v.curX, v.curY);
  int ty = y + 8;
  { int ti = -1, ci = -1;
    if (const Entity* car = w.carAt(v.curX, v.curY, &ti, &ci)) {   // a train car under the cursor
      const Train& tr = w.trains()[ti];
      text(x + 10, ty, kindName(car->kind), 2, white); ty += 20;
      SDL_Color sc2 = tr.state == TS_RUNNING ? SDL_Color{90, 235, 120, 255} : tr.state == TS_DOCKED ? SDL_Color{110, 190, 255, 255} : (tr.state == TS_NO_FUEL || tr.state == TS_NO_PATH) ? SDL_Color{230, 70, 60, 255} : SDL_Color{240, 190, 60, 255};
      fill(x + 10, ty + 3, 8, 8, sc2); text(x + 24, ty, trainStateName(tr.state), 2, sc2); ty += 20;
      std::snprintf(buf, sizeof buf, "TRAIN %d  %d CARS  %.0f TILES/S", tr.id, (int)tr.cars.size(), tr.speed * TICKS_PER_SEC); text(x + 10, ty, buf, 1, dim); ty += 12;
      std::snprintf(buf, sizeof buf, "SCHEDULE %s  NEXT STOP %d  LAST %d", trainModeName(tr.mode), tr.target, tr.lastStation); text(x + 10, ty, buf, 1, gold); ty += 12;
      if (car->kind == E_LOCOMOTIVE) { std::snprintf(buf, sizeof buf, "FUEL %.0f MJ  +%d COAL  A: FUEL / MODE", car->fuelMJ, car->inv[0].n); text(x + 10, ty, buf, 1, dim); }
      else { int n = 0; for (int i = 0; i < car->nInv; i++) n += car->inv[i].n; std::snprintf(buf, sizeof buf, "CARGO %d ITEMS  A: LOOT", n); text(x + 10, ty, buf, 1, dim); }
      return;
    }
  }
  if (!e) {
    text(x + 10, ty, groundName(t.ground), 2, white); ty += 20;
    if (t.ore != I_NONE && t.oreAmount) {
      SDL_Rect d{x + 10, ty, 20, 20}; SDL_RenderCopy(rd_, art_.itemUI[t.ore], nullptr, &d);
      std::snprintf(buf, sizeof buf, "%s", itemDef(t.ore).name); text(x + 36, ty + 3, buf, 2, gold); ty += 24;
      std::snprintf(buf, sizeof buf, "%u REMAINING", t.oreAmount); text(x + 10, ty, buf, 2, dim);
    } else if (t.oil) { text(x + 10, ty, "CRUDE OIL", 2, gold); ty += 20; std::snprintf(buf, sizeof buf, "YIELD %d%%  10/S AT 100%%", t.oil); text(x + 10, ty, buf, 1, dim); }
    else if (t.deco >= DECO_TREE_A && t.deco <= DECO_TREE_C) text(x + 10, ty, "TREE", 2, dim);
    else text(x + 10, ty, "NO RESOURCES", 2, dim);
    return;
  }
  text(x + 10, ty, kindName(e->kind), 2, white); ty += 20;
  if (e->hp > 0 && e->hp < 1e8f) { std::snprintf(buf, sizeof buf, "HEALTH %d/%d", (int)e->hp, (int)maxHp(e->kind)); text(x + 10, ty, buf, 1, e->hp < maxHp(e->kind) ? SDL_Color{240, 150, 90, 255} : dim); ty += 12; }
  { float pv = w.pollutionAt(v.curX, v.curY); if (pv > 1 || e->kind == E_NEST) { std::snprintf(buf, sizeof buf, "POLLUTION HERE %.0f", pv); text(x + 10, ty, buf, 1, SDL_Color{220, 130, 120, 255}); ty += 12; } }
  const char* status = "IDLE"; SDL_Color sc{240, 190, 60, 255};
  switch (e->kind) {
    case E_BURNER_DRILL: case E_FURNACE: case E_ASSEMBLER: case E_ELECTRIC_DRILL: case E_ELECTRIC_FURNACE:
    case E_PUMPJACK: case E_BOILER: case E_OFFSHORE_PUMP: case E_STEAM_ENGINE: case E_REFINERY: case E_CHEM_PLANT:
      status = statusName(e->status);
      sc = e->status == MS_WORKING ? SDL_Color{90, 235, 120, 255}
         : (e->status == MS_NO_FUEL || e->status == MS_NO_ORE || e->status == MS_NO_RECIPE || e->status == MS_NO_POWER) ? SDL_Color{230, 70, 60, 255} : SDL_Color{240, 190, 60, 255};
      break;
    case E_FILTER_INSERTER:
      if (e->filter == I_NONE) { status = "NO FILTER - PRESS A"; sc = {230, 70, 60, 255}; break; }
      std::snprintf(buf, sizeof buf, "%s %s", e->hand != I_NONE ? "MOVING" : "WAITING", itemDef(e->filter).name); status = buf; sc = e->hand != I_NONE ? SDL_Color{90, 235, 120, 255} : SDL_Color{170, 190, 210, 255}; break;
    case E_INSERTER: case E_LONG_INSERTER: case E_FAST_INSERTER: if (e->hand != I_NONE) { status = "MOVING"; sc = {90, 235, 120, 255}; } else status = "WAITING"; break;
    case E_BELT: case E_FAST_BELT: case E_EXPRESS_BELT: case E_UNDERGROUND: case E_SPLITTER: std::snprintf(buf, sizeof buf, "%d ITEMS  L%d R%d", e->beltCount(), e->beltN[0], e->beltN[1]); status = buf; sc = {170, 190, 210, 255}; break;
    case E_TRAIN_STOP: std::snprintf(buf, sizeof buf, "STATION %d  A: CHANGE", e->station); status = buf; sc = {110, 190, 255, 255}; break;
    case E_RAIL: status = "TRACK"; sc = {170, 190, 210, 255}; break;
    case E_GUN_TURRET: std::snprintf(buf, sizeof buf, "%s  AMMO %d", e->working ? "FIRING" : "READY", e->inv[0].n); status = buf; sc = e->inv[0].n || e->mineProgress > 0 ? SDL_Color{90, 235, 120, 255} : SDL_Color{230, 70, 60, 255}; break;
    case E_ARTILLERY: std::snprintf(buf, sizeof buf, "%s  SHELLS %d  RANGE 60", e->working ? "FIRING" : "READY", e->inv[0].n); status = buf; sc = e->inv[0].n ? SDL_Color{90, 235, 120, 255} : SDL_Color{230, 70, 60, 255}; break;
    case E_LAB: {
      const auto& T = techs();
      if (w.curTech < 0) { status = "NO RESEARCH SELECTED (G)"; sc = {240, 190, 60, 255}; }
      else { std::snprintf(buf, sizeof buf, "%s  %s", T[w.curTech].name, statusName(e->status)); status = buf; sc = e->status == MS_WORKING ? SDL_Color{90, 235, 120, 255} : SDL_Color{240, 190, 60, 255}; }
    } break;
    case E_BEACON: status = e->working ? "TRANSMITTING (RANGE 3)" : e->status == MS_NO_POWER ? "NO POWER" : "NO MODULES"; sc = e->working ? SDL_Color{90, 235, 120, 255} : SDL_Color{240, 190, 60, 255}; break;
    case E_SILO: {
      if (e->siloState == 1) std::snprintf(buf, sizeof buf, "COUNTDOWN %d", (LAUNCH_COUNTDOWN_TICKS - (int)e->siloTimer) / 60 + 1);
      else if (e->siloState == 2) std::snprintf(buf, sizeof buf, "ASCENT");
      else std::snprintf(buf, sizeof buf, "PARTS %d/%d  SATELLITE %s%s", e->inv[0].n, ROCKET_PARTS_NEEDED, e->inv[1].n ? "YES" : "NO", e->inv[0].n >= ROCKET_PARTS_NEEDED ? "  A: LAUNCH" : "");
      status = buf; sc = e->siloState ? SDL_Color{90, 235, 120, 255} : e->inv[0].n >= ROCKET_PARTS_NEEDED ? SDL_Color{240, 190, 60, 255} : SDL_Color{170, 190, 210, 255};
    } break;
    case E_WALL: status = "BARRIER"; sc = {170, 190, 210, 255}; break;
    case E_NEST: status = "SPAWNS CRAWLERS FROM POLLUTION"; sc = {230, 90, 150, 255}; break;
    case E_CHEST: status = "STORAGE"; sc = {170, 190, 210, 255}; break;
    default: break;
  }
  if (proto(e->kind).power == PW_CONSUMER && e->status == MS_NO_POWER) { status = "NO POWER"; sc = {230, 70, 60, 255}; }
  else if (proto(e->kind).power == PW_CONSUMER && e->status == MS_LOW_POWER) { status = "LOW POWER"; sc = {240, 190, 60, 255}; }
  fill(x + 10, ty + 3, 8, 8, sc); text(x + 24, ty, status, 2, sc); ty += 20;
  if (proto(e->kind).power != PW_NONE) {
    if (const World::NetInfo* ni = w.netOf(*e)) {
      std::snprintf(buf, sizeof buf, "GRID %d POLES  %.0f/%.0f KW", ni->poles, ni->demandKW, ni->supplyKW); text(x + 10, ty, buf, 1, dim); ty += 12;
      std::snprintf(buf, sizeof buf, "SATISFACTION %d%%%s", (int)(ni->satisfaction * 100 + 0.5f), ni->capacityMJ > 0 ? "" : ""); text(x + 10, ty, buf, 1, dim); ty += 12;
      if (ni->capacityMJ > 0) { std::snprintf(buf, sizeof buf, "STORED %.1f/%.0f MJ", ni->storedMJ, ni->capacityMJ); text(x + 10, ty, buf, 1, dim); ty += 12; }
    } else if (proto(e->kind).power != PW_POLE) { text(x + 10, ty, "NOT IN ANY POLE AREA", 1, dim); ty += 12; }
  }
  if (isCrafter(e->kind) && e->recipe) { text(x + 10, ty, e->recipe->name, 1, gold); ty += 12; }
  if (moduleBase(e->kind) >= 0 && (e->modSpeed != 0 || e->modProd != 0 || e->modEnergy != 1.0f)) {
    std::snprintf(buf, sizeof buf, "SPEED %+d%%  ENERGY %+d%%%s", (int)std::lround(e->modSpeed * 100), (int)std::lround((e->modEnergy - 1) * 100), e->modProd > 0 ? "  PROD +" : "");
    if (e->modProd > 0) std::snprintf(buf + std::strlen(buf), 16, "%d%%", (int)std::lround(e->modProd * 100));
    text(x + 10, ty, buf, 1, SDL_Color{190, 140, 255, 255}); ty += 12;
  }
  else if (isCrafter(e->kind)) { text(x + 10, ty, "NO RECIPE - PRESS A", 1, gold); ty += 12; }
  if (e->kind == E_PUMPJACK) { std::snprintf(buf, sizeof buf, "OIL SPOT %d%%", w.tile(e->x + 1, e->y + 1).oil); text(x + 10, ty, buf, 1, dim); ty += 12; }
  if (const FluidDef* fd = fluidDef(e->kind)) {
    for (int b = 0; b < fd->nBox; b++) {
      int cap = w.fluidCap(*e, b); if (cap <= 0 && !e->fl[b]) continue;
      FluidId ff = e->ft[b] ? (FluidId)e->ft[b] : w.fluidFilter(*e, b);
      std::snprintf(buf, sizeof buf, "%s %d/%d", ff ? fluidInfo(ff).name : "EMPTY", e->fl[b] / 1000, cap / 1000);
      uint32_t c = fluidInfo(ff).rgb; fill(x + 10, ty + 1, 8, 7, ff ? SDL_Color{(Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255} : SDL_Color{60, 66, 80, 255});
      text(x + 24, ty, buf, 1, white); ty += 12;
    }
  }
  if (isFurnace(e->kind) || isCrafter(e->kind)) {
    float need = e->recipe ? e->recipe->timeSec : 1.0f; float frac = e->progress / (e->kind == E_ASSEMBLER ? need : need);
    fill(x + 10, ty, ww - 20, 7, SDL_Color{30, 38, 50, 255}); fill(x + 10, ty, (int)((ww - 20) * std::min(1.0f, frac)), 7, SDL_Color{90, 200, 255, 255}); ty += 12;
  }
  int shown = 0;
  for (int i = 0; i < e->nInv && shown < 3; i++) {
    if (!e->inv[i].n) continue;
    SDL_Rect d{x + 10, ty, 20, 20}; SDL_RenderCopy(rd_, art_.itemUI[e->inv[i].item], nullptr, &d);
    std::snprintf(buf, sizeof buf, "%s X%d", itemDef(e->inv[i].item).name, e->inv[i].n); text(x + 36, ty + 3, buf, 2, white);
    ty += 22; shown++;
  }
  if (e->kind == E_BURNER_DRILL || e->kind == E_FURNACE) {
    if (e->fuelMJ > 0 || shown == 0) { std::snprintf(buf, sizeof buf, "FUEL %.1f MJ", e->fuelMJ); text(x + 10, ty, buf, 2, dim); }
  }
}

void Renderer::drawHud(const World& w, const View& v, int camX, int camY) {
  SDL_Color white{232, 238, 246, 255}, dim{150, 168, 188, 255}, gold{255, 214, 96, 255};
  // hotbar
  int hbx = 12, hby = 12, slot = 46;
  const int hbBase = (v.sel / kHotbarPage) * kHotbarPage, hbN = std::min(kHotbarPage, kHotbarCount - hbBase);
  panel(hbx, hby, kHotbarPage * (slot + 4) + 8, slot + 8 + 26);
  for (int hi = 0; hi < hbN; hi++) {
    const int i = hbBase + hi;
    int sx = hbx + 6 + hi * (slot + 4), sy = hby + 6;
    fill(sx, sy, slot, slot, i == v.sel ? SDL_Color{52, 62, 78, 255} : SDL_Color{26, 32, 42, 255});
    if (i == v.sel) { SDL_SetRenderDrawColor(rd_, 255, 214, 96, 255); SDL_Rect r{sx - 1, sy - 1, slot + 2, slot + 2}; SDL_RenderDrawRect(rd_, &r); SDL_Rect r2{sx, sy, slot, slot}; SDL_RenderDrawRect(rd_, &r2); }
    Entity g; g.kind = kHotbar[i].kind; g.dir = D_E; g.x = 1; g.y = 1; g.alive = true;
    int px = sx + (slot - 32) / 2, py = sy + (slot - 32) / 2;
    if (isBelt(g.kind)) { SDL_Rect d{px, py, 32, 32}; Uint8 tr, tg, tb; tierTint(g.kind, tr, tg, tb); SDL_Texture* bt = art_.beltStraight[(int)(w.tick() & 15)]; SDL_SetTextureColorMod(bt, tr, tg, tb); SDL_RenderCopy(rd_, bt, nullptr, &d); SDL_SetTextureColorMod(bt, 255, 255, 255); beltOverlay(g.kind, D_E, 0, px, py, 255); }
    else drawEntity(w, g, px, py, 1.0f, true, 1.0f);
    int have = w.player.inv.count(itemForEntity(kHotbar[i].kind));
    if (!have) fill(sx, sy, slot, slot, SDL_Color{10, 12, 16, 150});
    char n[2] = {(char)(hi < 9 ? '1' + hi : '0'), 0}; text(sx + 3, sy + 3, n, 1, i == v.sel ? gold : dim);
    char cb[16]; std::snprintf(cb, sizeof cb, "%d", have);
    text(sx + slot - 3 - textW(cb, 2), sy + slot - 16, cb, 2, have ? white : SDL_Color{240, 100, 90, 255});
  }
  { char buf[64]; std::snprintf(buf, sizeof buf, "%s", proto(kHotbar[v.sel].kind).label); text(hbx + 8, hby + slot + 16, buf, 2, gold);
    std::snprintf(buf, sizeof buf, "FACING %s", kDirName[v.rot & 3]); text(hbx + 8 + textW(proto(kHotbar[v.sel].kind).label, 2) + 14, hby + slot + 16, buf, 2, dim);
    if (kHotbarCount > kHotbarPage) {   // page indicator at the right end of the hotbar panel
      char pg[24]; std::snprintf(pg, sizeof pg, "PAGE %d/%d", v.sel / kHotbarPage + 1, (kHotbarCount + kHotbarPage - 1) / kHotbarPage);
      text(hbx + kHotbarPage * (slot + 4) + 2 - textW(pg, 2), hby + slot + 16, pg, 2, gold);
    } }
  // production stats
  {
    int rows = 0; for (int i = 1; i < I_COUNT; i++) if (w.produced[i] || w.consumed[i]) rows++;
    int pw = 236, ph = 34 + std::max(1, rows) * 24;
    int px = SCREEN_W - pw - 12, py = 12;
    panel(px, py, pw, ph);
    text(px + 10, py + 9, "PRODUCTION", 2, gold);
    int ry = py + 32;
    if (!rows) text(px + 10, ry + 4, "NOTHING YET", 2, dim);
    for (int i = 1; i < I_COUNT; i++) if (w.produced[i] || w.consumed[i]) {
      SDL_Rect d{px + 10, ry, 20, 20}; SDL_RenderCopy(rd_, art_.itemUI[i], nullptr, &d);
      char buf[48]; std::snprintf(buf, sizeof buf, "%llu", (unsigned long long)w.produced[i]);
      text(px + 36, ry + 3, itemDef((ItemId)i).name, 1, dim); text(px + pw - 10 - textW(buf, 2), ry + 3, buf, 2, white);
      if (w.consumed[i]) { char cb[32]; std::snprintf(cb, sizeof cb, "USED %llu", (unsigned long long)w.consumed[i]); text(px + 36, ry + 13, cb, 1, SDL_Color{240, 150, 90, 255}); }
      ry += 24;
    }
  }
  drawResearchHud(w);
  drawLaunchHud(w);
  // clock
  {
    int s = (int)(w.tick() / TICKS_PER_SEC); char buf[48];
    std::snprintf(buf, sizeof buf, "%02d:%02d:%02d  %d FPS", s / 3600, s / 60 % 60, s % 60, (int)(v.fps + 0.5f));
    int tw = textW(buf, 2) + 20; panel(SCREEN_W / 2 - tw / 2, 12, tw, 28); text(SCREEN_W / 2 - tw / 2 + 10, 19, buf, 2, white);
  }
  if (v.camMode == CAM_FREE) { const char* l = "FREE CAMERA"; int tw = textW(l, 2) + 20; panel(SCREEN_W / 2 - tw / 2, 46, tw, 28); text(SCREEN_W / 2 - tw / 2 + 10, 53, l, 2, gold); }
  if (v.zoom != 1.0f) { char zb[24]; std::snprintf(zb, sizeof zb, "ZOOM %.1fX", v.zoom); text(hbx + 8, hby + slot + 36, zb, 1, dim); }
  // health + hand-craft queue
  {
    const Player& pl = w.player;
    int bx = hbx, by = hby + slot + 8 + 26 + 8;
    fill(bx, by, 150, 10, SDL_Color{12, 14, 20, 220});
    fill(bx + 1, by + 1, (int)(148 * pl.health / pl.maxHealth), 8, SDL_Color{110, 220, 120, 255});
    if (pl.queueN) {
      int qy = SCREEN_H - 12 - 30 - 8 - 34, qw = 12 + pl.queueN * 28 + 120;
      panel(12, qy, qw, 34);
      for (int i = 0; i < pl.queueN; i++) { SDL_Rect d{20 + i * 28, qy + 7, 20, 20}; SDL_RenderCopy(rd_, art_.itemUI[pl.queue[i].r->out[0].item], nullptr, &d); }
      float frac = pl.queue[0].t / pl.queue[0].r->timeSec;
      fill(20 + pl.queueN * 28 + 4, qy + 13, 100, 8, SDL_Color{30, 38, 50, 255}); fill(20 + pl.queueN * 28 + 4, qy + 13, (int)(100 * std::min(1.0f, frac)), 8, SDL_Color{90, 200, 255, 255});
    }
  }
  // minimap + inspector
  int mw = std::min(w.width(), 256), mh = std::min(w.height(), 256);
  int mx = SCREEN_W - mw - 18, my = SCREEN_H - mh - 18;
  panel(mx - 6, my - 6, mw + 12, mh + 12);
  drawMinimap(w, v, camX, camY, mx, my);
  drawInspect(w, v, mx - 6 - 12 - 300, SCREEN_H - 12 - 118, 300, 118);
  // control hints
  {
    const char* hint = "A BUILD  B REMOVE  X MINE  Y CRAFT  SEL BAG";
    int tw = textW(hint, 2) + 20; panel(12, SCREEN_H - 12 - 30, tw, 30); text(22, SCREEN_H - 12 - 30 + 8, hint, 2, dim);
  }
}

// ----------------------------------------------------------------------------- engineer
void Renderer::drawPlayer(const World& w, int camX, int camY) {
  const Player& p = w.player;
  const float PI4 = 0.78539816f;
  int d = ((int)std::lround(p.facing / PI4) % 8 + 8) % 8;
  const bool run = p.moving && std::hypot(p.vx, p.vy) > PLAYER_SPEED_TPS / TICKS_PER_SEC * 1.15f;
  int frame = p.moving ? ((int)(p.walkPhase * 0.5f)) & 3 : 0;
  SDL_Texture* t = art_.player[d][frame];
  // idle breathing: the whole figure dips one pixel in a slow cycle; mining adds a working jitter; running leans into the move
  int bob = 0;
  if (!p.moving) bob = std::sin(time_ * 2.6) > 0.55 ? 1 : 0;
  if (p.mining) bob = (int)(time_ * 24) & 1;
  const double lean = run ? (p.vx > 0.01f ? 7.0 : p.vx < -0.01f ? -7.0 : 0.0) : 0.0;
  SDL_Rect dst{(int)std::lround(p.x * TILE_PX) - 16 - camX, (int)std::lround(p.y * TILE_PX) - 22 - camY + bob, texW(t), texH(t) - bob};
  Uint8 al = 255; if (p.invuln > 0) al = ((p.invuln / 5) & 1) ? 110 : 255;   // flicker while protected after a respawn
  const bool hurt = w.tick() - p.hurtTick < 12 && p.hurtTick > 0;
  SDL_SetTextureAlphaMod(t, al); if (hurt) SDL_SetTextureColorMod(t, 255, 110, 110);
  SDL_Point pivot{16, 22};
  SDL_RenderCopyEx(rd_, t, nullptr, &dst, lean, &pivot, SDL_FLIP_NONE);
  SDL_SetTextureAlphaMod(t, 255); SDL_SetTextureColorMod(t, 255, 255, 255);
  if (run && ((int)(time_ * 30) & 1)) {   // dust puffs at the heels
    SDL_Rect s{(int)std::lround(p.x * TILE_PX) - camX - (int)(std::cos(p.facing) * 8) - 3, (int)std::lround(p.y * TILE_PX) - camY - (int)(std::sin(p.facing) * 5) - 1, 6, 4};
    SDL_SetTextureAlphaMod(art_.smoke, 90); SDL_RenderCopy(rd_, art_.smoke, nullptr, &s); SDL_SetTextureAlphaMod(art_.smoke, 255);
  }
}

// The collapsed engineer (rotated, fading) where they died, and a ring of light where they come back.
void Renderer::drawCorpse(const World& w, int camX, int camY) {
  if (corpseAge_ < 2.5) {
    SDL_Texture* t = art_.player[2][0];
    const float f = (float)std::min(1.0, corpseAge_ / 0.35), fade = corpseAge_ < 1.6 ? 1.0f : (float)(1.0 - (corpseAge_ - 1.6) / 0.9);
    SDL_Rect dst{(int)std::lround(corpseX_ * TILE_PX) - 16 - camX, (int)std::lround(corpseY_ * TILE_PX) - 22 - camY, texW(t), texH(t)};
    SDL_Point pivot{16, 22};
    SDL_SetTextureAlphaMod(t, (Uint8)(255 * std::max(0.0f, fade))); SDL_SetTextureColorMod(t, 255, (Uint8)(255 - 110 * f), (Uint8)(255 - 110 * f));
    SDL_RenderCopyEx(rd_, t, nullptr, &dst, 82.0 * f, &pivot, SDL_FLIP_NONE);
    SDL_SetTextureAlphaMod(t, 255); SDL_SetTextureColorMod(t, 255, 255, 255);
  }
  if (spawnAge_ < 1.0 && w.player.deaths > 0) {
    const float f = (float)spawnAge_, r = 10 + 38 * f;
    SDL_Rect g{(int)std::lround(w.player.x * TILE_PX) - camX - (int)r, (int)std::lround(w.player.y * TILE_PX) - camY - (int)r - 6, (int)(2 * r), (int)(2 * r)};
    SDL_SetTextureColorMod(art_.glow, 120, 200, 255); SDL_SetTextureAlphaMod(art_.glow, (Uint8)(210 * (1 - f)));
    SDL_RenderCopy(rd_, art_.glow, nullptr, &g);
    SDL_SetTextureColorMod(art_.glow, 255, 255, 255); SDL_SetTextureAlphaMod(art_.glow, 255);
  }
}

void Renderer::drawMiningFx(const World& w, double dt, int camX, int camY) {
  const Player& p = w.player;
  float ts = (float)TILE_PX;
  if (p.mining) {
    float hx = p.x * ts + std::cos(p.facing) * 9, hy = p.y * ts - 10 + std::sin(p.facing) * 6;
    float tx = (p.mineX + 0.5f) * ts, ty = (p.mineY + 0.5f) * ts;
    float pulse = 0.6f + 0.4f * std::sin((float)time_ * 40);
    SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_ADD);
    for (int k = -1; k <= 1; k++) {
      int a = k == 0 ? (int)(230 * pulse) : (int)(70 * pulse);
      SDL_SetRenderDrawColor(rd_, 255, k == 0 ? 210 : 90, k == 0 ? 160 : 40, a);
      float nx = -(ty - hy), ny = tx - hx, nl = std::hypot(nx, ny) + 0.001f;
      SDL_RenderDrawLine(rd_, (int)(hx - camX + nx / nl * k), (int)(hy - camY + ny / nl * k), (int)(tx - camX), (int)(ty - camY));
    }
    // spark burst at the impact point, tinted by what is being mined
    const Tile& t = w.tile(p.mineX, p.mineY);
    uint8_t cr = 255, cg = 190, cb = 90;
    if (t.deco >= DECO_TREE_A && t.deco <= DECO_TREE_C) { cr = 150; cg = 220; cb = 90; }
    else if (t.ore == I_IRON_ORE) { cr = 170; cg = 200; cb = 255; } else if (t.ore == I_COPPER_ORE) { cr = 255; cg = 150; cb = 80; }
    else if (t.ore == I_STONE || t.deco == DECO_BOULDER) { cr = 230; cg = 220; cb = 190; }
    for (int i = 0; i < 2 && sparks_.size() < 200; i++) {
      float a = rnd() * 6.2831853f, sp = 30 + rnd() * 70;
      sparks_.push_back({tx + (rnd() - 0.5f) * 8, ty + (rnd() - 0.5f) * 8, std::cos(a) * sp, std::sin(a) * sp - 40, 0, 0.35f + rnd() * 0.3f, cr, cg, cb});
    }
    // progress bar over the target tile
    float frac = std::min(1.0f, p.mineProgress / std::max(0.01f, p.mineNeed));
    SDL_Rect bg{(int)(tx - camX) - 13, (int)(ty - camY) - 24, 26, 5};
    fill(bg.x, bg.y, bg.w, bg.h, SDL_Color{10, 12, 16, 220});
    fill(bg.x + 1, bg.y + 1, (int)(24 * frac), 3, SDL_Color{255, 214, 96, 255});
  }
  SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_ADD);
  for (size_t i = 0; i < sparks_.size();) {
    Spark& s = sparks_[i];
    s.age += (float)dt; s.x += s.vx * (float)dt; s.y += s.vy * (float)dt; s.vy += 220 * (float)dt;
    if (s.age >= s.life) { sparks_[i] = sparks_.back(); sparks_.pop_back(); continue; }
    float f = 1 - s.age / s.life;
    SDL_SetRenderDrawColor(rd_, (Uint8)(s.r * f), (Uint8)(s.g * f), (Uint8)(s.b * f), 255);
    SDL_Rect r{(int)s.x - camX, (int)s.y - camY, 2, 2};
    SDL_RenderFillRect(rd_, &r);
    i++;
  }
  SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_BLEND);
}

// ----------------------------------------------------------------------------- overlays
void Renderer::drawToasts(const World& w) {
  const Player& p = w.player;
  const char* msg = nullptr; SDL_Color col{255, 150, 90, 255};
  switch (p.msg) {
    case M_OUT_OF_REACH: msg = "OUT OF REACH"; break;
    case M_BLOCKED: msg = "SOMETHING IS IN THE WAY"; break;
    case M_NO_ITEM: msg = "MISSING ITEM"; break;
    case M_NEEDS_ORE: msg = "DRILLS NEED AN ORE TILE"; break;
    case M_BY_PLAYER: msg = "YOU ARE STANDING THERE"; break;
    case M_INV_FULL: msg = "INVENTORY FULL"; break;
    case M_NOTHING_HERE: msg = "NOTHING HERE"; break;
    case M_CRAFT_NO_INGREDIENTS: msg = "MISSING INGREDIENTS"; break;
    case M_QUEUE_FULL: msg = "CRAFT QUEUE FULL"; break;
    case M_NEEDS_TRACK: msg = "NEEDS TRACK (ROOM BEHIND) / A TRAIN TO JOIN"; break;
    case M_DIED: msg = "YOU WERE KILLED - RESPAWNED AT THE START"; break;
    case M_SILO_PARTS: msg = "THE SILO NEEDS 100 ROCKET PARTS"; break;
    case M_SILO_BUSY: msg = "LAUNCH ALREADY UNDER WAY"; break;
    case M_LAUNCH: msg = "LAUNCH SEQUENCE STARTED"; col = {120, 235, 150, 255}; break;
    case M_LOCKED: msg = "NOT RESEARCHED YET  (G = RESEARCH)"; break;
    case M_NO_MODULE: msg = "NO MODULE TO FIT / NO FREE SLOT"; break;
    case M_MODULE_FITTED: msg = "MODULE FITTED"; col = {120, 235, 150, 255}; break;
    case M_TRAIN_TAIL: msg = "TAKE CARS FROM THE TAIL OF A STOPPED TRAIN"; break;
    default: break;
  }
  if (!msg || w.tick() - p.msgTick > 110) return;
  int a = (int)std::min<uint64_t>(255, (110 - (w.tick() - p.msgTick)) * 6);
  col.a = (Uint8)a;
  int tw = textW(msg, 2) + 24, x = SCREEN_W / 2 - tw / 2, y = SCREEN_H - 112;
  fill(x, y, tw, 30, SDL_Color{20, 12, 10, (Uint8)(a * 210 / 255)});
  fill(x, y, tw, 2, SDL_Color{255, 120, 70, (Uint8)(a * 200 / 255)});
  text(x + 12, y + 8, msg, 2, col);
}

void Renderer::drawInventory(const World& w, const View& v) {
  const Inventory& inv = w.player.inv;
  const int cols = 10, rows = 8, slot = 44, gap = 2;
  int pw = cols * (slot + gap) + 16, ph = rows * (slot + gap) + 16 + 74;
  int px = 40, py = 64;
  fill(0, 0, SCREEN_W, SCREEN_H, SDL_Color{0, 0, 0, 110});
  panel(px, py, pw, ph);
  char buf[96];
  text(px + 12, py + 10, "INVENTORY", 2, SDL_Color{255, 214, 96, 255});
  std::snprintf(buf, sizeof buf, "%d / %d SLOTS", inv.usedSlots(), Inventory::SLOTS);
  text(px + pw - 12 - textW(buf, 2), py + 10, buf, 2, SDL_Color{150, 168, 188, 255});
  int gx = px + 8, gy = py + 36;
  for (int i = 0; i < Inventory::SLOTS; i++) {
    int sx = gx + (i % cols) * (slot + gap), sy = gy + (i / cols) * (slot + gap);
    bool selected = i == v.uiSel;
    fill(sx, sy, slot, slot, selected ? SDL_Color{58, 70, 90, 255} : SDL_Color{26, 32, 42, 255});
    fill(sx, sy, slot, 1, SDL_Color{12, 16, 22, 255}); fill(sx, sy, 1, slot, SDL_Color{12, 16, 22, 255});
    const Stack& st = inv.s[i];
    if (st.n) {
      SDL_Rect d{sx + 2, sy + 2, 40, 40}; SDL_RenderCopy(rd_, art_.itemUI[st.item], nullptr, &d);
      std::snprintf(buf, sizeof buf, "%d", st.n);
      text(sx + slot - 3 - textW(buf, 2), sy + slot - 17, buf, 2, SDL_Color{255, 255, 255, 255});
    }
    if (selected) { SDL_SetRenderDrawColor(rd_, 255, 214, 96, 255); SDL_Rect r{sx - 1, sy - 1, slot + 2, slot + 2}; SDL_RenderDrawRect(rd_, &r); }
  }
  const Stack& cur = inv.s[std::clamp(v.uiSel, 0, Inventory::SLOTS - 1)];
  int iy = gy + rows * (slot + gap) + 6;
  if (cur.n) {
    std::snprintf(buf, sizeof buf, "%s  X%d", itemDef(cur.item).name, cur.n);
    text(px + 12, iy, buf, 2, SDL_Color{232, 238, 246, 255});
    const ItemDef& id = itemDef(cur.item);
    if (id.fuelMJ) { std::snprintf(buf, sizeof buf, "FUEL VALUE %d MJ", id.fuelMJ); text(px + 12, iy + 20, buf, 2, SDL_Color{150, 168, 188, 255}); }
    bool building = cur.item >= I_ITEM_DRILL;
    if (building) text(px + 12, iy + 20, "A SELECTS THIS BUILDING", 2, SDL_Color{150, 168, 188, 255});
  } else text(px + 12, iy, "EMPTY SLOT", 2, SDL_Color{110, 124, 142, 255});
  text(px + pw - 12 - textW("B CLOSE", 2), iy + 40, "B CLOSE", 2, SDL_Color{150, 168, 188, 255});
}

void Renderer::drawCraft(const World& w, const View& v) {
  const Player& p = w.player;
  const auto& hr = handRecipes();
  const int rowH = 40, n = (int)hr.size();
  const int vis = std::min(n, 12);                                   // rows on screen; the list scrolls to follow the selection
  const int first = std::clamp(v.uiSel - vis / 2, 0, n - vis);
  int pw = 700, ph = 46 + vis * rowH + 66, px = 40, py = 48;
  fill(0, 0, SCREEN_W, SCREEN_H, SDL_Color{0, 0, 0, 110});
  panel(px, py, pw, ph);
  text(px + 12, py + 10, "HAND CRAFTING", 2, SDL_Color{255, 214, 96, 255});
  char buf[96];
  std::snprintf(buf, sizeof buf, "QUEUE %d / %d", p.queueN, Player::QUEUE_MAX);
  text(px + pw - 12 - textW(buf, 2), py + 10, buf, 2, SDL_Color{150, 168, 188, 255});
  for (int i = first; i < first + vis; i++) {
    const Recipe& r = *hr[i];
    int ry = py + 36 + (i - first) * rowH; bool sel = i == v.uiSel, unl = w.recipeUnlocked(&r), can = unl && p.canCraft(r);
    fill(px + 6, ry, pw - 12, rowH - 4, sel ? SDL_Color{58, 70, 90, 255} : SDL_Color{24, 30, 40, 255});
    if (sel) { SDL_SetRenderDrawColor(rd_, 255, 214, 96, 255); SDL_Rect rr{px + 6, ry, pw - 12, rowH - 4}; SDL_RenderDrawRect(rd_, &rr); }
    SDL_Rect d{px + 12, ry + 6, 24, 24}; SDL_RenderCopy(rd_, art_.itemUI[r.out[0].item], nullptr, &d);
    std::snprintf(buf, sizeof buf, "%s%s", itemDef(r.out[0].item).name, r.out[0].n > 1 ? "" : "");
    text(px + 44, ry + 11, buf, 2, can ? SDL_Color{232, 238, 246, 255} : SDL_Color{130, 142, 158, 255});
    if (r.out[0].n > 1) { std::snprintf(buf, sizeof buf, "X%d", r.out[0].n); text(px + 44 + textW(itemDef(r.out[0].item).name, 2) + 8, ry + 11, buf, 2, SDL_Color{255, 214, 96, 255}); }
    if (!unl) { text(px + pw - 16 - textW("LOCKED - RESEARCH", 2), ry + 11, "LOCKED - RESEARCH", 2, SDL_Color{230, 110, 90, 255}); continue; }
    int ix = px + pw - 16;
    for (int k = r.nIn - 1; k >= 0; k--) {
      int have = p.inv.count(r.in[k].item);
      SDL_Color c = have >= r.in[k].n ? SDL_Color{110, 230, 140, 255} : SDL_Color{240, 90, 80, 255};
      std::snprintf(buf, sizeof buf, "%d", r.in[k].n);
      int tw = textW(buf, 2); ix -= tw; text(ix, ry + 11, buf, 2, c); ix -= 24;
      SDL_Rect ic{ix, ry + 8, 20, 20}; SDL_RenderCopy(rd_, art_.itemUI[r.in[k].item], nullptr, &ic); ix -= 12;
    }
  }
  if (n > vis) {   // scroll indicator: position in the list, with arrows when more rows hide above / below
    char sb[40]; std::snprintf(sb, sizeof sb, "%c %d/%d %c", first > 0 ? '^' : ' ', std::clamp(v.uiSel, 0, n - 1) + 1, n, first + vis < n ? 'v' : ' ');
    text(px + pw / 2 - textW(sb, 2) / 2, py + 10, sb, 2, SDL_Color{255, 214, 96, 255});
  }
  int fy = py + 36 + vis * rowH + 4;
  if (p.queueN) {
    float frac = p.queue[0].t / p.queue[0].r->timeSec;
    fill(px + 12, fy, pw - 24, 8, SDL_Color{30, 38, 50, 255}); fill(px + 12, fy, (int)((pw - 24) * std::min(1.0f, frac)), 8, SDL_Color{90, 200, 255, 255});
  }
  const Recipe& sr = *hr[std::clamp(v.uiSel, 0, n - 1)];
  std::snprintf(buf, sizeof buf, "TIME %.1f S", sr.timeSec);
  text(px + 12, fy + 16, buf, 2, SDL_Color{150, 168, 188, 255});
  const char* hint = "A CRAFT   X / G RESEARCH   B CLOSE";
  text(px + pw - 12 - textW(hint, 2), fy + 16, hint, 2, SDL_Color{150, 168, 188, 255});
}

// ----------------------------------------------------------------------------- frame
void Renderer::frame(const World& w, const View& v, double dt) {
  frameNo_++; time_ += dt;
  if (zoomCur_ <= 0 || v.snapCamera || frameNo_ == 1) zoomCur_ = v.zoom;
  else { zoomCur_ += (v.zoom - zoomCur_) * (1 - std::exp(-12.0f * (float)dt)); if (std::fabs(zoomCur_ - v.zoom) < 0.004f) zoomCur_ = v.zoom; }   // zoom eases between steps
  const float z = zoomCur_;
  float vw = SCREEN_W / z, vh = SCREEN_H / z;
  float tx = v.camTX - vw / 2, ty = v.camTY - vh / 2;
  { // keep the view inside the map (64 px of sea margin); a map smaller than the view is centred instead
    const float worldW = w.width() * (float)TILE_PX, worldH = w.height() * (float)TILE_PX;
    tx = worldW + 128 <= vw ? (worldW - vw) / 2 : std::clamp(tx, -64.0f, worldW - vw + 64);
    ty = worldH + 128 <= vh ? (worldH - vh) / 2 : std::clamp(ty, -64.0f, worldH - vh + 64);
  }
  if (lastDeaths_ != w.player.deaths) { lastDeaths_ = w.player.deaths; corpseX_ = w.player.deathX; corpseY_ = w.player.deathY; corpseAge_ = 0; spawnAge_ = 0; shake_ = 12; }
  corpseAge_ += dt; spawnAge_ += dt;
  if (w.tick() - w.player.hurtTick < 10 && w.player.hurtTick > 0) shake_ = std::max(shake_, 4.0f);
  shake_ *= std::exp(-9.0f * (float)dt); if (shake_ < 0.2f) shake_ = 0;
  if (v.snapCamera || frameNo_ == 1) { camX_ = tx; camY_ = ty; }
  else { float k = 1 - std::exp((v.camMode == CAM_FREE ? -14.0f : -8.0f) * (float)dt); camX_ += (tx - camX_) * k; camY_ += (ty - camY_) * k; }
  int camX = (int)std::floor(camX_), camY = (int)std::floor(camY_);
  if (shake_ > 0) { camX += (int)std::lround(std::sin((float)time_ * 83.0f) * shake_); camY += (int)std::lround(std::cos((float)time_ * 71.0f) * shake_); }
  mapView_ = SDL_FRect{camX / (float)TILE_PX, camY / (float)TILE_PX, vw / TILE_PX, vh / TILE_PX};
  int x0 = (int)std::floor(camX / (float)TILE_PX), y0 = (int)std::floor(camY / (float)TILE_PX);
  int x1 = (int)std::floor((camX + vw) / TILE_PX), y1 = (int)std::floor((camY + vh) / TILE_PX);

  // bake missing terrain chunks at scale 1
  SDL_RenderSetScale(rd_, 1, 1);
  for (int cy = std::max(0, y0) / CH; cy <= std::min(w.height() - 1, y1) / CH; cy++)
    for (int cx = std::max(0, x0) / CH; cx <= std::min(w.width() - 1, x1) / CH; cx++) {
      Chunk& c = chunks_[cy * 1024 + cx];
      if (!c.tex) bakeChunk(w, cx, cy, c);
    }
  if (chunks_.size() > 72) {  // evict least-recently-used chunk textures
    for (auto it = chunks_.begin(); it != chunks_.end();) {
      if (frameNo_ - it->second.used > 120 && chunks_.size() > 48) { if (it->second.tex) SDL_DestroyTexture(it->second.tex); it = chunks_.erase(it); } else ++it;
    }
  }

  SDL_SetRenderDrawBlendMode(rd_, SDL_BLENDMODE_NONE);
  SDL_SetRenderDrawColor(rd_, 14, 40, 66, 255);
  SDL_RenderClear(rd_);
  SDL_RenderSetScale(rd_, z, z);
  drawTerrain(w, x0, y0, x1, y1, camX, camY);
  drawBelts(w, x0, y0, x1, y1, camX, camY);
  drawProps(w, x0, y0, x1, y1, camX, camY, v);
  updateParticles(dt, w, x0, y0, x1, y1, camX, camY);
  for (const Particle& p : parts_) {
    float t = p.age / p.life, sc = p.size * (0.6f + 1.3f * t), a = (1 - t) * (t < 0.1f ? t * 10 : 1) * 130;
    int sz = (int)(24 * sc);
    SDL_SetTextureAlphaMod(art_.smoke, (Uint8)a);
    int g = (int)(70 + 110 * t); SDL_SetTextureColorMod(art_.smoke, g, g, g + 6);
    SDL_Rect d{(int)p.x - camX - sz / 2, (int)p.y - camY - sz / 2, sz, sz};
    SDL_RenderCopy(rd_, art_.smoke, nullptr, &d);
  }
  drawMiningFx(w, dt, camX, camY);
  SDL_RenderSetScale(rd_, 1, 1);
  { SDL_Rect d{0, 0, SCREEN_W, SCREEN_H}; SDL_RenderCopy(rd_, art_.vignette, nullptr, &d); }
  if (w.tick() - w.player.hurtTick < 24 && w.player.hurtTick > 0) { fill(0, 0, SCREEN_W, SCREEN_H, SDL_Color{200, 20, 20, (Uint8)(110 - (w.tick() - w.player.hurtTick) * 4)}); }
  // pick-up feedback: floating "+N ITEM" whenever the inventory count of something goes up
  {
    for (int i = 1; i < I_COUNT; i++) {
      int c = w.player.inv.count((ItemId)i);
      if (havePrev_ && c > prevCount_[i] && floaters_.size() < 12) {
        Floater f{}; f.x = w.player.x * TILE_PX; f.y = w.player.y * TILE_PX - 30; f.age = 0;
        std::snprintf(f.text, sizeof f.text, "+%d %s", c - prevCount_[i], itemDef((ItemId)i).name); f.col = SDL_Color{150, 240, 150, 255};
        floaters_.push_back(f);
      }
      prevCount_[i] = c;
    }
    havePrev_ = true;
    for (size_t i = 0; i < floaters_.size();) {
      Floater& f = floaters_[i]; f.age += (float)dt;
      if (f.age > 1.4f) { floaters_[i] = floaters_.back(); floaters_.pop_back(); continue; }
      int sx = (int)((f.x - camX) * z) - textW(f.text, 2) / 2, sy = (int)((f.y - camY - f.age * 26) * z) - (int)(i % 3) * 16;
      SDL_Color c = f.col; c.a = (Uint8)(255 * std::min(1.0f, (1.4f - f.age) * 2.5f));
      text(sx, sy, f.text, 2, c); i++;
    }
  }
  if (v.noHud) return;
  drawHud(w, v, camX, camY);
  // label next to the cursor: why a build is refused, or what A will do
  if (v.ui == UI_NONE) {
    const char* lab = nullptr; SDL_Color lc{255, 120, 100, 255};
    if (ghostOnEntity_) { lab = "A INTERACT"; lc = SDL_Color{255, 214, 96, 255}; }
    else switch (ghostStatus_) {
      case World::PLACE_OUT_OF_REACH: lab = "TOO FAR"; break; case World::PLACE_NO_ITEM: lab = "NONE LEFT"; break;
      case World::PLACE_NEEDS_ORE: lab = "NEEDS ORE"; break; case World::PLACE_NEEDS_OIL: lab = "NEEDS OIL SPOT"; break; case World::PLACE_NEEDS_TRACK: lab = isCar(kHotbar[v.sel].kind) && kHotbar[v.sel].kind == E_CARGO_WAGON ? "NEEDS A STOPPED TRAIN" : "NEEDS TRACK + ROOM"; break; case World::PLACE_NEEDS_WATER: lab = "SHORE: WATER BEHIND"; break; case World::PLACE_BLOCKED: lab = "BLOCKED"; break;
      case World::PLACE_BY_PLAYER: lab = "MOVE AWAY"; break; default: break; }
    if (lab) { int sx = (int)((ghostX_ * TILE_PX - camX) * z + 16 * z) - textW(lab, 2) / 2, sy = (int)((ghostY_ * TILE_PX - camY) * z) - 22; fill(sx - 4, sy - 3, textW(lab, 2) + 8, 20, SDL_Color{12, 14, 20, 200}); text(sx, sy, lab, 2, lc); }
  }
  drawToasts(w);
  if (v.ui == UI_INVENTORY) drawInventory(w, v); else if (v.ui == UI_CRAFT) drawCraft(w, v); else if (v.ui == UI_MAP) drawMap(w, v); else if (v.ui == UI_RESEARCH) drawResearch(w, v); else if (v.ui == UI_VICTORY) drawVictory(w, v);
}

}  // namespace ff
