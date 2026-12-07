#include "game/render.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ff {

const Hotbar kHotbar[] = {
  {E_BURNER_DRILL, "BURNER DRILL"}, {E_BELT, "TRANSPORT BELT"}, {E_INSERTER, "INSERTER"},
  {E_FURNACE, "STONE FURNACE"}, {E_CHEST, "WOODEN CHEST"}, {E_ASSEMBLER, "ASSEMBLER"},
};
const int kHotbarCount = 6;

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

bool canPlace(const World& w, EntityKind k, int x, int y) {
  if (!w.inBounds(x, y)) return false;
  const Tile& t = w.tile(x, y);
  if (t.ent >= 0 || t.ground == G_WATER) return false;
  if (k == E_BURNER_DRILL && (t.ore == I_NONE || t.oreAmount == 0)) return false;
  return true;
}

Renderer::Renderer(SDL_Renderer* rd) : rd_(rd) {
  art_.build(rd);
  parts_.reserve(512);
  mini_ = SDL_CreateTexture(rd, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 256, 256);
  miniPx_.assign(256 * 256, 0);
}
Renderer::~Renderer() {
  for (auto& kv : chunks_) if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
  if (mini_) SDL_DestroyTexture(mini_);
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
struct BeltGeo { bool curve = false; bool flip = false; int rot = 0; };
static BeltGeo beltGeometry(const World& w, const Entity& b) {
  BeltGeo g;
  auto feeds = [&](int s) {
    const Entity* n = w.entityAt(b.x + dx((Dir)s), b.y + dy((Dir)s));
    return n && n->kind == E_BELT && n->dir == (Dir)((s + 2) & 3);
  };
  if (feeds((b.dir + 2) & 3)) return g;
  for (int s = 0; s < 4; s++) {
    if (s == b.dir || s == ((b.dir + 2) & 3) || !feeds(s)) continue;
    int r = (b.dir - D_S + 4) & 3;
    int sc = (s + 4 - r) & 3;
    g.curve = true; g.rot = r; g.flip = (sc == D_E);
    return g;
  }
  return g;
}

void Renderer::drawBelts(const World& w, int x0, int y0, int x1, int y1, int camX, int camY) {
  int ph = (int)(w.tick() & 15);
  x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, w.width() - 1); y1 = std::min(y1, w.height() - 1);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      const Entity* e = w.entityAt(x, y);
      if (!e || e->kind != E_BELT) continue;
      BeltGeo g = beltGeometry(w, *e);
      SDL_Rect d{x * TILE_PX - camX, y * TILE_PX - camY, TILE_PX, TILE_PX};
      if (!g.curve) SDL_RenderCopyEx(rd_, art_.beltStraight[ph], nullptr, &d, e->dir * 90.0, nullptr, SDL_FLIP_NONE);
      else SDL_RenderCopyEx(rd_, art_.beltCurve[ph], nullptr, &d, g.rot * 90.0, nullptr, g.flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    }
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      const Entity* e = w.entityAt(x, y);
      if (!e || e->kind != E_BELT || !e->beltN) continue;
      BeltGeo g = beltGeometry(w, *e);
      for (int i = 0; i < e->beltN; i++) {
        float f = e->belt[i].pos / (float)BELT_LEN, px, py;
        if (!g.curve) {
          px = 16 + (dx(e->dir) ? (f - 0.5f) * 32 * dx(e->dir) : 0);
          py = 16 + (dy(e->dir) ? (f - 0.5f) * 32 * dy(e->dir) : 0);
        } else {
          float th = 1.5707963f * (1 - f), cx = 16 * std::cos(th), cy = 32 - 16 * std::sin(th);
          if (g.flip) cx = 32 - cx;
          float rx = cx - 16, ry = cy - 16;
          for (int r = 0; r < g.rot; r++) { float t = rx; rx = -ry; ry = t; }
          px = 16 + rx; py = 16 + ry;
        }
        SDL_Rect d{x * TILE_PX - camX + (int)px - 5, y * TILE_PX - camY + (int)py - 5, 10, 10};
        SDL_RenderCopy(rd_, art_.itemWorld[e->belt[i].item], nullptr, &d);
      }
    }
}

