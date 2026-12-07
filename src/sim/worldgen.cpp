// Deterministic procedural terrain: islands/continents with water, beaches, forests,
// rocky highlands, decorations and ore patches. Pure integer-hash noise (no libc rand).
#include "sim/world.h"
#include <cmath>
#include <algorithm>

namespace ff {

static uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x;
}
static uint32_t hash2(int x, int y, uint32_t seed) {
  return hash32((uint32_t)x * 0x9E3779B1U ^ hash32((uint32_t)y * 0x85EBCA77U + seed));
}
static float rnd01(int x, int y, uint32_t seed) { return (hash2(x, y, seed) & 0xFFFFFF) / 16777216.0f; }
static float smooth(float t) { return t * t * (3 - 2 * t); }
static float vnoise(float x, float y, uint32_t seed) {
  int xi = (int)std::floor(x), yi = (int)std::floor(y);
  float fx = smooth(x - xi), fy = smooth(y - yi);
  float a = rnd01(xi, yi, seed), b = rnd01(xi + 1, yi, seed), c = rnd01(xi, yi + 1, seed), d = rnd01(xi + 1, yi + 1, seed);
  return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
static float fbm(float x, float y, uint32_t seed) {
  float v = 0, amp = 0.5f, sum = 0;
  for (int o = 0; o < 4; o++) { v += vnoise(x, y, seed + o * 101) * amp; sum += amp; amp *= 0.5f; x *= 2; y *= 2; }
  return v / sum;
}

void World::generate() {
  const uint32_t sd = (uint32_t)(seed_ ^ (seed_ >> 32));
  const float cx = w_ * 0.5f, cy = h_ * 0.5f;
  for (int y = 0; y < h_; y++)
    for (int x = 0; x < w_; x++) {
      Tile& t = tile(x, y);
      t = Tile();
      float dxn = (x - cx) / (w_ * 0.5f), dyn = (y - cy) / (h_ * 0.5f);
      float edge = std::sqrt(dxn * dxn + dyn * dyn);
      float e = fbm(x / 26.0f, y / 26.0f, sd) - 1.1f * std::pow(std::max(0.0f, edge - 0.5f), 1.7f);
      float spawnD = std::hypot(x - cx, y - cy);
      if (spawnD < 22) e = std::max(e, 0.5f + (22 - spawnD) * 0.002f);
      float moist = fbm(x / 17.0f + 91, y / 17.0f + 37, sd + 7);
      float rocky = fbm(x / 12.0f + 11, y / 12.0f + 53, sd + 13);
      float dirtN = fbm(x / 9.0f + 5, y / 9.0f + 71, sd + 19);
      if (e < 0.33f) t.ground = G_WATER;
      else if (e < 0.375f) t.ground = G_SAND;
      else if (rocky > 0.66f && e > 0.5f && spawnD > 18) t.ground = G_ROCK;
      else if (moist > 0.58f) t.ground = G_DARK_GRASS;
      else if (dirtN > 0.68f) t.ground = G_DIRT;
      else t.ground = G_GRASS;
      // Decorations
      float r = rnd01(x, y, sd + 1000);
      if (spawnD > 12) {
        switch (t.ground) {
          case G_DARK_GRASS:
            if (r < 0.26f) t.deco = DECO_TREE_A + (hash2(x, y, sd + 5) % 3);
            else if (r < 0.31f) t.deco = DECO_BUSH;
            break;
          case G_GRASS:
            if (r < 0.025f) t.deco = DECO_TREE_A + (hash2(x, y, sd + 5) % 2);
            else if (r < 0.05f) t.deco = DECO_BUSH;
            else if (r < 0.11f) t.deco = DECO_FLOWERS;
            break;
          case G_ROCK: if (r < 0.07f) t.deco = DECO_BOULDER; break;
          case G_DIRT: if (r < 0.015f) t.deco = DECO_BOULDER; break;
          default: break;
        }
      }
    }
  // Ore patches. Guaranteed starter patches near spawn, then random ones across the island.
  auto patch = [&](int px, int py, int rad, ItemId ore, int richness, uint32_t salt) {
    for (int y = py - rad - 2; y <= py + rad + 2; y++)
      for (int x = px - rad - 2; x <= px + rad + 2; x++) {
        if (!inBounds(x, y)) continue;
        Tile& t = tile(x, y);
        if (t.ground == G_WATER || t.ore != I_NONE) continue;
        float d = std::hypot((float)(x - px), (float)(y - py));
        float lim = rad * (0.78f + 0.45f * vnoise(x / 3.0f, y / 3.0f, sd + salt));
        if (d > lim) continue;
        float f = 1.0f - d / lim;
        t.ore = ore; t.oreAmount = (uint32_t)(richness * (0.25f + f) * (0.8f + 0.4f * rnd01(x, y, sd + salt)));
        t.deco = DECO_NONE;
        if (t.ground == G_SAND) t.ground = G_DIRT;
      }
  };
  int icx = (int)cx, icy = (int)cy;
  patch(icx - 14, icy - 6, 6, I_IRON_ORE, 900, 21);
  patch(icx + 13, icy - 9, 5, I_COPPER_ORE, 800, 22);
  patch(icx - 10, icy + 12, 5, I_COAL, 800, 23);
  patch(icx + 15, icy + 10, 5, I_STONE, 700, 24);
  const ItemId kinds[4] = {I_IRON_ORE, I_COPPER_ORE, I_COAL, I_STONE};
  for (int k = 0; k < 28; k++) {
    int px = 8 + (int)(rnd01(k, 1, sd + 400) * (w_ - 16)), py = 8 + (int)(rnd01(k, 2, sd + 400) * (h_ - 16));
    if (std::hypot(px - cx, py - cy) < 30) continue;
    patch(px, py, 4 + (int)(rnd01(k, 3, sd + 400) * 5), kinds[hash2(k, 4, sd + 400) & 3], 1200, 30 + k);
  }
}

}  // namespace ff
