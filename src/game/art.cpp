#include "game/art.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace ff {

namespace {

struct Col { uint8_t r, g, b, a; };
Col C(int r, int g, int b, int a = 255) {
  return Col{(uint8_t)std::clamp(r, 0, 255), (uint8_t)std::clamp(g, 0, 255), (uint8_t)std::clamp(b, 0, 255), (uint8_t)std::clamp(a, 0, 255)};
}
Col lerpc(Col a, Col b, float t) {
  return C((int)(a.r + (b.r - a.r) * t + 0.5f), (int)(a.g + (b.g - a.g) * t + 0.5f), (int)(a.b + (b.b - a.b) * t + 0.5f), (int)(a.a + (b.a - a.a) * t + 0.5f));
}
Col mul(Col c, float f) { return C((int)(c.r * f), (int)(c.g * f), (int)(c.b * f), c.a); }
Col alpha(Col c, int a) { c.a = (uint8_t)std::clamp(a, 0, 255); return c; }
float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed * 2654435761u + 0x9E3779B9u) { for (int i = 0; i < 4; i++) u(); }
  uint32_t u() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float f() { return (u() & 0xFFFFFF) / 16777216.0f; }
  int i(int n) { return (int)(u() % (uint32_t)n); }
};

struct Canvas {
  int w, h; bool wrap = false;
  std::vector<uint32_t> px;
  Canvas(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_, 0) {}
  void put(int x, int y, Col c, float cov = 1.0f) {
    if (wrap) { x = ((x % w) + w) % w; y = ((y % h) + h) % h; }
    else if (x < 0 || y < 0 || x >= w || y >= h) return;
    float sa = c.a / 255.0f * cov;
    if (sa <= 0) return;
    uint32_t d = px[y * w + x];
    float da = ((d >> 24) & 255) / 255.0f;
    float oa = sa + da * (1 - sa);
    auto ch = [&](int shift, int sc) { float dc = (d >> shift) & 255; return (sc * sa + dc * da * (1 - sa)) / oa; };
    px[y * w + x] = ((uint32_t)(oa * 255 + 0.5f) << 24) | ((uint32_t)(ch(16, c.r) + 0.5f) << 16) | ((uint32_t)(ch(8, c.g) + 0.5f) << 8) | (uint32_t)(ch(0, c.b) + 0.5f);
  }
  void set(int x, int y, Col c) { px[y * w + x] = ((uint32_t)c.a << 24) | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; }
  Col get(int x, int y) const { uint32_t d = px[y * w + x]; return Col{(uint8_t)(d >> 16), (uint8_t)(d >> 8), (uint8_t)d, (uint8_t)(d >> 24)}; }
  void rect(int x, int y, int rw, int rh, Col c) { for (int j = 0; j < rh; j++) for (int i = 0; i < rw; i++) put(x + i, y + j, c); }
  void disc(float cx, float cy, float r, Col c) {
    int offs = wrap ? 1 : 0;
    for (int oy = -offs; oy <= offs; oy++) for (int ox = -offs; ox <= offs; ox++) {
      float ccx = cx + ox * w, ccy = cy + oy * h;
      for (int y = (int)std::floor(ccy - r - 1); y <= (int)std::ceil(ccy + r + 1); y++)
        for (int x = (int)std::floor(ccx - r - 1); x <= (int)std::ceil(ccx + r + 1); x++) {
          float d = std::hypot(x + 0.5f - ccx, y + 0.5f - ccy);
          float cov = clamp01(r - d + 0.5f);
          if (cov > 0) put(x, y, c, cov);
        }
    }
  }
  void line(int x0, int y0, int x1, int y1, Col c) {
    int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
      put(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * err;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0 += sy; }
    }
  }
  // Cel-shaded lit sphere/rock: light from the top-left.
  void blob(float cx, float cy, float r, float wob, uint32_t seed, Col lo, Col mid, Col hi, float squash = 1.0f, int steps = 5) {
    Rng rg(seed); float p1 = rg.f() * 6.28f, p2 = rg.f() * 6.28f;
    float R = r * (1 + wob) + 2;
    for (int y = (int)(cy - R); y <= (int)(cy + R); y++)
      for (int x = (int)(cx - R); x <= (int)(cx + R); x++) {
        float ddx = x + 0.5f - cx, ddy = (y + 0.5f - cy) / squash;
        float a = std::atan2(ddy, ddx);
        float rr = r * (1 + wob * (std::sin(3 * a + p1) * 0.6f + std::sin(5 * a + p2) * 0.4f));
        float d = std::hypot(ddx, ddy);
        float cov = clamp01(rr - d + 0.5f);
        if (cov <= 0) continue;
        float nx = ddx / rr, ny = ddy / rr, nz = std::sqrt(std::max(0.0f, 1 - nx * nx - ny * ny));
        float l = clamp01(-0.45f * nx - 0.6f * ny + 0.65f * nz);
        l = std::floor(l * steps + 0.5f) / steps;
        Col k = l < 0.55f ? lerpc(lo, mid, l / 0.55f) : lerpc(mid, hi, (l - 0.55f) / 0.45f);
        if (d > rr - 1.0f) k = mul(k, 0.72f);
        put(x, y, k, cov);
      }
  }
  void bevel(int x, int y, int bw, int bh, Col base, Col hi, Col lo) {
    rect(x, y, bw, bh, base);
    rect(x, y, bw, 1, hi); rect(x, y, 1, bh, hi);
    rect(x, y + bh - 1, bw, 1, lo); rect(x + bw - 1, y, 1, bh, lo);
  }
  void rivet(int x, int y) { put(x, y, C(24, 26, 32)); put(x + 1, y, C(60, 64, 72)); put(x, y + 1, C(60, 64, 72)); put(x + 1, y + 1, C(150, 156, 168)); }
  SDL_Texture* tex(SDL_Renderer* rd) {
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(px.data(), w, h, 32, w * 4, SDL_PIXELFORMAT_ARGB8888);
    SDL_Texture* t = SDL_CreateTextureFromSurface(rd, s);
    SDL_FreeSurface(s);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
  }
};

// ------------------------------------------------------------------ terrain
Canvas groundTile(int type, int v) {
  Canvas c(32, 32); c.wrap = true;
  Rng r(1000 + type * 17 + v * 131);
  Col base, lt, dk;
  switch (type) {
    case G_GRASS: base = C(74, 128, 54); lt = C(112, 168, 72); dk = C(48, 98, 46); break;
    case G_DARK_GRASS: base = C(42, 92, 50); lt = C(72, 126, 64); dk = C(26, 66, 40); break;
    case G_DIRT: base = C(128, 94, 62); lt = C(166, 128, 88); dk = C(88, 62, 42); break;
    case G_SAND: base = C(218, 198, 140); lt = C(238, 222, 168); dk = C(186, 164, 108); break;
    case G_ROCK: base = C(112, 114, 120); lt = C(154, 156, 162); dk = C(72, 74, 82); break;
    default: base = C(34, 86, 138); lt = C(118, 178, 224); dk = C(20, 58, 104); break;
  }
  if (type == G_WATER) {
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
      float ph = v * 3.14159f / 2;
      float s = 0.5f * std::sin(6.2832f * (x + 2 * y) / 32 + ph) + 0.5f * std::sin(6.2832f * (2 * x - y) / 32 - ph);
      float swell = 0.5f + 0.5f * std::sin(6.2832f * (x - y) / 32 + 1.0f);
      Col k = lerpc(C(40, 98, 154), C(30, 82, 136), swell * 0.7f + (s + 1) * 0.15f);
      if (s > 0.93f && ((x + y) % 3 != 0)) k = lerpc(k, C(150, 204, 238), 0.75f);
      else if (s > 0.8f) k = lerpc(k, lt, 0.28f);
      else if (s < -0.88f) k = lerpc(k, dk, 0.45f);
      c.set(x, y, k);
    }
    return c;
  }
  for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) c.set(x, y, mul(base, 0.95f + 0.10f * r.f()));
  for (int i = 0; i < 10; i++) c.disc(r.f() * 32, r.f() * 32, 3 + r.f() * 5, alpha(r.f() < 0.5f ? lt : dk, 22));
  switch (type) {
    case G_GRASS: case G_DARK_GRASS:
      for (int i = 0; i < 26; i++) {
        int x = r.i(32), y = r.i(32), len = 2 + r.i(3); bool light = r.f() < 0.5f;
        for (int k = 0; k < len; k++) c.put(x + (k > 2 ? 1 : 0), y - k, light ? (k == len - 1 ? mul(lt, 1.15f) : lt) : dk);
      }
      if (type == G_GRASS && v >= 2)
        for (int i = 0; i < 2; i++) {
          int x = 4 + r.i(24), y = 4 + r.i(24); Col pet = v == 2 ? C(240, 240, 232) : C(236, 120, 170);
          c.put(x - 1, y, pet); c.put(x + 1, y, pet); c.put(x, y - 1, pet); c.put(x, y + 1, pet); c.put(x, y, C(250, 210, 60));
        }
      break;
    case G_DIRT:
      for (int i = 0; i < 9; i++) {
        float x = r.f() * 32, y = r.f() * 32, rad = 1.0f + r.f() * 1.0f;
        c.disc(x + 0.8f, y + 0.9f, rad, alpha(dk, 160)); c.disc(x, y, rad, lerpc(lt, base, 0.3f));
        c.put((int)x - 1, (int)y - 1, mul(lt, 1.1f));
      }
      break;
    case G_SAND:
      for (int i = 0; i < 6; i++) {
        int y = r.i(32), x0 = r.i(32), len = 8 + r.i(12); bool light = r.f() < 0.5f;
        for (int k = 0; k < len; k++) c.put(x0 + k, y + (int)std::lround(std::sin(k * 0.5f)), alpha(light ? lt : dk, 110));
      }
      for (int i = 0; i < 14; i++) c.put(r.i(32), r.i(32), alpha(dk, 170));
      break;
    case G_ROCK:
      for (int i = 0; i < 3; i++) {
        float x = r.f() * 32, y = r.f() * 32, a = r.f() * 6.28f; int steps = 8 + r.i(8);
        for (int k = 0; k < steps; k++) { a += (r.f() - 0.5f) * 1.2f; x += std::cos(a); y += std::sin(a); c.put((int)x, (int)y, alpha(C(54, 56, 64), 200)); c.put((int)x + 1, (int)y + 1, alpha(lt, 80)); }
      }
      for (int i = 0; i < 12; i++) c.put(r.i(32), r.i(32), alpha(lt, 150));
      break;
    default: break;
  }
  return c;
}

Canvas edgeStrip(const Canvas& src, int salt) {
  Canvas c(32, 32); Rng r(salt);
  float p1 = r.f() * 6.28f, p2 = r.f() * 6.28f;
  for (int x = 0; x < 32; x++) {
    float d = 7 + 3 * std::sin(6.2832f * 2 * x / 32 + p1) + 1.8f * std::sin(6.2832f * 5 * x / 32 + p2) + r.f() * 1.2f;
    for (int y = 0; y < 14; y++) {
      Col k = src.get(x, y);
      if (y < d - 1.0f) c.set(x, y, k);
      else if (y < d + 0.6f && ((x + y) & 1)) c.set(x, y, k);
    }
  }
  return c;
}

Canvas shoreStrip() {
  Canvas c(32, 32); Rng r(777);
  for (int x = 0; x < 32; x++) {
    float w = 2.5f + 1.2f * std::sin(6.2832f * 3 * x / 32) + 0.8f * std::sin(6.2832f * 7 * x / 32 + 1);
    for (int y = 0; y < 9; y++) {
      float t = y - w;
      Col k;
      if (y < w - 1.2f) k = C(210, 236, 248, 215);
      else if (y < w) k = C(240, 250, 255, 235);
      else if (t < 2.5f) k = C(150, 205, 235, (int)(120 - t * 40));
      else continue;
      c.set(x, y, k);
    }
    if (r.f() < 0.12f) c.put(x, 4 + r.i(3), C(255, 255, 255, 190));
  }
  return c;
}

// ------------------------------------------------------------------ ore / props
struct OrePal { Col lo, mid, hi, glint; };
OrePal orePal(int k) {
  switch (k) {
    case 0: return {C(46, 54, 78), C(96, 108, 134), C(172, 186, 210), C(230, 240, 255)};      // iron
    case 1: return {C(98, 48, 30), C(180, 100, 58), C(236, 156, 100), C(84, 196, 160)};       // copper (patina glints)
    case 2: return {C(10, 10, 14), C(40, 40, 48), C(92, 96, 112), C(170, 180, 210)};          // coal
    default: return {C(100, 86, 66), C(172, 154, 122), C(226, 210, 174), C(255, 250, 230)};   // stone
  }
}

Canvas oreOverlay(int kind, int density, int variant) {
  Canvas c(32, 32); Rng r(5000 + kind * 97 + density * 13 + variant * 7);
  OrePal p = orePal(kind);
  int n = density == 0 ? 5 : density == 1 ? 9 : 13;
  struct R { float x, y, rad; };
  std::vector<R> rocks;
  for (int tries = 0; tries < 200 && (int)rocks.size() < n; tries++) {
    float rad = 2.2f + r.f() * (density == 2 ? 2.4f : 1.8f);
    R q{rad + 1.2f + r.f() * (29.6f - 2 * rad - 1.2f), rad + 1.2f + r.f() * (29.6f - 2 * rad - 1.2f), rad};
    bool ok = true;
    for (auto& o : rocks) if (std::hypot(o.x - q.x, o.y - q.y) < (o.rad + q.rad) * 0.85f) ok = false;
    if (ok) rocks.push_back(q);
  }
  std::sort(rocks.begin(), rocks.end(), [](const R& a, const R& b) { return a.y < b.y; });
  for (auto& q : rocks) c.disc(q.x + 1.4f, q.y + 1.8f, q.rad * 0.95f, alpha(C(0, 0, 0), 90));
  for (auto& q : rocks) {
    c.blob(q.x, q.y, q.rad, 0.22f, r.u(), p.lo, p.mid, p.hi, 0.9f);
    int sp = 1 + r.i(3);
    for (int i = 0; i < sp; i++) {
      int sx = (int)(q.x + (r.f() - 0.6f) * q.rad), sy = (int)(q.y + (r.f() - 0.7f) * q.rad);
      c.put(sx, sy, p.glint);
      if (kind == 0 && r.f() < 0.4f) c.put(sx + 1, sy, alpha(p.glint, 150));
    }
    if (kind == 3) { int cx = (int)q.x, cy = (int)q.y; c.line(cx - 1, cy, cx + 1, cy + 2, alpha(p.lo, 200)); }
  }
  return c;
}

void leafCluster(Canvas& c, float cx, float cy, float r, Col lo, Col mid, Col hi, Rng& rg) {
  c.blob(cx, cy, r, 0.12f, rg.u(), lo, mid, hi, 0.95f, 4);
}