// ----------------------------------------------------------------------------- entities
void Renderer::drawEntity(const World& w, const Entity& e, int ox, int oy, float alpha, bool ghost) {
  uint64_t tick = w.tick();
  int a = (int)(alpha * 255);
  auto A = [&](SDL_Texture* t) { SDL_SetTextureAlphaMod(t, (Uint8)a); };
  auto B = [&](SDL_Texture* t, int x, int y, double ang = 0, const SDL_Point* c = nullptr, int tw = 0, int th = 0) {
    SDL_Rect d{ox + x, oy + y, tw ? tw : texW(t), th ? th : texH(t)};
    SDL_RenderCopyEx(rd_, t, nullptr, &d, ang, c, SDL_FLIP_NONE);
  };
  switch (e.kind) {
    case E_BURNER_DRILL: {
      A(art_.drillBody); A(art_.drillHead); A(art_.drillChute);
      B(art_.drillBody, 0, 0);
      double ang = e.working ? std::fmod((double)tick * 9.0, 360.0) : (e.x * 53 + e.y * 29) % 360;
      B(art_.drillHead, 5, 4, ang);
      SDL_Point cen{-6, 7};
      B(art_.drillChute, 22, 9, e.dir * 90.0, &cen);
      A(art_.drillBody); A(art_.drillHead); A(art_.drillChute);
      if (!ghost && !e.working && e.inv[0].n == 0 && e.fuelMJ <= 0) fill(ox + 4, oy + 22, 4, 3, SDL_Color{230, 60, 50, 255});
      else if (!ghost && e.working) fill(ox + 4, oy + 22, 4, 3, SDL_Color{90, 230, 110, 255});
    } break;
    case E_FURNACE: {
      int st = e.working ? 1 + (int)((tick / 6) % 3) : 0;
      A(art_.furnace[st]); B(art_.furnace[st], 0, 0); A(art_.furnace[st]);
    } break;
    case E_ASSEMBLER: {
      A(art_.assembler); A(art_.gear);
      B(art_.assembler, 0, 0);
      double ang = e.working ? std::fmod((double)tick * 3.0, 360.0) : (e.x * 37 + e.y * 91) % 360;
      B(art_.gear, 5, 3, ang);
      SDL_SetTextureAlphaMod(art_.assembler, 255); SDL_SetTextureAlphaMod(art_.gear, 255);
      if (!ghost) {
        SDL_Color led = e.working ? SDL_Color{90, 235, 120, 255} : e.recipe ? SDL_Color{240, 190, 60, 255} : SDL_Color{230, 70, 60, 255};
        fill(ox + 25, oy + 23, 3, 2, led);
        if (e.recipe) { SDL_Rect d{ox + 4, oy + 14, 10, 10}; SDL_RenderCopy(rd_, art_.itemWorld[e.recipe->out[0].item], nullptr, &d); }
      }
    } break;
    case E_CHEST: A(art_.chest); B(art_.chest, 0, 0); A(art_.chest); break;
    case E_INSERTER: {
      A(art_.inserterBase); A(art_.inserterArm);
      B(art_.inserterBase, 6, 6);
      float dst = dirAngle(e.dir), src = dst + 180, ang = src;
      if (e.hand != I_NONE) ang = src + 180.f * std::min(1.0f, e.swing / 36.0f);
      else if (e.ret) ang = dst + 180.f * (1.0f - e.ret / 36.0f);
      SDL_Point cen{4, 14};
      B(art_.inserterArm, 16 - 4, 16 - 14, ang, &cen);
      if (e.hand != I_NONE) {
        float r = ang * 3.14159265f / 180.f;
        SDL_Rect d{ox + 16 + (int)(std::sin(r) * 11) - 4, oy + 16 - (int)(std::cos(r) * 11) - 4, 8, 8};
        SDL_RenderCopy(rd_, art_.itemWorld[e.hand], nullptr, &d);
      }
      A(art_.inserterBase); A(art_.inserterArm);
      SDL_SetTextureAlphaMod(art_.inserterBase, 255); SDL_SetTextureAlphaMod(art_.inserterArm, 255);
    } break;
    default: break;
  }
  for (SDL_Texture* t : {art_.drillBody, art_.drillHead, art_.drillChute, art_.assembler, art_.gear, art_.chest, art_.inserterBase, art_.inserterArm})
    SDL_SetTextureAlphaMod(t, 255);
  for (SDL_Texture* t : art_.furnace) SDL_SetTextureAlphaMod(t, 255);
}

