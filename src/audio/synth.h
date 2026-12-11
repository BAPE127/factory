// Procedural sound and music. No SDL, no files: everything is synthesised sample by sample from a few oscillators,
// so it is deterministic (same triggers + same sample count => same samples, whatever the block size) and testable on the host.
#pragma once
#include <cstdint>

namespace ff::audio {

enum Sfx {
  SFX_CLICK, SFX_SELECT, SFX_PLACE, SFX_REMOVE, SFX_ERROR, SFX_PICKUP, SFX_MINE, SFX_CRAFT,
  SFX_SHOT, SFX_HURT, SFX_DEATH, SFX_KILL, SFX_LOSS, SFX_TECH, SFX_BEEP, SFX_LAUNCH, SFX_VICTORY, SFX_SAVE,
  SFX_COUNT
};

class Synth {
 public:
  explicit Synth(int sampleRate = 44100);
  void setVolume(int v);                        // master 0..10 (0 = silent)
  void play(Sfx s, float gain = 1.0f);
  void setAmbient(float activity, float danger); // 0..1 each: how busy the factory is, how close the enemies are
  void setMusic(bool on) { musicOn_ = on; }
  void render(int16_t* out, int frames);        // mono signed 16-bit
  int activeVoices() const;
  int rate() const { return rate_; }

 private:
  struct Voice {
    bool on = false; int wave = 0; double ph = 0, f = 0, mult = 1; int t = 0, len = 0, delay = 0;
    float gain = 0, lpK = 1, lp = 0; float atk = 0.004f, decay = 4; bool sustain = false;
  };
  static constexpr int MAXV = 24;
  Voice v_[MAXV];
  int rate_;
  float master_ = 0.49f, activity_ = 0, danger_ = 0, actS_ = 0, danS_ = 0;
  bool musicOn_ = true;
  uint32_t rng_ = 0x9E3779B9u;
  // ambience / music state
  double humPh_ = 0, trem_ = 0, windLp_ = 0, padPh_[8] = {}; double mt_ = 0; int chord_ = 0, step_ = 0; double stepT_ = 0; double arpPh_ = 0, arpF_ = 0, arpEnv_ = 0;
  uint32_t mrng_ = 0x1234567u;

  float noise() { rng_ = rng_ * 1664525u + 1013904223u; return ((rng_ >> 8) & 0xFFFF) / 32768.0f - 1.0f; }
  float mnoise() { mrng_ = mrng_ * 1664525u + 1013904223u; return (mrng_ >> 16) / 65536.0f; }
  void spawn(int wave, float f0, float f1, float secs, float gain, float delay = 0, float lpK = 1, float atk = 0.004f, float decay = 4, bool sustain = false);
  float sample();
};

}  // namespace ff::audio