Canvas treeSprite(int kind) {
  Canvas c(44, 60); Rng r(9000 + kind * 31);
  float bx = 22, by = 54;
  c.disc(bx + 1, by - 1, 12.5f, alpha(C(0, 0, 0), 60));
  for (int i = 0; i < 6; i++) c.disc(bx + 3, by + 0.5f, 8 + i * 0.5f, alpha(C(0, 0, 0), 14));
  if (kind == 0) {  // broadleaf
    c.rect(20, 36, 5, 18, C(86, 58, 34)); c.rect(20, 36, 2, 18, C(122, 86, 52)); c.rect(24, 36, 1, 18, C(56, 38, 24));
    Col lo = C(26, 78, 42), mid = C(54, 126, 56), hi = C(124, 182, 84);
    float pts[][3] = {{14, 32, 9}, {30, 32, 9}, {22, 28, 11}, {12, 22, 8}, {32, 22, 8}, {22, 16, 10}, {17, 12, 7}, {28, 12, 7}};
    for (auto& p : pts) leafCluster(c, p[0], p[1], p[2], lo, mid, hi, r);
    for (int i = 0; i < 14; i++) c.put(10 + r.i(24), 6 + r.i(28), alpha(hi, 200));
  } else if (kind == 1) {  // conifer
    c.rect(20, 44, 4, 10, C(78, 52, 30)); c.rect(20, 44, 1, 10, C(112, 78, 46));
    Col lo = C(22, 62, 46), mid = C(40, 104, 70), hi = C(96, 156, 104);
    for (int t = 0; t < 4; t++) {
      float ty = 44 - t * 10.5f, hw = 16 - t * 3.2f;
      for (int y = 0; y < 14; y++) {
        float half = hw * (y / 13.0f) + 0.5f;
        for (int x = (int)(22 - half); x <= (int)(22 + half); x++) {
          float u = (x - (22 - half)) / (2 * half + 0.001f);
          Col k = u < 0.28f ? hi : u < 0.62f ? mid : lo;
          if (y > 11 || x == (int)(22 - half) || x == (int)(22 + half)) k = mul(k, 0.7f);
          c.put(x, (int)ty - 14 + y + 4, k);
        }
      }
    }
  } else {  // alien bulb tree
    c.rect(20, 34, 4, 20, C(70, 48, 84)); c.rect(20, 34, 1, 20, C(112, 84, 130));
    c.line(22, 40, 14, 32, C(70, 48, 84)); c.line(22, 38, 31, 30, C(70, 48, 84));
    Col lo = C(70, 34, 104), mid = C(134, 74, 170), hi = C(214, 158, 232);
    float pts[][3] = {{22, 22, 12}, {12, 30, 6}, {32, 28, 7}, {22, 10, 7}};
    for (auto& p : pts) leafCluster(c, p[0], p[1], p[2], lo, mid, hi, r);
    for (int i = 0; i < 9; i++) { int x = 12 + r.i(20), y = 8 + r.i(26); c.put(x, y, C(130, 250, 236)); c.put(x + 1, y, C(70, 200, 200, 160)); }
  }
  return c;
}

Canvas bushSprite() {
  Canvas c(26, 18); Rng r(333);
  c.disc(13, 15, 9, alpha(C(0, 0, 0), 60));
  Col lo = C(30, 84, 44), mid = C(58, 128, 56), hi = C(124, 184, 84);
  c.blob(8, 11, 6, 0.1f, 1, lo, mid, hi); c.blob(17, 11, 6, 0.1f, 2, lo, mid, hi); c.blob(13, 8, 6.5f, 0.1f, 3, lo, mid, hi);
  for (int i = 0; i < 5; i++) { int x = 6 + r.i(14), y = 6 + r.i(8); c.put(x, y, C(214, 52, 56)); c.put(x, y - 1, C(255, 130, 120)); }
  return c;
}

// Crude-oil spot: a glossy black pool with a rainbow sheen and a dark stain.
Canvas oilSprite() {
  Canvas c(32, 32);
  c.disc(16.5f, 18.5f, 12.5f, alpha(C(30, 22, 18), 120));
  c.blob(16, 17, 10.5f, 0.16f, 77, C(10, 8, 14), C(26, 22, 34), C(58, 52, 74), 0.82f, 3);
  c.blob(12, 13, 2.8f, 0.2f, 5, C(80, 90, 140), C(120, 130, 190), C(200, 210, 250), 0.7f, 2);
  c.put(21, 21, C(120, 190, 150)); c.put(22, 21, C(180, 120, 190)); c.put(10, 20, C(190, 160, 110));
  return c;
}

Canvas boulderSprite() {
  Canvas c(32, 22);
  c.disc(17, 17, 11, alpha(C(0, 0, 0), 70));
  c.blob(15, 12, 9.5f, 0.15f, 11, C(60, 62, 70), C(116, 118, 126), C(176, 178, 186), 0.8f);
  c.blob(22, 14, 5, 0.18f, 12, C(60, 62, 70), C(110, 112, 120), C(164, 166, 174), 0.8f);
  c.line(9, 10, 13, 13, alpha(C(40, 42, 48), 200));
  return c;
}

Canvas flowerSprite(int v) {
  Canvas c(32, 32); Rng r(444 + v);
  Col cols[3][2] = {{C(250, 250, 244), C(250, 214, 66)}, {C(244, 126, 176), C(250, 214, 66)}, {C(160, 130, 240), C(255, 240, 160)}};
  for (int i = 0; i < 4; i++) {
    int x = 4 + r.i(24), y = 4 + r.i(24), k = (v + i) % 3;
    c.put(x, y + 2, C(46, 110, 48)); c.put(x, y + 1, C(60, 130, 56));
    for (auto d : {std::pair<int, int>{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) c.put(x + d.first, y + d.second, cols[k][0]);
    c.put(x, y, cols[k][1]);
  }
  return c;
}

// ------------------------------------------------------------------ belts
Col beltPixel(float u, float v, int f) {
  if (v < 1) return C(24, 26, 32);
  if (v < 3) { Col k = C(120, 128, 142); if (v < 1.6f) k = C(158, 166, 180); if (std::fmod(u + 64, 16.0f) < 2 && v > 1.5f) k = C(54, 58, 66); return k; }
  if (v < 4) return C(46, 50, 60);
  if (v >= 31) return C(24, 26, 32);
  if (v >= 29) { Col k = C(88, 94, 108); if (std::fmod(u + 64, 16.0f) < 2) k = C(48, 52, 60); return k; }
  if (v >= 28) return C(44, 48, 56);
  float uu = std::fmod(u - f + 64.0f, 8.0f);
  Col k = C(60, 64, 74);
  if (uu < 1) k = C(112, 118, 130); else if (uu < 3) k = C(84, 90, 102); else if (uu < 4) k = C(40, 43, 50);
  float cu = std::fmod(u - f + 64.0f, 16.0f), dv = std::fabs(v - 16.0f), tip = 11.0f - dv * 0.62f;
  if (dv < 8.5f && std::fabs(cu - tip) < 1.25f) k = C(226, 186, 52);
  return k;
}

Canvas genBeltStraight(int f) {
  Canvas c(32, 32);
  for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) c.set(x, y, beltPixel(x + 0.5f, y + 0.5f, f));
  return c;
}
Canvas genBeltCurve(int f) {
  Canvas c(32, 32);
  const float PI2 = 1.5707963f;
  for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
    float dx = x + 0.5f, dy = 32 - (y + 0.5f), rr = std::hypot(dx, dy);
    if (rr > 32) continue;
    float th = std::atan2(dy, dx), u = (PI2 - th) / PI2 * 32.0f;
    c.set(x, y, beltPixel(u, rr, f));
  }
  return c;
}

// ------------------------------------------------------------------ machines
Canvas shadowTex() {
  Canvas c(40, 40);
  for (int y = 0; y < 40; y++) for (int x = 0; x < 40; x++) {
    float dx = std::max(0.0f, std::fabs(x + 0.5f - 20) - 12), dy = std::max(0.0f, std::fabs(y + 0.5f - 20) - 12);
    float d = std::hypot(dx, dy);
    c.set(x, y, C(0, 0, 0, (int)(110 * clamp01(1 - d / 7.0f))));
  }
  return c;
}

Canvas genDrillBody() {
  Canvas c(32, 32);
  c.bevel(2, 2, 28, 25, C(78, 82, 92), C(138, 144, 158), C(44, 47, 54));
  c.rect(3, 3, 26, 23, C(70, 74, 84));
  c.rect(3, 3, 26, 1, C(104, 110, 124));
  for (int i = 0; i < 4; i++) c.rect(6, 6 + i * 6, 3, 2, C(54, 57, 65));
  c.rect(2, 27, 28, 4, C(40, 43, 50)); c.rect(2, 27, 28, 1, C(96, 102, 114));
  for (int x = 3; x < 29; x++) { bool y = ((x / 3) & 1) == 0; c.rect(x, 28, 1, 2, y ? C(222, 178, 40) : C(32, 32, 36)); }
  c.rivet(4, 4); c.rivet(26, 4); c.rivet(4, 22); c.rivet(26, 22);
  // central pit with brass ring
  c.disc(15.5f, 15, 11, C(30, 32, 38)); c.disc(15.5f, 15, 10.2f, C(176, 134, 56)); c.disc(15.5f, 15, 9.2f, C(110, 80, 34));
  c.disc(15.5f, 15, 8.2f, C(16, 16, 20));
  for (int i = 0; i < 40; i++) { float a = i * 0.7f, r2 = 1 + (i * 37 % 70) / 10.0f; c.put((int)(15.5f + std::cos(a) * r2), (int)(15 + std::sin(a) * r2), C(30, 30, 38)); }
  // chimney
  c.disc(25.5f, 9, 4.2f, C(36, 38, 44)); c.blob(25.5f, 9, 3.6f, 0, 5, C(80, 46, 34), C(140, 82, 56), C(200, 130, 92));
  c.disc(25.5f, 9, 1.8f, C(12, 12, 14));
  return c;
}
Canvas genDrillHead() {
  Canvas c(22, 22);
  for (int k = 0; k < 3; k++) {
    float a = k * 2.0944f - 1.5708f;
    for (int t = 1; t < 10; t++) {
      float x = 11 + std::cos(a) * t, y = 11 + std::sin(a) * t;
      float w = t > 7 ? 2.4f : 1.6f;
      c.disc(x, y, w, t > 7 ? C(222, 226, 236) : C(150, 156, 170));
    }
    c.disc(11 + std::cos(a) * 9.5f, 11 + std::sin(a) * 9.5f, 1.4f, C(255, 255, 255));
  }
  c.blob(11, 11, 4.2f, 0, 1, C(60, 64, 74), C(150, 156, 170), C(236, 240, 248));
  c.disc(11, 11, 1.2f, C(40, 42, 48));
  return c;
}
Canvas genDrillChute() {
  Canvas c(12, 14);
  for (int y = 0; y < 14; y++) { float t = y / 13.0f, half = 4.5f - std::fabs(t - 0.5f) * 0; (void)half; }
  c.bevel(0, 2, 10, 10, C(92, 98, 112), C(150, 156, 170), C(44, 47, 54));
  c.rect(2, 4, 6, 6, C(24, 26, 30));
  c.rect(9, 0, 3, 14, C(60, 64, 72)); c.rect(9, 0, 1, 14, C(120, 126, 140));
  return c;
}

Canvas furnaceSprite(int state) {  // 0 idle, 1..3 fire frames
  Canvas c(32, 32); Rng r(4242);
  Col stone = C(158, 144, 126), mortar = C(96, 86, 76);
  c.bevel(2, 2, 28, 25, stone, C(212, 198, 176), C(84, 74, 64));
  for (int row = 0; row < 5; row++) {
    int y = 3 + row * 5; c.rect(3, y + 4, 26, 1, mortar);
    for (int x = 3 + ((row & 1) ? 6 : 0); x < 29; x += 12) c.rect(x, y, 1, 4, mortar);
    for (int i = 0; i < 6; i++) c.put(4 + r.i(24), y + r.i(4), mul(stone, 0.9f + 0.2f * r.f()));
  }
  c.rect(2, 27, 28, 4, C(104, 92, 80)); c.rect(2, 27, 28, 1, C(190, 176, 154));
  c.rect(11, 28, 10, 3, C(20, 14, 12)); c.rect(12, 28, 8, 1, C(14, 10, 8));
  if (state) { Col g = state == 1 ? C(255, 150, 40) : state == 2 ? C(255, 190, 60) : C(255, 120, 30); c.rect(12, 29, 8, 2, g); c.rect(14, 28, 4, 1, mul(g, 0.8f)); }
  // fire hole
  c.disc(15, 14, 7.5f, C(50, 44, 40)); c.disc(15, 14, 6.5f, C(24, 18, 16));
  if (state == 0) { for (int i = 0; i < 8; i++) c.put(11 + r.i(8), 11 + r.i(6), C(70, 30, 24)); c.put(15, 14, C(110, 40, 26)); }
  else {
    Col outer = C(206, 66, 24), mid = C(255, 150, 40), inner = C(255, 230, 120);
    float s = state == 1 ? 0.0f : state == 2 ? 1.0f : 2.0f;
    c.disc(15, 14, 5.6f, outer);
    c.disc(15 + (s - 1) * 0.5f, 14.5f, 4.3f, mid); c.disc(15 - (s - 1) * 0.6f, 15, 2.6f, inner);
    for (int i = 0; i < 5; i++) c.put(11 + r.i(8) + (int)s, 10 + r.i(8), inner);
  }
  // chimney
  c.disc(25, 7.5f, 4, C(40, 34, 32)); c.blob(25, 7.5f, 3.4f, 0, 9, C(96, 44, 34), C(160, 82, 58), C(214, 140, 104));
  c.disc(25, 7.5f, 1.7f, state ? C(40, 18, 12) : C(14, 12, 12));
  return c;
}

Canvas assemblerSprite() {
  Canvas c(32, 32);
  c.bevel(1, 1, 30, 27, C(76, 102, 134), C(136, 166, 200), C(40, 56, 80));
  c.bevel(5, 5, 22, 19, C(46, 64, 90), C(30, 42, 62), C(96, 124, 158));
  c.rect(1, 28, 30, 3, C(34, 46, 66)); c.rect(1, 28, 30, 1, C(110, 140, 176));
  for (int x = 2; x < 30; x++) c.rect(x, 29, 1, 2, ((x / 3) & 1) ? C(226, 120, 36) : C(30, 30, 34));
  c.rivet(2, 2); c.rivet(28, 2); c.rivet(2, 24); c.rivet(28, 24);
  for (int i = 0; i < 3; i++) c.rect(7, 25 - 0, 0, 0, C(0, 0, 0));
  for (int i = 0; i < 4; i++) { c.rect(7 + i * 3, 26, 2, 1, C(30, 42, 60)); }
  return c;
}
Canvas gearSprite() {
  Canvas c(22, 22);
  for (int k = 0; k < 8; k++) {
    float a = k * 0.7854f;
    for (int t = 5; t < 10; t++) c.disc(11 + std::cos(a) * t, 11 + std::sin(a) * t, t > 8 ? 1.7f : 1.5f, C(168, 176, 190));
  }
  c.disc(11, 11, 7.4f, C(98, 106, 122)); c.blob(11, 11, 6.6f, 0, 2, C(70, 76, 92), C(150, 158, 174), C(220, 226, 238));
  c.disc(11, 11, 3.0f, C(36, 40, 50)); c.disc(11, 11, 1.4f, C(180, 186, 198));
  return c;
}
Canvas chestSprite() {
  Canvas c(32, 32); Rng r(61);
  c.bevel(3, 4, 26, 23, C(162, 114, 62), C(212, 160, 96), C(86, 56, 30));
  for (int x = 8; x < 28; x += 5) c.rect(x, 5, 1, 21, C(110, 74, 40));
  for (int i = 0; i < 30; i++) c.put(4 + r.i(24), 5 + r.i(20), C(140, 96, 52));
  c.rect(3, 27, 26, 4, C(98, 64, 34)); c.rect(3, 27, 26, 1, C(150, 104, 58));
  for (int bx : {7, 22}) {
    c.bevel(bx, 4, 3, 23, C(104, 110, 122), C(170, 176, 190), C(52, 56, 64));
    c.rivet(bx, 6); c.rivet(bx, 22);
  }
  c.bevel(13, 22, 6, 6, C(206, 164, 56), C(250, 224, 130), C(120, 88, 24));
  c.put(15, 25, C(40, 30, 10)); c.put(16, 25, C(40, 30, 10));
  return c;
}
Canvas poleSprite() {   // wooden pole with a cross-arm and two insulators
  Canvas c(32, 32);
  c.disc(16, 28, 7, alpha(C(0, 0, 0), 60));
  c.bevel(14, 6, 4, 22, C(130, 88, 48), C(176, 128, 74), C(78, 50, 26));
  c.bevel(7, 8, 18, 3, C(120, 80, 44), C(170, 122, 70), C(70, 46, 24));
  for (int ix : {8, 23}) { c.disc(ix + 0.5f, 7, 1.7f, C(188, 206, 214)); c.disc(ix + 0.5f, 6.6f, 0.8f, C(240, 248, 252)); }
  c.disc(16, 5, 2.2f, C(150, 108, 60));
  return c;
}
Canvas generatorSprite() {   // combined boiler + engine stand-in: steel casing, chimney, fire window
  Canvas c(32, 32);
  c.bevel(2, 9, 28, 21, C(92, 104, 122), C(150, 164, 186), C(46, 54, 68));
  c.bevel(21, 1, 6, 10, C(120, 98, 86), C(176, 150, 130), C(70, 54, 46));
  c.rect(21, 1, 6, 2, C(46, 40, 38));
  c.bevel(5, 14, 11, 10, C(30, 26, 26), C(60, 52, 50), C(14, 12, 12));
  c.disc(10.5f, 19.5f, 3.6f, C(255, 130, 30)); c.disc(10.5f, 19.8f, 2.2f, C(255, 214, 100));
  for (int i = 0; i < 4; i++) c.rect(19, 15 + i * 3, 9, 1, C(60, 70, 86));
  c.rivet(4, 11); c.rivet(27, 11); c.rivet(4, 27); c.rivet(27, 27);
  c.bevel(18, 24, 10, 4, C(176, 140, 48), C(236, 206, 108), C(110, 84, 24));
  return c;
}
Canvas solarSprite() {   // framed blue photovoltaic cells
  Canvas c(32, 32);
  c.bevel(1, 2, 30, 28, C(150, 158, 172), C(210, 218, 230), C(70, 78, 92));
  c.rect(3, 4, 26, 24, C(20, 40, 92));
  for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
    int x = 4 + i * 6, y = 5 + j * 6;
    c.rect(x, y, 5, 5, C(34, 72, 150)); c.rect(x, y, 5, 1, C(88, 140, 214)); c.rect(x, y, 1, 5, C(64, 112, 188));
    c.put(x + 2, y + 2, C(120, 170, 235)); c.put(x + 3, y + 3, C(46, 92, 170));
  }
  c.line(4, 27, 28, 6, alpha(C(220, 236, 255), 50));
  return c;
}
Canvas accumulatorSprite() {   // battery pack with charge LEDs
  Canvas c(32, 32);
  c.disc(16, 28, 13, alpha(C(0, 0, 0), 50));
  c.bevel(3, 5, 26, 23, C(70, 120, 92), C(120, 180, 140), C(32, 64, 48));
  c.bevel(7, 2, 6, 5, C(190, 190, 200), C(236, 236, 244), C(110, 110, 124)); c.bevel(19, 2, 6, 5, C(190, 190, 200), C(236, 236, 244), C(110, 110, 124));
  for (int i = 0; i < 4; i++) { c.rect(7, 10 + i * 4, 18, 3, C(24, 46, 36)); c.rect(8, 11 + i * 4, i < 3 ? 14 : 8, 1, C(120, 240, 150)); }
  c.rect(5, 24, 22, 1, C(36, 72, 54));
  return c;
}
Canvas inserterBaseSprite() {
  Canvas c(20, 20);
  c.disc(10, 10, 8.5f, alpha(C(0, 0, 0), 70));
  c.bevel(3, 3, 14, 14, C(70, 76, 86), C(130, 138, 152), C(36, 40, 46));
  c.rivet(4, 4); c.rivet(14, 4); c.rivet(4, 14); c.rivet(14, 14);
  c.blob(10, 10, 3.4f, 0, 2, C(150, 100, 20), C(236, 186, 50), C(255, 238, 150));
  return c;
}
Canvas inserterArmSprite() {  // pivot at (4,14), arm points up
  Canvas c(8, 20);
  c.rect(2, 4, 4, 10, C(232, 180, 40)); c.rect(2, 4, 1, 10, C(255, 230, 130)); c.rect(5, 4, 1, 10, C(150, 104, 18));
  c.rect(2, 4, 4, 1, C(150, 104, 18));
  c.rect(3, 1, 2, 4, C(96, 102, 116)); c.rect(3, 1, 1, 4, C(160, 166, 180));
  c.rect(1, 0, 1, 3, C(190, 196, 208)); c.rect(6, 0, 1, 3, C(120, 126, 140)); c.rect(2, 0, 4, 1, C(150, 156, 170));
  c.disc(4, 14, 2.2f, C(60, 64, 74)); c.put(3, 13, C(160, 166, 178));
  return c;
}