void Renderer::drawProps(const World& w, int x0, int y0, int x1, int y1, int camX, int camY, const View& v) {
  x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, w.width() - 1); y1 = std::min(y1 + 2, w.height() - 1);
  // glow + shadows first
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      const Entity* e = w.entityAt(x, y);
      if (!e) continue;
      int sx = x * TILE_PX - camX, sy = y * TILE_PX - camY;
      if (e->kind == E_FURNACE || e->kind == E_ASSEMBLER || e->kind == E_BURNER_DRILL || e->kind == E_CHEST) {
        SDL_Rect d{sx - 4 + 2, sy - 4 + 3, 40, 40}; SDL_RenderCopy(rd_, art_.shadow, nullptr, &d);
      }
      if (e->working && (e->kind == E_FURNACE || e->kind == E_BURNER_DRILL)) {
        int fl = 70 + (int)(30 * std::sin(time_ * 11 + x * 3 + y)) + (int)(rnd() * 16);
        SDL_SetTextureAlphaMod(art_.glow, (Uint8)(e->kind == E_FURNACE ? fl : fl / 3));
        SDL_Rect d{sx + 16 - 48, sy + 16 - 48, 96, 96}; SDL_RenderCopy(rd_, art_.glow, nullptr, &d);
      }
    }
  // z-sorted row pass: decorations (trees overlap rows above) and machines
  for (int y = y0; y <= y1; y++)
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
        if (e.kind != E_BELT) drawEntity(w, e, sx, sy, 1.0f, false);
      }
    }
  // placement ghost
  {
    Entity g; g.kind = kHotbar[v.sel].kind; g.dir = (Dir)v.rot; g.x = (int16_t)v.curX; g.y = (int16_t)v.curY; g.alive = true;
    int sx = v.curX * TILE_PX - camX, sy = v.curY * TILE_PX - camY;
    bool ok = canPlace(w, g.kind, v.curX, v.curY);
    if (g.kind == E_BELT) {
      SDL_SetTextureAlphaMod(art_.beltStraight[0], 150);
      SDL_Rect d{sx, sy, TILE_PX, TILE_PX}; SDL_RenderCopyEx(rd_, art_.beltStraight[w.tick() & 15], nullptr, &d, v.rot * 90.0, nullptr, SDL_FLIP_NONE);
      SDL_SetTextureAlphaMod(art_.beltStraight[0], 255);
    } else drawEntity(w, g, sx, sy, 0.62f, true);
    SDL_Color tint = ok ? SDL_Color{80, 240, 130, 70} : SDL_Color{255, 70, 60, 90};
    fill(sx, sy, TILE_PX, TILE_PX, tint);
    // direction arrow
    int cx = sx + 16, cy = sy + 16, ax = dx((Dir)v.rot), ay = dy((Dir)v.rot);
    SDL_SetRenderDrawColor(rd_, 255, 255, 255, 230);
    SDL_RenderDrawLine(rd_, cx - ax * 6, cy - ay * 6, cx + ax * 10, cy + ay * 10);
    SDL_RenderDrawLine(rd_, cx + ax * 10, cy + ay * 10, cx + ax * 5 - ay * 4, cy + ay * 5 + ax * 4);
    SDL_RenderDrawLine(rd_, cx + ax * 10, cy + ay * 10, cx + ax * 5 + ay * 4, cy + ay * 5 - ax * 4);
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
      if (!e || !e->working || (e->kind != E_FURNACE && e->kind != E_BURNER_DRILL) || parts_.size() >= 480) continue;
      float rate = e->kind == E_FURNACE ? 7.0f : 5.0f;
      if (rnd() < rate * dt) {
        float px = x * TILE_PX + (e->kind == E_FURNACE ? 25 : 25.5f), py = y * TILE_PX + (e->kind == E_FURNACE ? 6 : 8);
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
static const char* kindName(EntityKind k) {
  switch (k) { case E_BURNER_DRILL: return "BURNER DRILL"; case E_BELT: return "TRANSPORT BELT"; case E_INSERTER: return "INSERTER";
    case E_FURNACE: return "STONE FURNACE"; case E_ASSEMBLER: return "ASSEMBLER"; case E_CHEST: return "WOODEN CHEST"; default: return "?"; }
}
static const char* groundName(int g) {
  switch (g) { case G_GRASS: return "GRASSLAND"; case G_DARK_GRASS: return "FOREST FLOOR"; case G_DIRT: return "BARREN DIRT"; case G_SAND: return "SAND"; case G_WATER: return "WATER"; default: return "ROCKY GROUND"; }
}

void Renderer::drawMinimap(const World& w, const View& v, int camX, int camY, int x, int y) {
  int W = std::min(w.width(), 256), H = std::min(w.height(), 256);
  if ((frameNo_ % 20) == 0) {
    for (int ty = 0; ty < H; ty++)
      for (int tx = 0; tx < W; tx++) {
        const Tile& t = w.tile(tx, ty);
        uint32_t c;
        switch (t.ground) {
          case G_WATER: c = 0xFF1E5088; break; case G_SAND: c = 0xFFC8B478; break; case G_DIRT: c = 0xFF80603E; break;
          case G_ROCK: c = 0xFF70727A; break; case G_DARK_GRASS: c = 0xFF2A5C32; break; default: c = 0xFF4A8036; }
        if (t.ore == I_IRON_ORE) c = 0xFF9CB0D8; else if (t.ore == I_COPPER_ORE) c = 0xFFE0804A; else if (t.ore == I_COAL) c = 0xFF181820; else if (t.ore == I_STONE) c = 0xFFD8C898;
        if (t.ent >= 0) c = w.entities()[t.ent].kind == E_BELT ? 0xFFE6BE34 : 0xFFFFFFFF;
        miniPx_[ty * 256 + tx] = c;
      }
    SDL_UpdateTexture(mini_, nullptr, miniPx_.data(), 256 * 4);
  }
  SDL_Rect src{0, 0, W, H}, dst{x, y, W, H};
  SDL_RenderCopy(rd_, mini_, &src, &dst);
  SDL_SetRenderDrawColor(rd_, 255, 255, 255, 220);
  SDL_Rect vr{x + camX / TILE_PX, y + camY / TILE_PX, (int)(SCREEN_W / v.zoom / TILE_PX), (int)(SCREEN_H / v.zoom / TILE_PX)};
  SDL_RenderDrawRect(rd_, &vr);
  if ((int)(time_ * 3) & 1) { SDL_Rect cur{x + v.curX - 1, y + v.curY - 1, 3, 3}; SDL_SetRenderDrawColor(rd_, 255, 80, 60, 255); SDL_RenderFillRect(rd_, &cur); }
}

void Renderer::drawInspect(const World& w, const View& v, int x, int y, int ww, int hh) {
  panel(x, y, ww, hh);
  const Tile& t = w.tile(v.curX, v.curY);
  char buf[96];
  SDL_Color white{232, 238, 246, 255}, dim{150, 168, 188, 255}, gold{255, 214, 96, 255};
  const Entity* e = w.entityAt(v.curX, v.curY);
  int ty = y + 8;
  if (!e) {
    text(x + 10, ty, groundName(t.ground), 2, white); ty += 20;
    if (t.ore != I_NONE && t.oreAmount) {
      SDL_Rect d{x + 10, ty, 20, 20}; SDL_RenderCopy(rd_, art_.itemUI[t.ore], nullptr, &d);
      std::snprintf(buf, sizeof buf, "%s", itemDef(t.ore).name); text(x + 36, ty + 3, buf, 2, gold); ty += 24;
      std::snprintf(buf, sizeof buf, "%u REMAINING", t.oreAmount); text(x + 10, ty, buf, 2, dim);
    } else if (t.deco >= DECO_TREE_A && t.deco <= DECO_TREE_C) text(x + 10, ty, "TREE", 2, dim);
    else text(x + 10, ty, "NO RESOURCES", 2, dim);
    return;
  }
  text(x + 10, ty, kindName(e->kind), 2, white); ty += 20;
  const char* status = "IDLE"; SDL_Color sc{240, 190, 60, 255};
  switch (e->kind) {
    case E_BURNER_DRILL:
      if (t.ore == I_NONE || !t.oreAmount) { status = "DEPLETED"; sc = {230, 70, 60, 255}; }
      else if (e->working) { status = "MINING"; sc = {90, 235, 120, 255}; }
      else if (e->inv[0].n == 0 && e->fuelMJ <= 0) { status = "NO FUEL"; sc = {230, 70, 60, 255}; }
      else status = "OUTPUT BLOCKED";
      break;
    case E_FURNACE:
      if (e->working) { status = "SMELTING"; sc = {90, 235, 120, 255}; }
      else if (e->inv[0].n == 0) status = "NO INPUT";
      else if (e->inv[2].n == 0 && e->fuelMJ <= 0) { status = "NO FUEL"; sc = {230, 70, 60, 255}; }
      break;
    case E_ASSEMBLER:
      if (!e->recipe) { status = "NO RECIPE"; sc = {230, 70, 60, 255}; } else if (e->working) { status = "CRAFTING"; sc = {90, 235, 120, 255}; } else status = "WAITING FOR ITEMS";
      break;
    case E_INSERTER: if (e->hand != I_NONE) { status = "MOVING"; sc = {90, 235, 120, 255}; } else status = "WAITING"; break;
    case E_BELT: std::snprintf(buf, sizeof buf, "%d ITEMS", e->beltN); status = buf; sc = {170, 190, 210, 255}; break;
    case E_CHEST: status = "STORAGE"; sc = {170, 190, 210, 255}; break;
    default: break;
  }
  fill(x + 10, ty + 3, 8, 8, sc); text(x + 24, ty, status, 2, sc); ty += 20;
  if (e->kind == E_FURNACE || e->kind == E_ASSEMBLER) {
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
  int hbx = 12, hby = 12, slot = 52;
  panel(hbx, hby, kHotbarCount * (slot + 4) + 8, slot + 8 + 26);
  for (int i = 0; i < kHotbarCount; i++) {
    int sx = hbx + 6 + i * (slot + 4), sy = hby + 6;
    fill(sx, sy, slot, slot, i == v.sel ? SDL_Color{52, 62, 78, 255} : SDL_Color{26, 32, 42, 255});
    if (i == v.sel) { SDL_SetRenderDrawColor(rd_, 255, 214, 96, 255); SDL_Rect r{sx - 1, sy - 1, slot + 2, slot + 2}; SDL_RenderDrawRect(rd_, &r); SDL_Rect r2{sx, sy, slot, slot}; SDL_RenderDrawRect(rd_, &r2); }
    Entity g; g.kind = kHotbar[i].kind; g.dir = D_E; g.x = 1; g.y = 1; g.alive = true;
    int px = sx + (slot - 32) / 2, py = sy + (slot - 32) / 2;
    if (g.kind == E_BELT) { SDL_Rect d{px, py, 32, 32}; SDL_RenderCopy(rd_, art_.beltStraight[(int)(w.tick() & 15)], nullptr, &d); }
    else drawEntity(w, g, px, py, 1.0f, true);
    char n[2] = {(char)('1' + i), 0}; text(sx + 3, sy + 3, n, 1, i == v.sel ? gold : dim);
  }
  { char buf[64]; std::snprintf(buf, sizeof buf, "%s", kHotbar[v.sel].name); text(hbx + 8, hby + slot + 16, buf, 2, gold);
    std::snprintf(buf, sizeof buf, "FACING %s", kDirName[v.rot & 3]); text(hbx + 8 + textW(kHotbar[v.sel].name, 2) + 14, hby + slot + 16, buf, 2, dim); }
  // production stats
  {
    int rows = 0; for (int i = 1; i < I_COUNT; i++) if (w.produced[i]) rows++;
    int pw = 236, ph = 34 + std::max(1, rows) * 24;
    int px = SCREEN_W - pw - 12, py = 12;
    panel(px, py, pw, ph);
    text(px + 10, py + 9, "PRODUCTION", 2, gold);
    int ry = py + 32;
    if (!rows) text(px + 10, ry + 4, "NOTHING YET", 2, dim);
    for (int i = 1; i < I_COUNT; i++) if (w.produced[i]) {
      SDL_Rect d{px + 10, ry, 20, 20}; SDL_RenderCopy(rd_, art_.itemUI[i], nullptr, &d);
      char buf[48]; std::snprintf(buf, sizeof buf, "%llu", (unsigned long long)w.produced[i]);
      text(px + 36, ry + 3, itemDef((ItemId)i).name, 1, dim); text(px + pw - 10 - textW(buf, 2), ry + 3, buf, 2, white); ry += 24;
    }
  }
  // clock
  {
    int s = (int)(w.tick() / TICKS_PER_SEC); char buf[48];
    std::snprintf(buf, sizeof buf, "%02d:%02d:%02d  %d FPS", s / 3600, s / 60 % 60, s % 60, (int)(v.fps + 0.5f));
    int tw = textW(buf, 2) + 20; panel(SCREEN_W / 2 - tw / 2, 12, tw, 28); text(SCREEN_W / 2 - tw / 2 + 10, 19, buf, 2, white);
  }
  // minimap + inspector
  int mw = std::min(w.width(), 256), mh = std::min(w.height(), 256);
  int mx = SCREEN_W - mw - 18, my = SCREEN_H - mh - 18;
  panel(mx - 6, my - 6, mw + 12, mh + 12);
  drawMinimap(w, v, camX, camY, mx, my);
  drawInspect(w, v, mx - 6 - 12 - 300, SCREEN_H - 12 - 118, 300, 118);
  // control hints
  {
    const char* hint = "A PLACE   B REMOVE   Y NEXT   L1 R1 ROTATE   X FUEL   SELECT ZOOM   START QUIT";
    int tw = textW(hint, 2) + 20; panel(12, SCREEN_H - 12 - 30, tw, 30); text(22, SCREEN_H - 12 - 30 + 8, hint, 2, dim);
  }
}

// ----------------------------------------------------------------------------- frame
void Renderer::frame(const World& w, const View& v, double dt) {
  frameNo_++; time_ += dt;
  const float z = v.zoom;
  float vw = SCREEN_W / z, vh = SCREEN_H / z;
  float tx = v.curX * TILE_PX + 16 - vw / 2, ty = v.curY * TILE_PX + 16 - vh / 2;
  tx = std::clamp(tx, -64.0f, std::max(-64.0f, w.width() * (float)TILE_PX - vw + 64));
  ty = std::clamp(ty, -64.0f, std::max(-64.0f, w.height() * (float)TILE_PX - vh + 64));
  if (v.snapCamera || frameNo_ == 1) { camX_ = tx; camY_ = ty; }
  else { float k = 1 - std::exp(-9.0f * (float)dt); camX_ += (tx - camX_) * k; camY_ += (ty - camY_) * k; }
  int camX = (int)std::floor(camX_), camY = (int)std::floor(camY_);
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
  SDL_RenderSetScale(rd_, 1, 1);
  { SDL_Rect d{0, 0, SCREEN_W, SCREEN_H}; SDL_RenderCopy(rd_, art_.vignette, nullptr, &d); }
  drawHud(w, v, camX, camY);
}

}  // namespace ff