// ------------------------------------------------------------------ items
Canvas itemIcon(ItemId it, int S) {
  Canvas c(S, S);
  float k = S / 10.0f, m = S / 2.0f;
  auto lump = [&](Col lo, Col mid, Col hi, Col glint, uint32_t seed) {
    c.disc(m + 0.5f * k, m + 0.8f * k, 3.9f * k, alpha(C(0, 0, 0), 90));
    c.blob(m, m - 0.2f * k, 3.7f * k, 0.18f, seed, lo, mid, hi, 0.85f, 4);
    c.put((int)(m - 1.2f * k), (int)(m - 1.4f * k), glint);
  };
  auto plate = [&](Col base, Col hi, Col lo) {
    c.rect((int)(1 * k), (int)(3 * k), (int)(8 * k), (int)(5 * k), alpha(C(0, 0, 0), 80));
    int x = (int)(0.6f * k), y = (int)(2.2f * k), w = (int)(8.2f * k), h = (int)(5.2f * k);
    c.bevel(x, y, w, h, base, hi, lo);
    c.rect(x + w / 4, y + 1, std::max(1, w / 2), std::max(1, h / 4), hi);
  };
  switch (it) {
    case I_IRON_ORE: { OrePal p = orePal(0); lump(p.lo, p.mid, p.hi, p.glint, 1); } break;
    case I_COPPER_ORE: { OrePal p = orePal(1); lump(p.lo, p.mid, p.hi, p.glint, 2); } break;
    case I_COAL: { OrePal p = orePal(2); lump(p.lo, p.mid, p.hi, p.glint, 3); } break;
    case I_STONE: { OrePal p = orePal(3); lump(p.lo, p.mid, p.hi, p.glint, 4); } break;
    case I_WOOD:
      c.rect((int)(1 * k), (int)(3 * k), (int)(8 * k), (int)(4 * k), C(120, 80, 44));
      c.rect((int)(1 * k), (int)(3 * k), (int)(8 * k), 1, C(176, 128, 76));
      c.disc(1.5f * k, 5 * k, 2 * k, C(206, 160, 98)); c.disc(1.5f * k, 5 * k, 1.0f * k, C(150, 106, 60));
      break;
    case I_IRON_PLATE: plate(C(182, 192, 208), C(236, 242, 250), C(100, 108, 124)); break;
    case I_COPPER_PLATE: plate(C(216, 130, 80), C(255, 190, 136), C(130, 68, 36)); break;
    case I_STEEL_PLATE: plate(C(120, 140, 170), C(196, 214, 240), C(62, 76, 100)); break;
    case I_RED_SCIENCE:   // flask: glass neck over a red body
      c.disc(m, m + 1.4f * k, 3.2f * k, C(120, 30, 36)); c.disc(m, m + 1.2f * k, 2.5f * k, C(222, 60, 60)); c.disc(m - 0.8f * k, m + 0.5f * k, 0.9f * k, C(255, 170, 160));
      c.rect((int)(m - 1.0f * k), (int)(1.2f * k), (int)(2 * k), (int)(2.8f * k), C(186, 204, 214)); c.rect((int)(m - 1.4f * k), (int)(1.0f * k), (int)(2.8f * k), 1, C(236, 244, 250));
      break;
    case I_GREEN_SCIENCE:
      c.disc(m, m + 1.4f * k, 3.2f * k, C(24, 96, 40)); c.disc(m, m + 1.2f * k, 2.5f * k, C(70, 200, 90)); c.disc(m - 0.8f * k, m + 0.5f * k, 0.9f * k, C(200, 255, 200));
      c.rect((int)(m - 1.0f * k), (int)(1.2f * k), (int)(2 * k), (int)(2.8f * k), C(186, 204, 214)); c.rect((int)(m - 1.4f * k), (int)(1.0f * k), (int)(2.8f * k), 1, C(236, 244, 250));
      break;
    case I_BLUE_SCIENCE:
      c.disc(m, m + 1.4f * k, 3.2f * k, C(24, 50, 130)); c.disc(m, m + 1.2f * k, 2.5f * k, C(70, 140, 245)); c.disc(m - 0.8f * k, m + 0.5f * k, 0.9f * k, C(200, 225, 255));
      c.rect((int)(m - 1.0f * k), (int)(1.2f * k), (int)(2 * k), (int)(2.8f * k), C(186, 204, 214)); c.rect((int)(m - 1.4f * k), (int)(1.0f * k), (int)(2.8f * k), 1, C(236, 244, 250));
      break;
    case I_SPEED_MODULE: case I_PROD_MODULE: case I_EFF_MODULE: {   // chip with a coloured core: blue = speed, purple = productivity, green = efficiency
      const Col core = it == I_SPEED_MODULE ? C(70, 170, 255) : it == I_PROD_MODULE ? C(190, 90, 230) : C(80, 220, 110);
      c.rect((int)(0.8f * k), (int)(1.6f * k), (int)(8.4f * k), (int)(7.4f * k), alpha(C(0, 0, 0), 80));
      c.bevel((int)(0.6f * k), (int)(1.2f * k), (int)(8.4f * k), (int)(7.4f * k), C(52, 58, 72), C(110, 120, 142), C(26, 30, 40));
      for (int i = 0; i < 4; i++) { c.rect((int)((1.6f + i * 1.8f) * k), (int)(0.4f * k), std::max(1, (int)(0.7f * k)), std::max(1, (int)(0.8f * k)), C(220, 190, 80)); c.rect((int)((1.6f + i * 1.8f) * k), (int)(8.6f * k), std::max(1, (int)(0.7f * k)), std::max(1, (int)(0.8f * k)), C(220, 190, 80)); }
      c.disc(m, m + 0.2f * k, 2.0f * k, core); c.disc(m - 0.5f * k, m - 0.3f * k, 0.8f * k, C(255, 255, 255));
    } break;
    case I_ITEM_LAB:
      c.bevel((int)(0.8f * k), (int)(1 * k), (int)(8.4f * k), (int)(8 * k), C(160, 172, 184), C(226, 234, 242), C(90, 100, 114));
      c.rect((int)(1.8f * k), (int)(2 * k), (int)(6.4f * k), (int)(3.6f * k), C(30, 40, 56)); c.disc(m, 3.8f * k, 1.9f * k, C(100, 220, 200)); c.disc(m - 0.5f * k, 3.4f * k, 0.7f * k, C(230, 255, 250));
      c.disc(2.8f * k, 7.2f * k, 0.9f * k, C(222, 60, 60)); c.disc(5 * k, 7.2f * k, 0.9f * k, C(80, 200, 90)); c.disc(7.2f * k, 7.2f * k, 0.9f * k, C(70, 130, 240));
      break;
    case I_ITEM_BEACON:
      c.rect((int)(4.2f * k), (int)(0.8f * k), (int)(1.6f * k), (int)(5.6f * k), C(180, 174, 210)); c.disc(m, 1.2f * k, 1.1f * k, C(214, 70, 120));
      c.bevel((int)(0.8f * k), (int)(5.6f * k), (int)(8.4f * k), (int)(3.6f * k), C(96, 80, 134), C(170, 154, 214), C(48, 38, 74)); c.rect((int)(2 * k), (int)(6.4f * k), (int)(2 * k), (int)(1.6f * k), C(20, 16, 34)); c.rect((int)(6 * k), (int)(6.4f * k), (int)(2 * k), (int)(1.6f * k), C(20, 16, 34));
      break;
    case I_PURPLE_SCIENCE: case I_YELLOW_SCIENCE: {
      const bool pu = it == I_PURPLE_SCIENCE;
      c.disc(m, m + 1.4f * k, 3.2f * k, pu ? C(78, 30, 120) : C(150, 110, 10)); c.disc(m, m + 1.2f * k, 2.5f * k, pu ? C(176, 90, 230) : C(246, 208, 50)); c.disc(m - 0.8f * k, m + 0.5f * k, 0.9f * k, pu ? C(235, 200, 255) : C(255, 246, 190));
      c.rect((int)(m - 1.0f * k), (int)(1.2f * k), (int)(2 * k), (int)(2.8f * k), C(186, 204, 214)); c.rect((int)(m - 1.4f * k), (int)(1.0f * k), (int)(2.8f * k), 1, C(236, 244, 250));
    } break;
    case I_LDS:
      plate(C(214, 220, 232), C(250, 252, 255), C(130, 138, 156));
      for (int i = 0; i < 3; i++) c.disc((2.4f + i * 2.6f) * k, 4.8f * k, 0.8f * k, C(60, 66, 82));
      break;
    case I_RCU:
      c.bevel((int)(0.8f * k), (int)(1.2f * k), (int)(8.4f * k), (int)(7.6f * k), C(214, 120, 40), C(255, 190, 110), C(110, 56, 18));
      c.rect((int)(3 * k), (int)(3 * k), (int)(3.6f * k), (int)(3.6f * k), C(28, 28, 34)); c.rect((int)(3.6f * k), (int)(3.6f * k), (int)(2.4f * k), (int)(2.4f * k), C(230, 90, 60));
      c.rect((int)(1.6f * k), (int)(2 * k), (int)(1 * k), 1, C(240, 220, 90)); c.rect((int)(7 * k), (int)(7 * k), (int)(1 * k), 1, C(240, 220, 90));
      break;
    case I_ROCKET_FUEL:
      c.bevel((int)(2 * k), (int)(1.4f * k), (int)(6 * k), (int)(7.6f * k), C(230, 120, 40), C(255, 190, 110), C(120, 56, 18)); c.rect((int)(3.4f * k), (int)(0.6f * k), (int)(3.2f * k), (int)(1 * k), C(70, 74, 86));
      c.disc(m, m + 0.4f * k, 1.6f * k, C(255, 232, 120)); c.disc(m, m + 0.8f * k, 0.8f * k, C(255, 120, 30));
      break;
    case I_ROCKET_PART:
      c.bevel((int)(1.4f * k), (int)(1.2f * k), (int)(7.2f * k), (int)(7.6f * k), C(220, 226, 236), C(255, 255, 255), C(120, 128, 146));
      c.rect((int)(1.4f * k), (int)(4 * k), (int)(7.2f * k), std::max(1, (int)(1.2f * k)), C(60, 110, 210)); c.disc(m, 2.6f * k, 0.7f * k, C(40, 56, 84));
      break;
    case I_SATELLITE:
      c.rect((int)(0.4f * k), (int)(3.4f * k), (int)(3.2f * k), (int)(3 * k), C(30, 60, 150)); c.rect((int)(6.4f * k), (int)(3.4f * k), (int)(3.2f * k), (int)(3 * k), C(30, 60, 150));
      c.rect((int)(0.4f * k), (int)(3.4f * k), (int)(3.2f * k), 1, C(120, 160, 240)); c.rect((int)(6.4f * k), (int)(3.4f * k), (int)(3.2f * k), 1, C(120, 160, 240));
      c.bevel((int)(3.6f * k), (int)(2.6f * k), (int)(2.8f * k), (int)(4.6f * k), C(214, 176, 60), C(255, 232, 140), C(120, 90, 20)); c.disc(m, 1.6f * k, 0.9f * k, C(220, 224, 232)); c.rect((int)(4.8f * k), (int)(1.6f * k), std::max(1, (int)(0.4f * k)), (int)(1.2f * k), C(220, 224, 232));
      break;
    case I_ITEM_SILO:
      c.bevel((int)(0.8f * k), (int)(0.8f * k), (int)(8.4f * k), (int)(8.4f * k), C(112, 118, 128), C(180, 186, 198), C(60, 64, 76)); c.rect((int)(2.6f * k), (int)(2.4f * k), (int)(4.8f * k), (int)(5.2f * k), C(16, 18, 24));
      c.rect((int)(4.4f * k), (int)(0.4f * k), (int)(1.2f * k), (int)(4 * k), C(240, 240, 248)); c.rect((int)(4.4f * k), (int)(0.4f * k), (int)(1.2f * k), (int)(1.2f * k), C(220, 48, 52));
      break;
    case I_STONE_BRICK: plate(C(176, 92, 66), C(222, 140, 108), C(104, 50, 36)); break;
    case I_IRON_GEAR:
      for (int t = 0; t < 8; t++) { float a = t * 0.7854f; c.disc(m + std::cos(a) * 3.4f * k, m + std::sin(a) * 3.4f * k, 1.0f * k, C(150, 158, 174)); }
      c.blob(m, m, 3.0f * k, 0, 2, C(80, 86, 100), C(160, 168, 184), C(232, 238, 248));
      c.disc(m, m, 1.1f * k, C(34, 38, 48));
      break;
    case I_COPPER_CABLE:
      c.disc(m, m + 0.5f * k, 3.6f * k, alpha(C(0, 0, 0), 80));
      for (int t = 0; t < 4; t++) c.disc(m, m - 0.2f * k, (3.6f - t * 0.8f) * k, t & 1 ? C(150, 80, 44) : C(224, 140, 84));
      c.disc(m, m - 0.2f * k, 0.8f * k, C(30, 30, 34));
      break;
    case I_CIRCUIT:
      c.rect((int)(0.8f * k), (int)(1.4f * k), (int)(8.4f * k), (int)(7 * k), alpha(C(0, 0, 0), 80));
      c.bevel((int)(0.4f * k), (int)(1 * k), (int)(8.4f * k), (int)(7 * k), C(48, 150, 82), C(104, 214, 128), C(24, 84, 46));
      c.rect((int)(3 * k), (int)(3 * k), (int)(3.2f * k), (int)(3 * k), C(24, 26, 32)); c.rect((int)(3 * k), (int)(3 * k), (int)(3.2f * k), 1, C(90, 94, 106));
      c.rect((int)(1.5f * k), (int)(2 * k), (int)(1 * k), 1, C(236, 200, 80)); c.rect((int)(7 * k), (int)(6.5f * k), (int)(1 * k), 1, C(236, 200, 80));
      break;
    case I_ITEM_ELECTRIC_DRILL:
    case I_ITEM_DRILL:
      c.bevel((int)(1 * k), (int)(1.5f * k), (int)(8 * k), (int)(7.5f * k), C(78, 82, 92), C(138, 144, 158), C(44, 47, 54));
      c.disc(m - 0.4f * k, m, 2.8f * k, C(176, 134, 56)); c.disc(m - 0.4f * k, m, 2.0f * k, C(18, 18, 22));
      c.disc(m - 0.4f * k, m, 1.0f * k, C(210, 214, 224)); c.rect((int)(7 * k), (int)(2 * k), (int)(1.6f * k), (int)(1.6f * k), C(180, 100, 60));
      if (it == I_ITEM_ELECTRIC_DRILL) { c.rect((int)(1 * k), (int)(7.4f * k), (int)(8 * k), (int)(1.2f * k), C(70, 160, 255)); }
      break;
    case I_ITEM_ELECTRIC_FURNACE:
    case I_ITEM_FURNACE:
      c.bevel((int)(1 * k), (int)(1.5f * k), (int)(8 * k), (int)(7 * k), C(158, 144, 126), C(212, 198, 176), C(84, 74, 64));
      c.disc(m, m - 0.3f * k, 2.4f * k, C(30, 20, 16)); c.disc(m, m - 0.3f * k, 1.7f * k, C(255, 140, 40)); c.disc(m, m - 0.2f * k, 0.8f * k, C(255, 230, 120));
      if (it == I_ITEM_ELECTRIC_FURNACE) { c.rect((int)(1 * k), (int)(7.2f * k), (int)(8 * k), (int)(1.3f * k), C(70, 160, 255)); c.disc(m, m - 0.3f * k, 1.6f * k, C(90, 190, 255)); }
      break;
    case I_ITEM_FAST_BELT: case I_ITEM_EXPRESS_BELT:
    case I_ITEM_UNDERGROUND:
      c.rect((int)(0.5f * k), (int)(2.5f * k), (int)(9 * k), (int)(5 * k), C(60, 64, 74)); c.bevel((int)(4 * k), (int)(1.8f * k), (int)(5.4f * k), (int)(6.4f * k), C(96, 90, 84), C(150, 142, 130), C(40, 38, 34));
      c.line((int)(1.4f * k), (int)(3.4f * k), (int)(2.6f * k), (int)(5 * k), C(226, 186, 52)); c.line((int)(2.6f * k), (int)(5 * k), (int)(1.4f * k), (int)(6.6f * k), C(226, 186, 52));
      break;
    case I_ITEM_SPLITTER:
      c.rect((int)(0.5f * k), (int)(1.6f * k), (int)(9 * k), (int)(2.8f * k), C(60, 64, 74)); c.rect((int)(0.5f * k), (int)(5.6f * k), (int)(9 * k), (int)(2.8f * k), C(60, 64, 74));
      c.bevel((int)(3.4f * k), (int)(0.8f * k), (int)(3.2f * k), (int)(8.4f * k), C(150, 100, 70), C(210, 160, 120), C(80, 50, 34));
      break;
    case I_ITEM_BELT:
      c.rect((int)(0.5f * k), (int)(2.5f * k), (int)(9 * k), (int)(5 * k), C(60, 64, 74));
      c.rect((int)(0.5f * k), (int)(2.5f * k), (int)(9 * k), 1, C(150, 158, 172)); c.rect((int)(0.5f * k), (int)(7 * k), (int)(9 * k), 1, C(26, 28, 34));
      for (int i = 0; i < 2; i++) { int bx = (int)((2.2f + i * 3.4f) * k); c.line(bx, (int)(3.4f * k), bx + (int)(1.2f * k), (int)(5 * k), C(226, 186, 52)); c.line(bx + (int)(1.2f * k), (int)(5 * k), bx, (int)(6.6f * k), C(226, 186, 52)); }
      if (it != I_ITEM_BELT) { Col sc = it == I_ITEM_FAST_BELT ? C(230, 70, 60) : C(70, 140, 235); c.rect((int)(0.5f * k), (int)(2.5f * k), (int)(9 * k), 2, sc); c.rect((int)(0.5f * k), (int)(7 * k), (int)(9 * k), 1, sc); }
      break;
    case I_ITEM_LONG_INSERTER: case I_ITEM_FAST_INSERTER: case I_ITEM_FILTER_INSERTER:
    case I_ITEM_INSERTER:
      c.bevel((int)(1.5f * k), (int)(4 * k), (int)(5 * k), (int)(5 * k), C(70, 76, 86), C(130, 138, 152), C(36, 40, 46));
      c.rect((int)(3.5f * k), (int)(5.8f * k), (int)(6 * k), (int)(1.6f * k) + 1, C(232, 180, 40)); c.rect((int)(8.6f * k), (int)(4.6f * k), 1, (int)(4 * k), C(190, 196, 208));
      c.blob(4 * k, 6.5f * k, 1.3f * k, 0, 2, C(150, 100, 20), C(236, 186, 50), C(255, 238, 150));
      if (it != I_ITEM_INSERTER) { Col dc = it == I_ITEM_LONG_INSERTER ? C(230, 70, 60) : it == I_ITEM_FAST_INSERTER ? C(70, 140, 235) : C(150, 90, 210); c.disc(8 * k, 2.2f * k, 1.4f * k, dc); }
      break;
    case I_ITEM_MEDIUM_POLE:
    case I_ITEM_POLE:
      c.rect((int)(4.2f * k), (int)(1.5f * k), (int)(1.6f * k) + 1, (int)(7.5f * k), C(150, 104, 58)); c.rect((int)(1.5f * k), (int)(2.5f * k), (int)(7 * k), (int)(1 * k) + 1, C(176, 128, 74));
      c.disc(2 * k, 2.3f * k, 0.7f * k, C(200, 220, 228)); c.disc(8 * k, 2.3f * k, 0.7f * k, C(200, 220, 228));
      if (it == I_ITEM_MEDIUM_POLE) { c.rect((int)(4.2f * k), (int)(1.5f * k), (int)(1.6f * k) + 1, (int)(7.5f * k), C(150, 160, 178)); c.rect((int)(1.5f * k), (int)(4.5f * k), (int)(7 * k), (int)(1 * k) + 1, C(190, 200, 216)); }
      break;
    case I_ITEM_GENERATOR:
      c.bevel((int)(1 * k), (int)(3 * k), (int)(8 * k), (int)(6 * k), C(92, 104, 122), C(150, 164, 186), C(46, 54, 68));
      c.rect((int)(6.5f * k), (int)(0.8f * k), (int)(2 * k), (int)(3 * k), C(130, 104, 90)); c.disc(3.8f * k, 6 * k, 1.5f * k, C(255, 150, 40));
      break;
    case I_ITEM_SOLAR:
      c.bevel((int)(0.8f * k), (int)(1.5f * k), (int)(8.4f * k), (int)(7 * k), C(150, 158, 172), C(210, 218, 230), C(70, 78, 92));
      c.rect((int)(1.8f * k), (int)(2.5f * k), (int)(6.4f * k), (int)(5 * k), C(34, 72, 150)); c.line((int)(3 * k), (int)(7 * k), (int)(7 * k), (int)(3 * k), C(120, 170, 235));
      break;
    case I_ITEM_ACCUMULATOR:
      c.bevel((int)(1 * k), (int)(2.5f * k), (int)(8 * k), (int)(6.5f * k), C(70, 120, 92), C(120, 180, 140), C(32, 64, 48));
      c.rect((int)(2.5f * k), (int)(1.2f * k), (int)(1.6f * k), (int)(1.4f * k) + 1, C(220, 220, 230)); c.rect((int)(6 * k), (int)(1.2f * k), (int)(1.6f * k), (int)(1.4f * k) + 1, C(220, 220, 230));
      c.rect((int)(2.5f * k), (int)(4.5f * k), (int)(5 * k), (int)(1 * k) + 1, C(120, 240, 150));
      break;
    case I_ITEM_CHEST:
      c.bevel((int)(1 * k), (int)(2 * k), (int)(8 * k), (int)(7 * k), C(162, 114, 62), C(212, 160, 96), C(86, 56, 30));
      c.rect((int)(2.6f * k), (int)(2 * k), (int)(1 * k) + 1, (int)(7 * k), C(104, 110, 122)); c.rect((int)(6.4f * k), (int)(2 * k), (int)(1 * k) + 1, (int)(7 * k), C(104, 110, 122));
      c.rect((int)(4.4f * k), (int)(5.5f * k), (int)(1.4f * k) + 1, (int)(1.8f * k), C(230, 190, 70));
      break;
    case I_ITEM_RAIL:
      c.rect((int)(1 * k), (int)(2.5f * k), (int)(8 * k), (int)(5.5f * k), alpha(C(0, 0, 0), 70));
      for (int i = 0; i < 4; i++) c.rect((int)((1.0f + i * 2.2f) * k), (int)(2 * k), std::max(1, (int)(1.2f * k)), (int)(6 * k), C(112, 76, 46));
      c.rect((int)(0.5f * k), (int)(3 * k), (int)(9 * k), std::max(1, (int)(0.9f * k)), C(190, 198, 212));
      c.rect((int)(0.5f * k), (int)(6 * k), (int)(9 * k), std::max(1, (int)(0.9f * k)), C(190, 198, 212));
      break;
    case I_ITEM_TRAIN_STOP:
      c.rect((int)(4.6f * k), (int)(3 * k), std::max(1, (int)(0.9f * k)), (int)(6 * k), C(120, 126, 142));
      c.bevel((int)(1.5f * k), (int)(0.8f * k), (int)(7 * k), (int)(4.4f * k), C(214, 56, 50), C(255, 128, 110), C(120, 24, 24));
      c.rect((int)(2.5f * k), (int)(1.8f * k), (int)(5 * k), (int)(2.4f * k), C(246, 244, 236));
      break;
    case I_ITEM_LOCOMOTIVE: case I_ITEM_WAGON: {
      bool lo = it == I_ITEM_LOCOMOTIVE;
      c.rect((int)(0.8f * k), (int)(3.4f * k), (int)(9 * k), (int)(4.4f * k), alpha(C(0, 0, 0), 80));
      c.bevel((int)(0.5f * k), (int)(2.6f * k), (int)(9 * k), (int)(4.6f * k), lo ? C(196, 54, 44) : C(120, 130, 148), lo ? C(240, 120, 98) : C(190, 200, 216), lo ? C(110, 26, 26) : C(60, 68, 84));
      if (lo) { c.rect((int)(1.4f * k), (int)(3.4f * k), (int)(2.4f * k), (int)(2.6f * k), C(120, 190, 226)); c.rect((int)(8.4f * k), (int)(4 * k), std::max(1, (int)(0.8f * k)), (int)(1.4f * k), C(255, 238, 150)); }
      else c.rect((int)(1.6f * k), (int)(3.4f * k), (int)(6.8f * k), (int)(2.6f * k), C(44, 38, 34));
      c.rect((int)(1.5f * k), (int)(7.4f * k), (int)(2 * k), (int)(1 * k), C(30, 32, 40)); c.rect((int)(6.5f * k), (int)(7.4f * k), (int)(2 * k), (int)(1 * k), C(30, 32, 40));
    } break;
    case I_AMMO:
      c.rect((int)(1.5f * k), (int)(3 * k), (int)(7 * k), (int)(5 * k), alpha(C(0, 0, 0), 70));
      c.bevel((int)(1 * k), (int)(2 * k), (int)(7.5f * k), (int)(5.5f * k), C(176, 138, 52), C(232, 200, 110), C(98, 70, 22));
      for (int i = 0; i < 4; i++) c.rect((int)((1.8f + i * 1.7f) * k), (int)(2.8f * k), std::max(1, (int)(1.0f * k)), (int)(3.6f * k), C(236, 214, 150));
      break;
    case I_ITEM_TURRET:
      c.bevel((int)(1 * k), (int)(2.4f * k), (int)(8 * k), (int)(6 * k), C(98, 108, 90), C(160, 172, 144), C(46, 52, 40));
      c.rect((int)(3 * k), (int)(4.2f * k), (int)(4 * k), (int)(2.4f * k), C(54, 60, 48)); c.rect((int)(6 * k), (int)(4.4f * k), (int)(3.4f * k), std::max(1, (int)(0.8f * k)), C(30, 32, 28)); c.rect((int)(6 * k), (int)(5.6f * k), (int)(3.4f * k), std::max(1, (int)(0.8f * k)), C(30, 32, 28));
      break;
    case I_SHELL:
      c.disc(m, m + 1.8f * k, 2.2f * k, alpha(C(0, 0, 0), 70));
      c.bevel((int)(3.8f * k), (int)(2 * k), (int)(2.4f * k), (int)(6 * k), C(176, 138, 52), C(236, 206, 120), C(98, 70, 22));
      c.rect((int)(3.8f * k), (int)(1.2f * k), (int)(2.4f * k), (int)(1.6f * k), C(150, 64, 44)); c.rect((int)(3.8f * k), (int)(3.6f * k), (int)(2.4f * k), std::max(1, (int)(0.6f * k)), C(60, 50, 30));
      break;
    case I_ITEM_ARTILLERY:
      c.bevel((int)(1 * k), (int)(3 * k), (int)(8 * k), (int)(5.5f * k), C(92, 102, 84), C(158, 172, 140), C(44, 50, 38));
      c.rect((int)(4 * k), (int)(4.4f * k), (int)(5.6f * k), std::max(1, (int)(1.4f * k)), C(60, 66, 54)); c.disc(4.2f * k, 5.2f * k, 1.7f * k, C(130, 140, 118));
      break;
    case I_ITEM_WALL:
      c.bevel((int)(1 * k), (int)(2 * k), (int)(8 * k), (int)(6.5f * k), C(150, 142, 128), C(212, 204, 186), C(78, 72, 62));
      c.rect((int)(1.5f * k), (int)(4.5f * k), (int)(7 * k), std::max(1, (int)(0.5f * k)), C(96, 90, 80)); c.rect((int)(5 * k), (int)(2.5f * k), std::max(1, (int)(0.5f * k)), (int)(2 * k), C(96, 90, 80));
      break;
    case I_PLASTIC: plate(C(226, 226, 234), C(255, 255, 255), C(150, 154, 170)); break;
    case I_SULFUR: lump(C(170, 150, 20), C(236, 214, 60), C(255, 250, 150), C(255, 255, 220), 9); break;
    case I_SOLID_FUEL: plate(C(54, 46, 40), C(120, 96, 76), C(24, 20, 18)); c.put((int)(4 * k), (int)(4 * k), C(255, 150, 40)); c.put((int)(6 * k), (int)(5 * k), C(255, 190, 70)); break;
    case I_ADV_CIRCUIT: plate(C(176, 56, 52), C(240, 120, 110), C(96, 24, 24)); c.rect((int)(3 * k), (int)(4 * k), (int)(3 * k), (int)(2 * k), C(40, 40, 52)); break;
    case I_ITEM_PIPE: case I_ITEM_PIPE_UG:
      c.rect((int)(0.8f * k), (int)(3.4f * k), (int)(8.4f * k), (int)(3.2f * k), C(70, 78, 94)); c.rect((int)(0.8f * k), (int)(3.4f * k), (int)(8.4f * k), (int)(1.2f * k), C(190, 200, 214));
      c.rect((int)(0.4f * k), (int)(2.6f * k), (int)(1.4f * k), (int)(4.8f * k), C(120, 130, 146));
      if (it == I_ITEM_PIPE_UG) c.rect((int)(5 * k), (int)(2 * k), (int)(3 * k), (int)(6 * k), C(40, 44, 56));
      break;
    case I_ITEM_OFFSHORE_PUMP:
      c.bevel((int)(2.2f * k), (int)(2.5f * k), (int)(5.6f * k), (int)(6 * k), C(120, 130, 146), C(184, 194, 210), C(62, 70, 86)); c.rect((int)(0.4f * k), (int)(4 * k), (int)(2 * k), (int)(3 * k), C(50, 110, 200)); c.rect((int)(7.8f * k), (int)(4.5f * k), (int)(2 * k), (int)(2 * k), C(90, 150, 240));
      break;
    case I_ITEM_TANK:
      c.bevel((int)(1.2f * k), (int)(1.5f * k), (int)(7.6f * k), (int)(7 * k), C(120, 130, 146), C(190, 200, 216), C(62, 70, 86)); c.rect((int)(3.8f * k), (int)(2.5f * k), (int)(2.4f * k), (int)(5 * k), C(30, 34, 44)); c.rect((int)(3.8f * k), (int)(5 * k), (int)(2.4f * k), (int)(2.5f * k), C(70, 130, 230));
      break;
    case I_ITEM_PUMPJACK:
      c.rect((int)(1 * k), (int)(7 * k), (int)(8 * k), (int)(1.8f * k), C(70, 60, 50)); c.line((int)(3 * k), (int)(7 * k), (int)(5 * k), (int)(3 * k), C(160, 170, 186)); c.line((int)(7 * k), (int)(7 * k), (int)(5 * k), (int)(3 * k), C(160, 170, 186));
      c.line((int)(1 * k), (int)(2.2f * k), (int)(9 * k), (int)(4 * k), C(240, 160, 40)); c.disc(1.4f * k, 2.4f * k, 1.1f * k, C(240, 200, 70));
      break;
    case I_ITEM_BOILER:
      c.bevel((int)(0.8f * k), (int)(2.5f * k), (int)(8.4f * k), (int)(6 * k), C(112, 72, 62), C(170, 118, 100), C(58, 34, 30)); c.rect((int)(6.5f * k), (int)(0.8f * k), (int)(1.8f * k), (int)(2 * k), C(90, 96, 112)); c.disc(3.2f * k, 6.4f * k, 1.2f * k, C(255, 150, 40));
      break;
    case I_ITEM_ENGINE:
      c.bevel((int)(0.6f * k), (int)(3 * k), (int)(8.8f * k), (int)(4 * k), C(152, 98, 58), C(214, 150, 96), C(84, 52, 30)); c.disc(3.4f * k, 5 * k, 2.2f * k, C(100, 108, 124)); c.disc(3.4f * k, 5 * k, 0.8f * k, C(230, 190, 70)); c.rect((int)(6 * k), (int)(3.6f * k), (int)(2.6f * k), (int)(2.8f * k), C(130, 138, 154));
      break;
    case I_ITEM_REFINERY:
      c.rect((int)(0.8f * k), (int)(7.4f * k), (int)(8.4f * k), (int)(1.6f * k), C(90, 98, 114)); c.bevel((int)(1 * k), (int)(3 * k), (int)(2.4f * k), (int)(4.6f * k), C(176, 184, 198), C(228, 234, 244), C(100, 108, 126));
      c.bevel((int)(3.8f * k), (int)(1 * k), (int)(2.6f * k), (int)(6.6f * k), C(176, 184, 198), C(228, 234, 244), C(100, 108, 126)); c.bevel((int)(7 * k), (int)(3.6f * k), (int)(2 * k), (int)(4 * k), C(176, 184, 198), C(228, 234, 244), C(100, 108, 126));
      c.disc(5.1f * k, 0.8f * k, 0.7f * k, C(255, 170, 50));
      break;
    case I_ITEM_CHEM_PLANT:
      c.bevel((int)(0.8f * k), (int)(1.2f * k), (int)(8.4f * k), (int)(7.8f * k), C(56, 116, 112), C(110, 176, 168), C(28, 66, 64)); c.rect((int)(1.8f * k), (int)(2.2f * k), (int)(2.8f * k), (int)(3.6f * k), C(24, 30, 36)); c.rect((int)(5.4f * k), (int)(2.2f * k), (int)(2.8f * k), (int)(3.6f * k), C(24, 30, 36));
      c.rect((int)(2 * k), (int)(4 * k), (int)(2.4f * k), (int)(1.6f * k), C(150, 90, 200)); c.rect((int)(5.6f * k), (int)(4.4f * k), (int)(2.4f * k), (int)(1.2f * k), C(210, 150, 40));
      break;
    case I_ITEM_ASSEMBLER:
      c.bevel((int)(0.8f * k), (int)(1 * k), (int)(8.4f * k), (int)(8 * k), C(76, 102, 134), C(136, 166, 200), C(40, 56, 80));
      c.disc(m, m, 2.6f * k, C(170, 178, 192)); c.disc(m, m, 1.9f * k, C(98, 106, 122)); c.disc(m, m, 0.8f * k, C(34, 38, 48));
      break;
    default: break;
  }
  return c;
}

// ------------------------------------------------------------------ engineer
Canvas playerSprite(int dir8, int frame) {
  Canvas c(32, 36);
  float ang = dir8 * 0.7853982f, fx = std::cos(ang), fy = std::sin(ang);  // facing vector (screen space)
  float px = -fy, py = fx;                                                 // perpendicular (his right-hand side on screen)
  float swing = frame == 1 ? 1.0f : frame == 3 ? -1.0f : 0.0f;
  float cx = 16, cy = 22;                                                  // feet anchor
  // ground shadow
  c.disc(cx, cy + 1.5f, 8.5f, alpha(C(0, 0, 0), 60)); c.disc(cx, cy + 1.5f, 6.5f, alpha(C(0, 0, 0), 40));
  struct Part { float y; int kind; float ox, oy; };
  std::vector<Part> parts;
  float bob = (frame == 1 || frame == 3) ? -1.0f : 0.0f;
  for (int side = -1; side <= 1; side += 2) {
    float lead = swing * side * 3.0f;
    parts.push_back({cy + (py * side * 3.0f + fy * lead), 0, cx + px * side * 3.0f + fx * lead, cy + py * side * 3.0f + fy * lead});
    float al = -swing * side * 2.5f;
    parts.push_back({cy - 8 + bob + py * side * 7.0f + fy * al, 1, cx + px * side * 7.0f + fx * al, cy - 9 + bob + py * side * 7.0f + fy * al});
  }
  parts.push_back({cy - 8 + bob - fy * 5.0f, 2, cx - fx * 5.5f, cy - 10 + bob - fy * 5.5f});   // backpack
  parts.push_back({cy - 8 + bob, 3, cx, cy - 9 + bob});                                         // torso
  parts.push_back({cy - 8.1f + bob + fy * 0.5f, 4, cx + fx * 2.0f, cy - 15 + bob + fy * 1.8f}); // head
  std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.y < b.y; });
  for (auto& p : parts) {
    switch (p.kind) {
      case 0: c.blob(p.ox, p.oy, 2.7f, 0, 1, C(26, 28, 34), C(62, 66, 76), C(120, 126, 140), 0.8f, 3); break;               // boots
      case 1: c.blob(p.ox, p.oy, 2.9f, 0, 2, C(150, 70, 20), C(228, 128, 36), C(255, 190, 90), 1.0f, 3); break;            // arms
      case 2: c.blob(p.ox, p.oy, 4.6f, 0.05f, 3, C(56, 60, 70), C(110, 116, 130), C(176, 182, 196), 1.1f, 4); c.rect((int)p.ox - 1, (int)p.oy - 1, 2, 3, C(230, 190, 60)); break;  // pack
      case 3: c.blob(p.ox, p.oy, 6.6f, 0.04f, 4, C(150, 66, 18), C(232, 132, 36), C(255, 196, 100), 1.15f, 5);             // torso
              c.rect((int)(p.ox - 5 + px * 0), (int)(p.oy + 3), 10, 1, alpha(C(40, 20, 8), 120)); break;
      case 4: c.blob(p.ox, p.oy, 5.4f, 0, 5, C(150, 160, 178), C(214, 222, 236), C(255, 255, 255), 1.0f, 5);              // helmet
              c.blob(p.ox + fx * 3.0f, p.oy + fy * 2.6f + 0.5f, 2.9f, 0, 6, C(10, 24, 40), C(30, 70, 110), C(120, 200, 240), 0.85f, 3); break;  // visor
    }
  }
  return c;
}

// ------------------------------------------------------------------ fx / font
Canvas smokeTex() {
  Canvas c(24, 24);
  for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) {
    float d = std::hypot(x + 0.5f - 12, y + 0.5f - 12) / 12.0f;
    float a = clamp01(1 - d); a = a * a * (3 - 2 * a);
    float lump = 0.85f + 0.15f * std::sin(x * 0.9f) * std::cos(y * 0.8f);
    c.set(x, y, C(210, 210, 214, (int)(255 * a * lump)));
  }
  return c;
}
Canvas glowTex() {
  Canvas c(96, 96);
  for (int y = 0; y < 96; y++) for (int x = 0; x < 96; x++) {
    float d = std::hypot(x + 0.5f - 48, y + 0.5f - 48) / 48.0f, a = clamp01(1 - d); a *= a;
    c.set(x, y, C(255, 150, 60, (int)(255 * a)));
  }
  return c;
}
Canvas vignetteTex() {
  Canvas c(128, 72);
  for (int y = 0; y < 72; y++) for (int x = 0; x < 128; x++) {
    float dx = (x + 0.5f - 64) / 64.0f, dy = (y + 0.5f - 36) / 36.0f;
    float d = std::sqrt(dx * dx * 0.55f + dy * dy * 0.75f), a = clamp01((d - 0.55f) / 0.75f);
    c.set(x, y, C(6, 10, 16, (int)(150 * a * a)));
  }
  return c;
}

// Classic 5x7 bitmap font rows, ASCII 32..95 (letters upper-case; lower-case mapped at draw time).
const uint8_t kFont[64][7] = {
  {0,0,0,0,0,0,0},{4,4,4,4,4,0,4},{10,10,10,0,0,0,0},{10,10,31,10,31,10,10},{4,15,20,14,5,30,4},{24,25,2,4,8,19,3},{12,18,20,8,21,18,13},{4,4,8,0,0,0,0},
  {2,4,8,8,8,4,2},{8,4,2,2,2,4,8},{0,4,21,14,21,4,0},{0,4,4,31,4,4,0},{0,0,0,0,12,4,8},{0,0,0,31,0,0,0},{0,0,0,0,0,12,12},{1,1,2,4,8,16,16},
  {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},{2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
  {14,17,17,14,17,17,14},{14,17,17,15,1,2,12},{0,12,12,0,12,12,0},{0,12,12,0,12,4,8},{2,4,8,16,8,4,2},{0,0,31,0,31,0,0},{8,4,2,1,2,4,8},{14,17,1,2,4,0,4},
  {14,17,23,21,23,16,14},{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{28,18,17,17,17,18,28},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},
  {17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,17,25,21,19,17,17},{14,17,17,17,17,17,14},
  {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},
  {17,17,10,4,10,17,17},{17,17,17,10,4,4,4},{31,1,2,4,8,16,31},{14,8,8,8,8,8,14},{16,16,8,4,2,1,1},{14,2,2,2,2,2,14},{4,10,17,0,0,0,0},{0,0,0,0,0,0,31},
};

}  // namespace


// ------------------------------------------------------------------ trains
// Rail tile: ballast bed, sleepers and two steel rails. Bit d of `mask` = a rail continues toward Dir d (E,S,W,N).
Canvas railSprite(int mask) {
  Canvas c(32, 32);
  Rng rg(500 + mask);
  const int ux[4] = {1, 0, -1, 0}, uy[4] = {0, 1, 0, -1};
  struct Pt { float x, y, nx, ny; };
  std::vector<std::vector<Pt>> paths;
  int bits = 0; for (int d = 0; d < 4; d++) if (mask >> d & 1) bits++;
  auto arm = [&](int d) { std::vector<Pt> v; for (int s = 0; s <= 17; s++) v.push_back({16.0f + ux[d] * s, 16.0f + uy[d] * s, (float)-uy[d], (float)ux[d]}); paths.push_back(v); };
  if (bits == 2 && !((mask & 5) == 5) && !((mask & 10) == 10)) {   // 90 degree curve: an arc around the shared tile corner
    int a = -1, b = -1; for (int d = 0; d < 4; d++) if (mask >> d & 1) (a < 0 ? a : b) = d;
    const float cx = 16 + 16 * (ux[a] + ux[b]) + 0.0f, cy = 16 + 16 * (uy[a] + uy[b]);
    std::vector<Pt> v;
    for (int i = 0; i <= 80; i++) {
      float th = 1.5707963f * i / 80;
      float px = cx + 16 * (-ux[b] * std::cos(th) - ux[a] * std::sin(th)), py = cy + 16 * (-uy[b] * std::cos(th) - uy[a] * std::sin(th));
      float tx = 16 * (ux[b] * std::sin(th) - ux[a] * std::cos(th)), ty = 16 * (uy[b] * std::sin(th) - uy[a] * std::cos(th));
      float l = std::hypot(tx, ty); v.push_back({px, py, -ty / l, tx / l});
    }
    paths.push_back(v);
  } else if (bits <= 1) { arm(mask ? (mask & 1 ? 0 : mask & 2 ? 1 : mask & 4 ? 2 : 3) : 0); arm(mask ? ((mask & 1 ? 0 : mask & 2 ? 1 : mask & 4 ? 2 : 3) + 2) & 3 : 2); }
  else for (int d = 0; d < 4; d++) if (mask >> d & 1) arm(d);
  // ballast bed
  for (auto& v : paths) for (auto& q : v) for (int o = -7; o <= 7; o++) {
    int x = (int)std::floor(q.x + q.nx * o), y = (int)std::floor(q.y + q.ny * o);
    float h = rg.f(); bool edge = std::abs(o) >= 6;
    c.put(x, y, edge ? C(92, 88, 82, 200) : h < 0.3f ? C(124, 118, 108) : h < 0.65f ? C(142, 136, 124) : C(110, 106, 98));
  }
  // sleepers every 4 px of track length
  for (auto& v : paths) for (size_t i = 0; i < v.size(); i++) {
    const int step = v.size() > 40 ? 10 : 4;
    if ((int)i % step != 2) continue;
    for (int o = -6; o <= 6; o++) {
      int x = (int)std::floor(v[i].x + v[i].nx * o), y = (int)std::floor(v[i].y + v[i].ny * o);
      c.put(x, y, C(96, 66, 40)); c.put(x + (v[i].ny != 0 ? 1 : 0), y + (v[i].nx != 0 ? 1 : 0), C(70, 46, 28));
    }
  }
  // steel rails
  for (auto& v : paths) for (auto& q : v) for (int side = -1; side <= 1; side += 2) {
    int x = (int)std::floor(q.x + q.nx * 3 * side), y = (int)std::floor(q.y + q.ny * 3 * side);
    c.put(x, y, C(150, 158, 170)); c.put(x + 1, y, C(92, 98, 112)); c.put(x, y + 1, C(92, 98, 112));
  }
  return c;
}

// Train-stop sign on a post, drawn in the top-left corner so the rail stays clear (the renderer adds the station number).
Canvas trainStopSprite() {
  Canvas c(32, 32);
  c.rect(5, 15, 2, 12, C(70, 74, 86)); c.rect(5, 15, 1, 12, C(120, 126, 142));
  c.rect(2, 26, 8, 3, alpha(C(0, 0, 0), 90)); c.bevel(3, 25, 6, 3, C(110, 116, 130), C(170, 178, 194), C(60, 66, 80));
  c.rect(3, 3, 16, 14, alpha(C(0, 0, 0), 90)); c.bevel(2, 2, 15, 13, C(214, 56, 50), C(255, 128, 110), C(120, 24, 24));
  c.rect(4, 4, 11, 9, C(246, 244, 236)); c.rect(4, 12, 11, 1, C(190, 188, 178));
  c.rivet(3, 3); c.rivet(14, 3);
  return c;
}

// Car sprites face east, 64x32 (two tiles long, centred), so one texture rotates onto any rail heading.
void carBase(Canvas& c, Col body, Col hi, Col lo, bool loco) {
  c.rect(4, 8, 58, 22, alpha(C(0, 0, 0), 70));   // soft shadow
  for (int b = 0; b < 2; b++) {                    // bogies with visible wheels
    int bx = b ? 40 : 8;
    c.bevel(bx, 4, 16, 3, C(36, 38, 46), C(80, 84, 96), C(18, 20, 26)); c.bevel(bx, 25, 16, 3, C(36, 38, 46), C(80, 84, 96), C(18, 20, 26));
    for (int w = 0; w < 3; w++) { c.disc(bx + 3 + w * 5, 5.5f, 2.0f, C(22, 24, 30)); c.disc(bx + 3 + w * 5, 26.5f, 2.0f, C(22, 24, 30)); c.put(bx + 3 + w * 5, 5, C(110, 116, 128)); c.put(bx + 3 + w * 5, 26, C(110, 116, 128)); }
  }
  c.bevel(1, 14, 5, 4, C(60, 64, 76), C(120, 126, 142), C(30, 32, 40));    // couplers
  c.bevel(58, 14, 5, 4, C(60, 64, 76), C(120, 126, 142), C(30, 32, 40));
  c.bevel(5, 7, 54, 18, C(54, 58, 70), C(110, 116, 132), C(28, 30, 38));   // underframe
  c.bevel(6, 8, 52, 16, body, hi, lo);
  (void)loco;
}
Canvas locoSprite() {
  Canvas c(64, 32);
  Col body = C(196, 54, 44), hi = C(238, 112, 92), lo = C(110, 26, 26);
  carBase(c, body, hi, lo, true);
  c.bevel(7, 9, 20, 14, C(150, 38, 34), hi, lo);                          // cab roof
  c.rect(9, 11, 6, 10, C(70, 130, 170)); c.rect(9, 11, 6, 2, C(150, 210, 236)); c.rect(9, 11, 1, 10, C(150, 210, 236));   // glass
  c.rect(16, 11, 9, 10, C(124, 30, 28)); for (int i = 0; i < 4; i++) c.rect(17, 12 + i * 2 + (i > 1), 7, 1, C(86, 20, 20));  // roof grille
  c.rect(28, 9, 29, 14, C(40, 42, 52));                                    // engine hood
  c.bevel(28, 9, 29, 14, C(172, 46, 40), hi, lo);
  for (int i = 0; i < 4; i++) { int fx = 33 + i * 6; c.disc(fx, 16, 2.6f, C(34, 36, 44)); c.disc(fx, 16, 1.7f, C(70, 74, 88)); c.put(fx, 16, C(150, 156, 170)); }   // fans
  for (int x = 29; x < 56; x += 3) c.rect(x, 10, 1, 1, C(236, 190, 70));
  c.rect(28, 23, 29, 1, C(236, 190, 70)); c.rect(7, 23, 20, 1, C(236, 190, 70)); c.rect(7, 8, 50, 1, C(236, 190, 70));  // safety stripes
  c.disc(25, 16, 2.2f, C(54, 56, 66)); c.disc(25, 15.5f, 1.4f, C(120, 126, 142));     // chimney pot
  c.rect(58, 11, 2, 3, C(255, 238, 150)); c.rect(58, 18, 2, 3, C(255, 238, 150));      // headlights
  c.rivet(8, 24); c.rivet(54, 9); c.rivet(54, 23); c.rivet(27, 9);
  return c;
}
Canvas wagonSprite() {
  Canvas c(64, 32);
  carBase(c, C(110, 120, 138), C(176, 186, 204), C(58, 66, 84), false);
  c.rect(8, 10, 48, 12, C(40, 34, 30));                                    // open hold
  c.bevel(7, 9, 50, 14, C(40, 34, 30), C(136, 146, 164), C(40, 44, 56));
  Rng rg(77);
  for (int i = 0; i < 90; i++) { int x = 9 + rg.i(46), y = 11 + rg.i(10); c.put(x, y, rg.f() < 0.5f ? C(60, 52, 46) : C(30, 26, 24)); }
  for (int x = 16; x < 56; x += 10) { c.rect(x, 9, 2, 14, C(138, 148, 166)); c.rect(x + 1, 9, 1, 14, C(84, 92, 108)); }   // ribs
  c.rivet(8, 10); c.rivet(54, 10); c.rivet(8, 21); c.rivet(54, 21);
  return c;
}


// ------------------------------------------------------------------ detailed machine sprites (native resolution: 32 px per tile)
// Shared detail toolkit: ambient-occlusion drop shadow, brushed-metal shading, vents, hazard stripes, bolts.
void aoShadow(Canvas& c, int x, int y, int w, int h) {   // soft contact shadow, strongest right under the body
  for (int i = 4; i >= 1; i--) c.rect(x - i + 2, y - i + 3, w + 2 * i - 1, h + 2 * i - 1, alpha(C(0, 0, 0), 16));
}
void metalPlate(Canvas& c, int x, int y, int w, int h, Col base, uint32_t seed) {   // brushed panel: base, top-left lit, streak noise
  Rng r(seed);
  c.bevel(x, y, w, h, base, mul(base, 1.38f), mul(base, 0.6f));
  for (int j = 1; j < h - 1; j++) { int a = (int)(r.f() * 10) - 4; if (a) c.rect(x + 1, y + j, w - 2, 1, alpha(a > 0 ? C(255, 255, 255) : C(0, 0, 0), std::abs(a) * 3)); }
}
void ventGrille(Canvas& c, int x, int y, int w, int h, Col slot) {
  c.rect(x, y, w, h, mul(slot, 0.55f));
  for (int j = 1; j < h; j += 3) { c.rect(x + 1, y + j, w - 2, 2, slot); c.rect(x + 1, y + j + 2 < y + h ? y + j + 2 : y + j, w - 2, 1, alpha(C(255, 255, 255), 30)); }
}
void hazard(Canvas& c, int x, int y, int w, int h) {
  for (int i = 0; i < w; i++) c.rect(x + i, y, 1, h, (((i + 0) / 4) & 1) ? C(34, 34, 38) : C(232, 184, 40));
  c.rect(x, y, w, 1, alpha(C(255, 255, 255), 60)); c.rect(x, y + h - 1, w, 1, alpha(C(0, 0, 0), 90));
}
void bolt(Canvas& c, int x, int y) { c.disc(x + 0.5f, y + 0.5f, 1.5f, C(36, 38, 46)); c.disc(x + 0.3f, y + 0.3f, 1.0f, C(150, 156, 168)); c.put(x, y, C(220, 224, 232)); }
void pipeH(Canvas& c, int x, int y, int w, int th, Col col) {   // cylindrical horizontal pipe, shaded top to bottom
  for (int j = 0; j < th; j++) { float f = (float)j / std::max(1, th - 1); float l = 1.25f - 0.8f * f; if (j == 1) l += 0.15f; c.rect(x, y + j, w, 1, mul(col, l)); }
}
void pipeV(Canvas& c, int x, int y, int th, int h, Col col) {
  for (int i = 0; i < th; i++) { float f = (float)i / std::max(1, th - 1); float l = 1.25f - 0.8f * f; if (i == 1) l += 0.15f; c.rect(x + i, y, 1, h, mul(col, l)); }
}
void gaugeDial(Canvas& c, float cx, float cy, float r, float needle) {
  c.disc(cx, cy, r + 1, C(40, 42, 50)); c.disc(cx, cy, r, C(228, 230, 222)); c.disc(cx, cy, r - 1.5f, C(210, 214, 206));
  float a = 3.6f + needle * 2.4f; c.line((int)cx, (int)cy, (int)(cx + std::cos(a) * (r - 1.5f)), (int)(cy + std::sin(a) * (r - 1.5f)), C(190, 40, 36));
  c.put((int)cx, (int)cy, C(30, 30, 34));
}

Canvas drillBody64() {   // 2x2: riveted frame, hazard-striped skirt, brass-ringed pit, exhaust stack, side motor housing and a gauge
  Canvas c(64, 64);
  aoShadow(c, 3, 3, 58, 56);
  metalPlate(c, 3, 3, 58, 53, C(88, 92, 104), 11);
  c.rect(5, 5, 54, 49, C(72, 76, 88)); c.rect(5, 5, 54, 1, C(120, 126, 142));
  for (int i = 0; i < 4; i++) { c.rect(9, 10 + i * 10, 6, 4, C(48, 51, 60)); c.rect(9, 10 + i * 10, 6, 1, C(96, 102, 116)); }   // louvres on the west flank
  metalPlate(c, 3, 56, 58, 6, C(52, 55, 64), 12); hazard(c, 5, 57, 54, 4);
  bolt(c, 6, 6); bolt(c, 54, 6); bolt(c, 6, 49); bolt(c, 54, 49);
  // central pit with a stepped brass ring and ore flecks
  c.disc(31.5f, 30, 22.5f, C(26, 28, 34)); c.disc(31.5f, 30, 21.2f, C(196, 150, 66));
  c.disc(31.5f, 30, 19.6f, C(124, 90, 38)); c.disc(31.5f, 30, 18.4f, C(214, 170, 82)); c.disc(31.5f, 30, 17.3f, C(38, 30, 22));
  c.disc(31.5f, 30, 16.2f, C(14, 14, 18));
  Rng r(31);
  for (int i = 0; i < 90; i++) { float a = i * 0.71f, rr = 1.5f + r.f() * 13.5f; int px = (int)(31.5f + std::cos(a) * rr), py = (int)(30 + std::sin(a) * rr); c.put(px, py, r.f() < 0.5f ? C(32, 32, 42) : C(54, 48, 46)); }
  // exhaust stack (top-right) with a heat-tinted rim
  c.disc(51.5f, 16, 8.5f, C(30, 32, 38)); c.blob(51.5f, 16, 7.4f, 0, 5, C(80, 46, 34), C(150, 88, 60), C(214, 146, 106));
  c.disc(51.5f, 16, 4.0f, C(10, 10, 12)); c.disc(50.5f, 15, 1.2f, alpha(C(255, 255, 255), 60));
  // gauge and status lamp housing near bottom-left
  c.bevel(8, 42, 12, 11, C(50, 54, 64), C(100, 106, 120), C(24, 26, 32)); gaugeDial(c, 14, 47.5f, 3.6f, 0.65f);
  pipeV(c, 46, 28, 4, 22, C(120, 128, 142)); c.rect(44, 27, 8, 2, C(160, 168, 184)); c.rect(44, 50, 8, 2, C(60, 64, 76));   // feed pipe
  return c;
}
Canvas drillHead44() {
  Canvas c(44, 44);
  c.disc(22, 23.5f, 20, alpha(C(0, 0, 0), 60));
  for (int k = 0; k < 3; k++) {
    float a = k * 2.0944f - 1.5708f;
    for (int s = 2; s < 20; s++) {
      float x = 22 + std::cos(a) * s, y = 22 + std::sin(a) * s;
      float w = s > 14 ? 4.4f : 3.0f - s * 0.04f;
      c.disc(x, y, w, s > 14 ? C(228, 232, 240) : C(146, 152, 166));
      c.disc(x - 0.8f, y - 0.8f, w * 0.55f, s > 14 ? C(255, 255, 255) : C(188, 194, 208));
    }
    c.disc(22 + std::cos(a) * 18.4f, 22 + std::sin(a) * 18.4f, 1.6f, C(255, 255, 255));
  }
  c.blob(22, 22, 8.4f, 0, 1, C(52, 56, 66), C(146, 152, 168), C(236, 240, 248));
  c.disc(22, 22, 3.2f, C(32, 34, 40)); c.disc(21.4f, 21.4f, 1.3f, C(190, 196, 208));
  return c;
}
Canvas drillChute24() {   // output spout + belt-mount lip, pivoting on the body centre
  Canvas c(24, 28);
  c.rect(1, 6, 20, 20, alpha(C(0, 0, 0), 60));
  metalPlate(c, 0, 4, 20, 20, C(96, 102, 116), 21);
  c.rect(3, 8, 12, 12, C(18, 20, 24)); c.rect(3, 8, 12, 1, C(6, 6, 8)); c.rect(14, 8, 1, 12, alpha(C(255, 255, 255), 30));
  metalPlate(c, 18, 0, 6, 28, C(66, 70, 82), 22); bolt(c, 19, 2); bolt(c, 19, 24);
  hazard(c, 3, 21, 12, 2);
  return c;
}

Canvas furnace64(int state) {   // 2x2: laid fire-brick with an arched firebox, ash tray, iron door frame and a chimney stack
  Canvas c(64, 64); Rng r(4242);
  Col stone = C(160, 146, 128), mortar = C(92, 82, 72);
  aoShadow(c, 3, 3, 58, 56);
  c.bevel(3, 3, 58, 53, stone, C(222, 208, 186), C(82, 72, 62));
  for (int row = 0; row < 10; row++) {
    int y = 4 + row * 5; c.rect(4, y + 4, 56, 1, mortar);
    for (int x = 4 + ((row & 1) ? 7 : 0); x < 60; x += 14) c.rect(x, y, 1, 4, mortar);
    for (int i = 0; i < 9; i++) { int px = 5 + r.i(54), py = y + r.i(4); c.put(px, py, mul(stone, 0.82f + 0.4f * r.f())); }
  }
  c.rect(3, 55, 58, 7, C(86, 78, 70)); c.rect(3, 55, 58, 1, C(196, 182, 160)); c.rect(3, 61, 58, 1, C(40, 36, 32));
  for (int x = 6; x < 58; x += 12) c.rect(x, 57, 9, 3, C(66, 60, 54));
  // cast-iron firebox frame with arch
  c.bevel(15, 20, 34, 31, C(60, 56, 56), C(112, 108, 108), C(24, 22, 22));
  c.rect(18, 24, 28, 24, C(14, 10, 8));
  c.disc(32, 29, 14, C(60, 56, 56)); c.rect(18, 29, 28, 20, C(14, 10, 8)); c.disc(32, 29, 12.4f, C(14, 10, 8));
  c.rect(18, 42, 28, 6, C(24, 16, 12));   // coal bed
  if (state == 0) { for (int i = 0; i < 14; i++) c.put(21 + r.i(22), 38 + r.i(9), C(96, 36, 26)); c.put(32, 44, C(150, 50, 30)); }
  else {
    Col outer = C(206, 66, 24), mid = C(255, 150, 40), inner = C(255, 232, 130);
    float s = state == 1 ? -1.0f : state == 2 ? 0.0f : 1.0f;
    c.disc(32, 41, 11, alpha(outer, 140)); c.rect(20, 40, 24, 8, alpha(outer, 170));
    c.disc(32 + s, 40, 9, outer); c.disc(32 + s * 1.2f, 41, 6.6f, mid); c.disc(32 - s, 42, 3.6f, inner);
    for (int i = 0; i < 10; i++) c.put(23 + r.i(18) + (int)s, 34 + r.i(12), inner);
    c.rect(20, 46, 24, 2, alpha(C(255, 190, 90), 110));
  }
  c.rect(15, 20, 34, 2, C(150, 144, 144)); bolt(c, 16, 22); bolt(c, 45, 22); bolt(c, 16, 47); bolt(c, 45, 47);
  // chimney with soot rim
  c.disc(51, 13, 8.5f, C(36, 30, 28)); c.blob(51, 13, 7.5f, 0, 9, C(96, 44, 34), C(164, 84, 60), C(220, 146, 108));
  c.disc(51, 13, 4.0f, state ? C(40, 16, 10) : C(12, 10, 10));
  c.rect(8, 8, 12, 5, C(70, 64, 60)); c.rect(8, 8, 12, 1, C(140, 132, 124)); c.put(10, 10, C(210, 190, 70));   // maker's plate
  return c;
}

Canvas assembler96() {   // 3x3: blue steel casing, recessed machine window, side conduits, cooling vents, control strip
  Canvas c(96, 96);
  aoShadow(c, 3, 3, 90, 82);
  metalPlate(c, 3, 3, 90, 82, C(72, 100, 134), 31);
  c.rect(5, 5, 86, 1, C(150, 182, 216));
  // recessed window where the gear turns
  c.bevel(16, 12, 64, 56, C(30, 42, 62), C(14, 20, 34), C(104, 134, 170));
  c.rect(18, 14, 60, 52, C(24, 34, 52));
  for (int i = 0; i < 7; i++) c.rect(18, 14 + i * 8, 60, 1, alpha(C(255, 255, 255), 12));
  c.rect(18, 14, 60, 3, alpha(C(0, 0, 0), 70));
  // side conduits and manifolds
  for (int s = 0; s < 2; s++) { int x = s ? 83 : 6; metalPlate(c, x, 10, 7, 60, C(58, 82, 112), 40 + s); for (int y = 16; y < 66; y += 12) { c.rect(x, y, 7, 2, C(32, 46, 66)); bolt(c, x + 2, y + 4); } }
  ventGrille(c, 22, 72, 22, 9, C(24, 34, 52));
  // control strip
  c.bevel(52, 71, 34, 11, C(44, 58, 80), C(96, 122, 156), C(20, 28, 42));
  for (int i = 0; i < 4; i++) c.rect(55 + i * 5, 74, 3, 5, i == 0 ? C(240, 190, 60) : C(58, 74, 98));
  bolt(c, 6, 6); bolt(c, 86, 6); bolt(c, 6, 76); bolt(c, 86, 76);
  // hazard-striped base and cable stubs
  metalPlate(c, 3, 85, 90, 8, C(34, 44, 62), 33); hazard(c, 5, 87, 86, 4);
  return c;
}
Canvas lab96() {   // 3x3: pale casing, a glass dome over a test bench, flask rack and a status strip
  Canvas c(96, 96);
  aoShadow(c, 3, 3, 90, 82);
  metalPlate(c, 3, 3, 90, 82, C(152, 164, 176), 71);
  c.rect(5, 5, 86, 1, C(236, 244, 250));
  c.bevel(12, 10, 72, 44, C(40, 52, 68), C(18, 26, 40), C(120, 140, 162));
  c.rect(14, 12, 68, 40, C(28, 38, 54));
  for (int i = 0; i < 5; i++) c.rect(14, 12 + i * 9, 68, 1, alpha(C(255, 255, 255), 10));
  // glass dome with a flask inside
  c.disc(48, 36, 17, alpha(C(120, 200, 230), 90)); c.disc(48, 36, 15, alpha(C(150, 220, 245), 60));
  c.rect(45, 30, 6, 9, C(190, 206, 216)); c.disc(48, 42, 6, C(60, 180, 160)); c.disc(46, 40, 2, C(170, 255, 230));
  c.rect(14, 12, 68, 3, alpha(C(0, 0, 0), 80));
  // flask rack (red / green / blue pack colours)
  c.bevel(12, 58, 72, 12, C(70, 82, 100), C(150, 164, 184), C(34, 42, 56));
  for (int i = 0; i < 5; i++) { Col cc = i == 0 ? C(222, 60, 60) : i == 1 ? C(80, 200, 90) : i == 2 ? C(70, 130, 240) : i == 3 ? C(176, 90, 230) : C(246, 208, 50); c.disc(20 + i * 14, 66, 4.0f, cc); c.rect(19 + i * 14, 58, 3, 5, C(196, 212, 222)); }
  ventGrille(c, 14, 74, 20, 8, C(60, 72, 90));
  c.bevel(52, 73, 32, 9, C(60, 72, 92), C(130, 148, 172), C(30, 38, 52));
  for (int i = 0; i < 4; i++) c.rect(55 + i * 7, 76, 4, 4, i == 0 ? C(240, 190, 60) : C(74, 90, 112));
  bolt(c, 6, 6); bolt(c, 86, 6); bolt(c, 6, 76); bolt(c, 86, 76);
  metalPlate(c, 3, 85, 90, 8, C(96, 106, 120), 72); hazard(c, 5, 87, 86, 4);
  return c;
}
Canvas beacon96() {   // 3x3: a dark base plate, a lattice mast with a transmitter dish, module bays on the plinth
  Canvas c(96, 96);
  aoShadow(c, 4, 40, 88, 48);
  metalPlate(c, 4, 44, 88, 44, C(86, 70, 120), 81);
  c.rect(6, 46, 84, 1, C(170, 150, 220));
  for (int s = 0; s < 2; s++) { int x = s ? 62 : 14; c.bevel(x, 56, 20, 22, C(26, 22, 40), C(12, 10, 22), C(110, 96, 150)); c.rect(x + 3, 60, 14, 14, C(18, 14, 30)); c.rect(x + 3, 60, 14, 3, alpha(C(0, 0, 0), 90)); }
  // mast: four struts with cross-braces
  for (int sx : {40, 54}) { c.rect(sx, 8, 2, 40, C(150, 144, 180)); c.rect(sx, 8, 1, 40, C(214, 208, 240)); }
  for (int y = 12; y < 46; y += 7) { c.line(41, y, 55, y + 7, C(120, 114, 150)); c.line(55, y, 41, y + 7, C(120, 114, 150)); }
  c.bevel(34, 2, 28, 8, C(120, 108, 170), C(200, 190, 240), C(56, 48, 90));
  c.disc(48, 3, 4, C(214, 70, 120)); c.disc(47, 2, 1.5f, C(255, 200, 220));
  c.bevel(40, 80, 16, 6, C(60, 52, 86), C(130, 118, 176), C(30, 26, 48));
  bolt(c, 8, 48); bolt(c, 86, 48); bolt(c, 8, 80); bolt(c, 86, 80);
  metalPlate(c, 4, 86, 88, 7, C(44, 38, 64), 82); hazard(c, 6, 88, 84, 3);
  return c;
}
Canvas silo160() {   // 5x5: concrete pad, hazard ring, an open launch shaft with gantry ladders (the doors are separate sprites)
  Canvas c(160, 160);
  aoShadow(c, 4, 4, 152, 152);
  metalPlate(c, 4, 4, 152, 152, C(112, 118, 128), 91);
  c.rect(6, 6, 148, 1, C(190, 196, 206));
  hazard(c, 8, 8, 144, 5); hazard(c, 8, 147, 144, 5);
  for (int s = 0; s < 2; s++) { int x = s ? 143 : 8; c.rect(x, 14, 9, 132, C(86, 92, 104)); c.rect(x, 14, 1, 132, C(150, 156, 170)); for (int y = 20; y < 140; y += 14) bolt(c, x + 3, y); }
  // shaft: dark pit with a flame trench
  c.bevel(34, 30, 92, 100, C(20, 22, 28), C(8, 9, 12), C(96, 102, 116));
  c.rect(37, 33, 86, 94, C(14, 15, 20));
  for (int y = 36; y < 126; y += 9) c.rect(37, y, 86, 1, alpha(C(255, 255, 255), 10));
  c.rect(70, 100, 20, 24, C(60, 30, 20)); c.rect(72, 104, 16, 18, C(120, 56, 24));   // flame trench glow
  // gantry towers
  for (int s = 0; s < 2; s++) { int x = s ? 127 : 22; c.rect(x, 34, 9, 60, C(160, 90, 40)); c.rect(x, 34, 2, 60, C(220, 150, 80)); for (int y = 38; y < 92; y += 8) c.line(x, y, x + 8, y + 8, C(110, 60, 24)); }
  for (int bx : {10, 150}) for (int by : {16, 140}) bolt(c, bx, by);
  return c;
}
Canvas siloDoor() {   // one 80x44 hatch leaf: riveted steel with a hazard edge
  Canvas c(80, 44);
  metalPlate(c, 0, 0, 80, 44, C(96, 104, 118), 92);
  c.rect(0, 0, 80, 1, C(190, 198, 212));
  for (int x = 8; x < 76; x += 16) { c.rect(x, 4, 2, 36, C(66, 72, 86)); bolt(c, x + 4, 8); bolt(c, x + 4, 34); }
  hazard(c, 0, 38, 80, 5);
  return c;
}
Canvas rocket32() {   // 28 x 96 rocket facing up: white body, red nose, blue band, three fins and a nozzle
  Canvas c(28, 96);
  c.rect(0, 70, 6, 20, C(178, 36, 40)); c.rect(22, 70, 6, 20, C(120, 26, 30));
  c.bevel(6, 20, 16, 70, C(226, 230, 238), C(255, 255, 255), C(130, 138, 156));
  c.rect(6, 40, 16, 6, C(60, 110, 210)); c.rect(6, 52, 16, 2, C(60, 110, 210));
  c.disc(14, 34, 3.2f, C(30, 46, 70)); c.disc(13, 33, 1.2f, C(150, 200, 255));
  for (int y = 6; y < 22; y++) { int w = 3 + (y - 6) * 13 / 16; c.rect(14 - w / 2, y, w, 1, y < 12 ? C(220, 48, 52) : C(200, 40, 44)); }
  c.rect(9, 88, 10, 6, C(60, 64, 76)); c.rect(10, 88, 8, 2, C(120, 126, 140));
  return c;
}
Canvas gear40() {
  Canvas c(40, 40);
  for (int k = 0; k < 10; k++) {
    float a = k * 0.62832f;
    for (int s = 9; s < 18; s++) c.disc(20 + std::cos(a) * s, 20 + std::sin(a) * s, s > 15 ? 3.0f : 2.7f, s > 16 ? C(196, 204, 216) : C(150, 158, 174));
  }
  c.disc(20, 20, 14, C(86, 94, 110)); c.blob(20, 20, 13, 0, 2, C(64, 70, 86), C(150, 158, 174), C(228, 234, 244));
  for (int k = 0; k < 6; k++) { float a = k * 1.0472f; c.disc(20 + std::cos(a) * 8.6f, 20 + std::sin(a) * 8.6f, 2.2f, C(30, 34, 44)); }
  c.disc(20, 20, 4.8f, C(30, 34, 44)); c.disc(20, 20, 3.0f, C(190, 196, 208)); c.put(19, 19, C(255, 255, 255));
  return c;
}

Canvas generator64() {   // 2x2 boiler/engine: riveted steel drum, fire door, brass fittings, chimney with soot, steam dome
  Canvas c(64, 64);
  aoShadow(c, 3, 17, 58, 44);
  metalPlate(c, 3, 18, 58, 42, C(96, 108, 128), 51);
  for (int x = 22; x < 58; x += 18) { c.rect(x, 19, 3, 40, C(70, 80, 98)); c.rect(x, 19, 1, 40, C(150, 162, 184)); }   // drum bands
  // fire door
  c.bevel(8, 30, 24, 22, C(36, 32, 32), C(86, 78, 74), C(14, 12, 12));
  c.rect(11, 33, 18, 16, C(16, 12, 10)); c.disc(20, 43, 8, C(220, 100, 24)); c.disc(20, 44, 5.4f, C(255, 190, 70)); c.disc(20, 45, 3, C(255, 240, 160));
  c.rect(11, 33, 18, 3, alpha(C(0, 0, 0), 110));
  // gauge, valve wheel and steam dome
  gaugeDial(c, 46, 32, 5.2f, 0.7f);
  c.bevel(40, 40, 16, 6, C(188, 150, 54), C(244, 214, 120), C(112, 82, 24)); c.disc(48, 50, 4.2f, C(188, 150, 54)); c.disc(48, 50, 2.6f, C(120, 90, 30));
  c.bevel(38, 8, 14, 12, C(150, 164, 186), C(210, 222, 238), C(66, 76, 94));
  // chimney
  metalPlate(c, 8, 2, 12, 18, C(124, 100, 88), 52); c.rect(8, 2, 12, 3, C(34, 30, 28)); c.rect(8, 2, 12, 1, C(70, 60, 56));
  hazard(c, 6, 56, 52, 3);
  for (int bx : {6, 54}) for (int by : {22, 54}) bolt(c, bx, by);
  return c;
}
Canvas solarN(int n) {   // n x n tiles: aluminium frame, cell grid with bus-bars, glass sheen and a junction box
  const int N = 32 * n; Canvas c(N, N);
  aoShadow(c, 2, 4, N - 4, N - 8);
  metalPlate(c, 2, 4, N - 4, N - 8, C(150, 158, 172), 61);
  c.rect(5, 7, N - 10, N - 14, C(14, 28, 74));
  const int k = 3 * n, cw = (N - 12) / k, ch = (N - 18) / k;
  for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) {
    int x = 6 + i * cw + (cw > 8 ? 0 : 0), y = 8 + j * ch;
    c.rect(x, y, cw - 1, ch - 1, C(32, 68, 148)); c.rect(x, y, cw - 1, 1, C(96, 150, 224)); c.rect(x, y, 1, ch - 1, C(66, 118, 196));
    c.rect(x + cw - 2, y, 1, ch - 1, C(20, 46, 108)); c.rect(x, y + ch - 2, cw - 1, 1, C(20, 46, 108));
    c.rect(x + cw / 2 - 1, y + 1, 1, ch - 3, alpha(C(210, 226, 255), 80)); c.put(x + cw / 2 + 1, y + ch / 2, C(120, 172, 238));
  }
  for (int i = 0; i < N - 24; i++) c.line(8 + i, N - 8 - i, 14 + i, N - 12 - i, alpha(C(220, 236, 255), 16));
  c.bevel(N - 18, N - 13, 11, 6, C(44, 48, 58), C(96, 102, 116), C(20, 22, 28));
  return c;
}
Canvas accumulator64() {   // 2x2: green battery pack with terminals, bus-bars and a charge bar graph
  Canvas c(64, 64);
  aoShadow(c, 4, 12, 56, 46);
  metalPlate(c, 4, 12, 56, 46, C(66, 116, 88), 71);
  for (int s = 0; s < 2; s++) { int x = 14 + s * 28; c.bevel(x, 5, 12, 9, C(196, 198, 208), C(242, 244, 250), C(108, 110, 124)); c.rect(x + 3, 3, 6, 3, C(150, 154, 168)); c.put(x + 5, 8, C(60, 62, 70)); }
  c.rect(7, 16, 50, 3, C(40, 80, 60)); c.rect(7, 16, 50, 1, C(130, 190, 150));
  for (int i = 0; i < 5; i++) { int y = 22 + i * 6; c.rect(9, y, 46, 5, C(20, 40, 30)); c.rect(10, y + 1, i < 4 ? 40 : 22, 3, C(70, 190, 110)); c.rect(10, y + 1, i < 4 ? 40 : 22, 1, C(150, 250, 176)); }
  for (int x = 8; x < 58; x += 6) c.rect(x, 20, 1, 2, C(34, 66, 50));
  c.rect(7, 53, 50, 3, C(36, 70, 52)); bolt(c, 6, 14); bolt(c, 54, 14); bolt(c, 6, 50); bolt(c, 54, 50);
  return c;
}
Canvas chest32() {   // wooden chest: planks with grain, iron straps, corner caps and a brass lock
  Canvas c(32, 32); Rng r(61);
  aoShadow(c, 3, 5, 26, 22);
  c.bevel(3, 4, 26, 23, C(162, 114, 62), C(222, 172, 104), C(76, 48, 24));
  for (int y = 5; y < 26; y += 5) { c.rect(4, y + 4, 24, 1, C(92, 60, 30)); for (int i = 0; i < 5; i++) c.put(4 + r.i(24), y + r.i(4), r.f() < 0.5f ? C(188, 136, 78) : C(128, 88, 46)); }
  c.rect(4, 5, 24, 1, C(200, 150, 88));
  for (int bx : {7, 22}) { metalPlate(c, bx, 4, 3, 23, C(100, 106, 120), 62 + bx); bolt(c, bx, 7); bolt(c, bx, 21); }
  for (int x : {3, 26}) { c.rect(x, 4, 3, 3, C(150, 156, 170)); c.rect(x, 24, 3, 3, C(150, 156, 170)); }
  c.bevel(13, 15, 6, 7, C(210, 168, 58), C(252, 228, 134), C(122, 88, 26)); c.put(15, 18, C(40, 30, 10)); c.put(16, 18, C(40, 30, 10)); c.put(15, 19, C(40, 30, 10));
  c.rect(3, 27, 26, 3, C(96, 62, 32));
  return c;
}


// ------------------------------------------------------------------ Phase 7: enemies and defences
Canvas nestSprite() {   // 2x2 chitin mound: layered lobes, a dark maw, egg clusters and spines
  Canvas c(64, 64); Rng r(808);
  c.disc(33, 38, 29, alpha(C(0, 0, 0), 60));
  c.blob(32, 34, 28, 0.10f, 1, C(52, 28, 56), C(104, 56, 100), C(158, 100, 140), 0.88f, 5);
  c.blob(30, 31, 21, 0.14f, 2, C(64, 34, 64), C(122, 68, 112), C(182, 122, 160), 0.9f, 5);
  c.blob(33, 29, 13, 0.18f, 3, C(40, 20, 44), C(86, 44, 84), C(146, 90, 132), 0.9f, 4);
  c.disc(32, 30, 8.5f, C(18, 8, 20)); c.disc(32, 30, 6.5f, C(6, 2, 8)); c.disc(31, 29, 2.6f, alpha(C(150, 40, 90), 160));
  for (int i = 0; i < 9; i++) { float a = i * 0.7f + 0.3f, rr = 17 + r.f() * 8; float x = 32 + std::cos(a) * rr, y = 32 + std::sin(a) * rr * 0.85f;
    c.disc(x, y, 3.0f, C(60, 36, 28)); c.blob(x, y - 0.5f, 2.6f, 0, 10 + i, C(150, 110, 40), C(226, 190, 80), C(255, 244, 170), 1.0f, 3); }
  for (int i = 0; i < 7; i++) { float a = i * 0.9f + 1.1f, rr = 24 + r.f() * 4; int x = (int)(32 + std::cos(a) * rr), y = (int)(32 + std::sin(a) * rr * 0.85f);
    c.line(x, y, x + (int)(std::cos(a) * 5), y + (int)(std::sin(a) * 5) - 3, C(34, 18, 36)); c.put(x, y, C(190, 130, 170)); }
  for (int i = 0; i < 60; i++) { float a = r.f() * 6.28f, rr = r.f() * 26; c.put((int)(32 + std::cos(a) * rr), (int)(32 + std::sin(a) * rr * 0.85f), r.f() < 0.5f ? C(60, 30, 62) : C(190, 128, 168)); }
  return c;
}
Canvas crawlerSprite(int type, int frame) {   // facing east, 28x28
  Canvas c(28, 28);
  const float s = type ? 1.0f : 0.78f;
  const float ph = frame * 1.5708f;
  Col leg = type ? C(60, 30, 36) : C(78, 44, 40);
  for (int side = -1; side <= 1; side += 2) for (int k = 0; k < 3; k++) {
    float off = std::sin(ph + k * 2.1f + (side > 0 ? 3.14f : 0)) * 2.4f * s;
    float bx = 14 + (k - 1) * 4.0f * s, by = 14 + side * 3.0f * s;
    int ex = (int)(bx + off), ey = (int)(by + side * (8.0f * s)), mx = (int)(bx + off * 0.5f), my = (int)(by + side * 5.0f * s);
    c.line((int)bx, (int)by, mx, my, leg); c.line(mx, my, ex, ey, leg); c.put(ex, ey, C(200, 150, 120));
  }
  c.disc(14.5f, 14.8f, 7.6f * s, alpha(C(0, 0, 0), 70));
  c.blob(12, 14, 7.6f * s, 0.06f, 7 + type, type ? C(54, 22, 40) : C(88, 44, 44), type ? C(122, 50, 78) : C(168, 92, 66), type ? C(190, 100, 130) : C(226, 150, 100), 0.82f, 4);
  c.blob(19, 14, 4.8f * s, 0.05f, 9 + type, type ? C(70, 26, 48) : C(100, 52, 46), type ? C(150, 64, 96) : C(190, 110, 76), type ? C(214, 130, 160) : C(240, 176, 120), 0.9f, 4);
  for (int i = 0; i < 3; i++) c.rect((int)(8 + i * 3.2f * s), (int)(10 + (i & 1)), 1, (int)(8 * s), alpha(C(30, 12, 20), 150));   // carapace plates
  if (type) for (int i = 0; i < 3; i++) c.line(8 + i * 3, 10, 7 + i * 3, 6, C(230, 220, 190));                               // dorsal spikes
  c.rect(22, 11, 3, 1, C(240, 232, 200)); c.rect(22, 17, 3, 1, C(240, 232, 200));                                              // mandibles
  c.put(20, 12, C(255, 226, 60)); c.put(20, 16, C(255, 226, 60)); c.put(21, 12, C(255, 255, 160)); c.put(21, 16, C(255, 255, 160));
  return c;
}
Canvas turretBase64() {   // 2x2: octagonal bunker plate with ammo feed and sandbag-style apron
  Canvas c(64, 64);
  aoShadow(c, 4, 4, 56, 56);
  metalPlate(c, 4, 4, 56, 56, C(98, 108, 90), 91);
  c.rect(7, 7, 50, 50, C(74, 84, 68));
  for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) c.rect(9 + i * 12, 9 + j * 12, 10, 10, ((i + j) & 1) ? C(80, 90, 74) : C(68, 78, 62));
  hazard(c, 6, 54, 52, 3);
  for (int bx : {7, 52}) for (int by : {7, 49}) bolt(c, bx, by);
  c.disc(32, 31, 16, C(30, 34, 28)); c.disc(32, 31, 14.6f, C(122, 132, 114)); c.disc(32, 31, 12.8f, C(62, 70, 56));
  c.bevel(46, 40, 11, 9, C(60, 64, 54), C(120, 126, 108), C(28, 30, 26)); c.rect(48, 43, 7, 3, C(214, 176, 60));   // ammo box
  return c;
}
Canvas turretGun40() {   // gun head + twin barrels, facing east, pivot at (16,20)
  Canvas c(40, 40);
  c.disc(17, 22, 13, alpha(C(0, 0, 0), 60));
  for (int s = -1; s <= 1; s += 2) { pipeH(c, 18, 20 + s * 5 - 2, 20, 4, C(80, 86, 78)); c.rect(35, 20 + s * 5 - 2, 3, 4, C(30, 32, 28)); }
  c.bevel(5, 8, 24, 24, C(110, 120, 100), C(176, 188, 160), C(52, 58, 46));
  c.rect(8, 12, 12, 16, C(84, 94, 76)); c.rect(8, 12, 12, 1, C(150, 160, 134));
  for (int i = 0; i < 3; i++) c.rect(22, 11 + i * 6, 5, 2, C(50, 56, 44));
  bolt(c, 7, 10); bolt(c, 24, 10); bolt(c, 7, 27); bolt(c, 24, 27);
  c.disc(16, 20, 4, C(40, 44, 36)); c.disc(15.5f, 19.5f, 2, C(150, 158, 138));
  return c;
}
Canvas artilleryBase96() {   // 3x3 armoured emplacement: octagonal plinth, tread skirts, ammunition crates
  Canvas c(96, 96);
  aoShadow(c, 4, 4, 88, 86);
  metalPlate(c, 4, 4, 88, 84, C(92, 102, 84), 101);
  c.rect(8, 8, 80, 76, C(70, 80, 64));
  for (int i = 0; i < 6; i++) for (int j = 0; j < 6; j++) c.rect(10 + i * 13, 10 + j * 12, 11, 10, ((i + j) & 1) ? C(76, 86, 70) : C(64, 74, 58));
  for (int s = 0; s < 2; s++) { int y = s ? 66 : 10; metalPlate(c, 8, y, 80, 12, C(48, 52, 46), 110 + s); for (int x = 10; x < 86; x += 6) c.rect(x, y + 3, 3, 6, C(30, 32, 28)); }
  hazard(c, 6, 87, 84, 4);
  for (int bx : {9, 82}) for (int by : {30, 56}) bolt(c, bx, by);
  c.disc(48, 46, 25, C(28, 32, 26)); c.disc(48, 46, 23.5f, C(120, 130, 108)); c.disc(48, 46, 21.5f, C(58, 66, 52));
  c.bevel(66, 62, 18, 12, C(60, 64, 54), C(120, 126, 108), C(28, 30, 26)); c.rect(69, 66, 12, 4, C(214, 176, 60));
  return c;
}
Canvas artilleryGun72() {   // long barrel with recoil sleeve, pivot at (24,24)
  Canvas c(72, 48);
  c.disc(26, 28, 17, alpha(C(0, 0, 0), 60));
  pipeH(c, 30, 19, 38, 10, C(86, 92, 80)); c.rect(64, 18, 6, 12, C(34, 36, 30)); c.rect(40, 17, 8, 14, C(120, 128, 112)); c.rect(40, 17, 8, 2, C(180, 190, 166));
  c.bevel(6, 8, 34, 32, C(112, 122, 100), C(178, 190, 160), C(52, 58, 46));
  c.rect(10, 13, 20, 22, C(80, 90, 72)); c.rect(10, 13, 20, 1, C(150, 160, 134));
  for (int i = 0; i < 3; i++) c.rect(32, 12 + i * 8, 5, 3, C(50, 56, 44));
  bolt(c, 9, 11); bolt(c, 31, 11); bolt(c, 9, 34); bolt(c, 31, 34);
  c.disc(24, 24, 5, C(40, 44, 36)); c.disc(23.5f, 23.5f, 2.5f, C(150, 158, 138));
  return c;
}
Canvas wallSprite() {   // stone block with mortar lines; connectors are drawn by the renderer
  Canvas c(32, 32); Rng r(321);
  aoShadow(c, 3, 3, 26, 26);
  c.bevel(3, 3, 26, 26, C(150, 142, 128), C(212, 204, 186), C(78, 72, 62));
  for (int row = 0; row < 4; row++) { int y = 4 + row * 6; c.rect(4, y + 5, 24, 1, C(96, 90, 80));
    for (int x = 4 + ((row & 1) ? 6 : 0); x < 28; x += 12) c.rect(x, y, 1, 5, C(96, 90, 80)); }
  for (int i = 0; i < 24; i++) c.put(5 + r.i(22), 5 + r.i(22), r.f() < 0.5f ? C(170, 162, 146) : C(120, 112, 100));
  return c;
}

int texW(SDL_Texture* t) { int w = 0; SDL_QueryTexture(t, nullptr, nullptr, &w, nullptr); return w; }
int texH(SDL_Texture* t) { int h = 0; SDL_QueryTexture(t, nullptr, nullptr, nullptr, &h); return h; }

void Art::build(SDL_Renderer* rd) {
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
  for (int g = 0; g < G_COUNT; g++) {
    Canvas first(32, 32);
    for (int v = 0; v < 4; v++) {
      Canvas c = groundTile(g, v);
      if (v == 0) first = c;
      ground[g][v] = c.tex(rd);
      SDL_SetTextureBlendMode(ground[g][v], SDL_BLENDMODE_NONE);
    }
    if (g != G_WATER) { Canvas e = edgeStrip(first, 90 + g); edge[g] = e.tex(rd); }
  }
  { Canvas c = shoreStrip(); shore = c.tex(rd); }
  for (int k = 0; k < 4; k++) for (int d = 0; d < 3; d++) for (int v = 0; v < 6; v++) { Canvas c = oreOverlay(k, d, v); ore[k][d][v] = c.tex(rd); }
  for (int i = 0; i < 3; i++) { Canvas c = treeSprite(i); tree[i] = c.tex(rd); }
  { Canvas c = bushSprite(); bush = c.tex(rd); }
  { Canvas c = boulderSprite(); boulder = c.tex(rd); }
  { Canvas c = oilSprite(); oil = c.tex(rd); }
  for (int m = 0; m < 16; m++) { Canvas c = railSprite(m); rail[m] = c.tex(rd); }
  { Canvas c = trainStopSprite(); trainStop = c.tex(rd); }
  { Canvas c = locoSprite(); locoCar = c.tex(rd); }
  { Canvas c = nestSprite(); nest = c.tex(rd); }
  for (int ty = 0; ty < 2; ty++) for (int f = 0; f < 4; f++) { Canvas c = crawlerSprite(ty, f); crawler[ty][f] = c.tex(rd); }
  { Canvas c = turretBase64(); turretBase = c.tex(rd); }
  { Canvas c = turretGun40(); turretGun = c.tex(rd); }
  { Canvas c = wallSprite(); wall = c.tex(rd); }
  { Canvas c = artilleryBase96(); artilleryBase = c.tex(rd); }
  { Canvas c = artilleryGun72(); artilleryGun = c.tex(rd); }
  { Canvas c = wagonSprite(); wagonCar = c.tex(rd); }
  for (int i = 0; i < 2; i++) { Canvas c = flowerSprite(i); flowers[i] = c.tex(rd); }
  for (int f = 0; f < 16; f++) { Canvas s = genBeltStraight(f), q = genBeltCurve(f); beltStraight[f] = s.tex(rd); beltCurve[f] = q.tex(rd); }
  { Canvas c = drillBody64(); drillBody = c.tex(rd); }
  { Canvas c = drillHead44(); drillHead = c.tex(rd); }
  { Canvas c = drillChute24(); drillChute = c.tex(rd); }
  for (int i = 0; i < 4; i++) { Canvas c = furnace64(i); furnace[i] = c.tex(rd); }
  { Canvas c = assembler96(); assembler = c.tex(rd); }
  { Canvas c = gear40(); gear = c.tex(rd); }
  { Canvas c = lab96(); lab = c.tex(rd); }
  { Canvas c = beacon96(); beacon = c.tex(rd); }
  { Canvas c = silo160(); silo = c.tex(rd); }
  { Canvas c = siloDoor(); siloDoorTex = c.tex(rd); }
  { Canvas c = rocket32(); rocketTex = c.tex(rd); }
  { Canvas c = chest32(); chest = c.tex(rd); }
  { Canvas c = poleSprite(); pole = c.tex(rd); }
  { Canvas c = generator64(); generator = c.tex(rd); }
  { Canvas c = solarN(3); solar = c.tex(rd); }
  { Canvas c = accumulator64(); accumulator = c.tex(rd); }
  { Canvas c = inserterBaseSprite(); inserterBase = c.tex(rd); }
  { Canvas c = inserterArmSprite(); inserterArm = c.tex(rd); }
  for (int i = 1; i < I_COUNT; i++) {
    Canvas a = itemIcon((ItemId)i, 10), b = itemIcon((ItemId)i, 20);
    itemWorld[i] = a.tex(rd); itemUI[i] = b.tex(rd);
  }
  { Canvas c = shadowTex(); shadow = c.tex(rd); }
  for (int d = 0; d < 8; d++) for (int f = 0; f < 4; f++) { Canvas c = playerSprite(d, f); player[d][f] = c.tex(rd); }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
  { Canvas c = smokeTex(); smoke = c.tex(rd); }
  { Canvas c = glowTex(); glow = c.tex(rd); SDL_SetTextureBlendMode(glow, SDL_BLENDMODE_ADD); }
  { Canvas c = vignetteTex(); vignette = c.tex(rd); }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
  {
    Canvas c(96, 32);
    for (int g = 0; g < 64; g++) {
      int ox = (g % 16) * 6, oy = (g / 16) * 8;
      for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) if (kFont[g][y] & (16 >> x)) c.set(ox + x, oy + y, C(255, 255, 255));
    }
    font = c.tex(rd);
  }
}

void Art::destroy() {
  auto kill = [](SDL_Texture*& t) { if (t) { SDL_DestroyTexture(t); t = nullptr; } };
  for (auto& a : ground) for (auto& t : a) kill(t);
  for (auto& t : edge) kill(t);
  kill(shore);
  for (auto& a : ore) for (auto& b : a) for (auto& t : b) kill(t);
  for (auto& t : tree) kill(t);
  kill(bush); kill(boulder); kill(oil);
  for (auto& r : rail) kill(r);
  kill(trainStop); kill(locoCar); kill(wagonCar);
  kill(nest); for (auto& a : crawler) for (auto& x : a) kill(x); kill(turretBase); kill(turretGun); kill(wall); kill(artilleryBase); kill(artilleryGun);
  for (auto& t : flowers) kill(t);
  for (auto& t : beltStraight) kill(t);
  for (auto& t : beltCurve) kill(t);
  kill(drillBody); kill(drillHead); kill(drillChute);
  for (auto& t : furnace) kill(t);
  kill(assembler); kill(gear); kill(lab); kill(beacon); kill(silo); kill(siloDoorTex); kill(rocketTex); kill(chest); kill(pole); kill(generator); kill(solar); kill(accumulator); kill(inserterBase); kill(inserterArm);
  for (auto& t : itemWorld) kill(t);
  for (auto& t : itemUI) kill(t);
  for (auto& a : player) for (auto& t : a) kill(t);
  kill(smoke); kill(glow); kill(vignette); kill(shadow); kill(font);
}

}  // namespace ff
