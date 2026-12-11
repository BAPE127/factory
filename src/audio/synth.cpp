#include "audio/synth.h"
#include <algorithm>
#include <cmath>

namespace ff::audio {

namespace {
constexpr double kPi = 3.14159265358979323846;
enum { W_SINE, W_SQUARE, W_SAW, W_NOISE, W_TRI };
// Chord roots (Hz) of a slow four-chord loop: A minor, F, C, G (calm); and a darker one for when enemies are near.
const double kCalm[4][3]   = {{110.0, 164.81, 220.0}, {87.31, 130.81, 174.61}, {130.81, 196.0, 261.63}, {98.0, 146.83, 196.0}};
const double kDanger[4][3] = {{110.0, 130.81, 164.81}, {103.83, 155.56, 207.65}, {110.0, 130.81, 164.81}, {98.0, 138.59, 185.0}};
}  // namespace

Synth::Synth(int sampleRate) : rate_(sampleRate) {}

void Synth::setVolume(int v) { const float x = std::clamp(v, 0, 10) / 10.0f; master_ = x * x * 0.8f; }

void Synth::setAmbient(float activity, float danger) { activity_ = std::clamp(activity, 0.0f, 1.0f); danger_ = std::clamp(danger, 0.0f, 1.0f); }

int Synth::activeVoices() const { int n = 0; for (const Voice& v : v_) n += v.on; return n; }

void Synth::spawn(int wave, float f0, float f1, float secs, float gain, float delay, float lpK, float atk, float decay, bool sustain) {
  int slot = -1, oldest = 0, oldT = -1;
  for (int i = 0; i < MAXV; i++) { if (!v_[i].on) { slot = i; break; } if (v_[i].t > oldT) { oldT = v_[i].t; oldest = i; } }
  if (slot < 0) slot = oldest;   // steal the voice that has been playing longest
  Voice& v = v_[slot];
  v = Voice{}; v.on = true; v.wave = wave; v.f = f0; v.len = std::max(1, (int)(secs * rate_)); v.delay = (int)(delay * rate_);
  // exponential frequency sweep as a per-sample multiplier (float powf: the double pow needs a newer glibc than the target has)
  v.mult = (f0 > 1 && f1 > 1) ? (double)std::pow(f1 / f0, 1.0f / (float)v.len) : 1.0;
  v.gain = gain; v.lpK = lpK; v.atk = atk; v.decay = decay; v.sustain = sustain;
}

void Synth::play(Sfx s, float g) {
  switch (s) {
    case SFX_CLICK:   spawn(W_SQUARE, 1200, 900, 0.03f, 0.10f * g); break;
    case SFX_SELECT:  spawn(W_SINE, 660, 660, 0.09f, 0.25f * g); spawn(W_SINE, 990, 990, 0.12f, 0.25f * g, 0.05f); break;
    case SFX_PLACE:   spawn(W_SINE, 220, 110, 0.10f, 0.40f * g); spawn(W_NOISE, 0, 0, 0.05f, 0.25f * g, 0, 0.18f); break;
    case SFX_REMOVE:  spawn(W_SINE, 320, 140, 0.11f, 0.30f * g); spawn(W_NOISE, 0, 0, 0.07f, 0.22f * g, 0, 0.3f); break;
    case SFX_ERROR:   spawn(W_SQUARE, 150, 105, 0.16f, 0.16f * g, 0, 1, 0.004f, 3); break;
    case SFX_PICKUP:  spawn(W_SINE, 880, 1320, 0.07f, 0.18f * g); break;
    case SFX_MINE:    spawn(W_NOISE, 0, 0, 0.05f, 0.26f * g, 0, 0.3f); spawn(W_SINE, 190, 150, 0.05f, 0.25f * g); break;
    case SFX_CRAFT:   spawn(W_SINE, 520, 520, 0.08f, 0.22f * g); spawn(W_SINE, 780, 780, 0.10f, 0.22f * g, 0.06f); break;
    case SFX_SHOT:    spawn(W_NOISE, 0, 0, 0.09f, 0.35f * g, 0, 0.6f, 0.001f, 5); spawn(W_SAW, 420, 90, 0.10f, 0.22f * g); break;
    case SFX_HURT:    spawn(W_SAW, 210, 80, 0.22f, 0.32f * g); spawn(W_NOISE, 0, 0, 0.12f, 0.2f * g, 0, 0.4f); break;
    case SFX_DEATH:   spawn(W_SAW, 320, 40, 0.9f, 0.32f * g, 0, 1, 0.004f, 3); spawn(W_NOISE, 0, 0, 0.6f, 0.25f * g, 0, 0.1f, 0.004f, 3); break;
    case SFX_KILL:    spawn(W_NOISE, 0, 0, 0.16f, 0.30f * g, 0, 0.22f); spawn(W_SINE, 150, 60, 0.15f, 0.30f * g); break;
    case SFX_LOSS:    spawn(W_NOISE, 0, 0, 0.55f, 0.42f * g, 0, 0.12f, 0.002f, 4); spawn(W_SINE, 95, 35, 0.5f, 0.40f * g); break;
    case SFX_TECH: { const float n[4] = {523.25f, 659.25f, 783.99f, 1046.5f}; for (int i = 0; i < 4; i++) spawn(W_SINE, n[i], n[i], i == 3 ? 0.5f : 0.2f, 0.22f * g, 0.11f * i, 1, 0.004f, 3); break; }
    case SFX_BEEP:    spawn(W_SQUARE, 880, 880, 0.12f, 0.14f * g, 0, 1, 0.004f, 2.5f); break;
    case SFX_LAUNCH:  spawn(W_NOISE, 0, 0, 6.0f, 0.38f * g, 0, 0.05f, 0.6f, 0, true); spawn(W_SAW, 55, 85, 6.0f, 0.22f * g, 0, 1, 0.6f, 0, true); break;
    case SFX_VICTORY: { const float n[4] = {523.25f, 659.25f, 783.99f, 1046.5f}; for (int i = 0; i < 4; i++) { const float t = 0.18f * i, len = i == 3 ? 1.6f : 0.4f; spawn(W_TRI, n[i], n[i], len, 0.26f * g, t, 1, 0.01f, 2.2f); spawn(W_SINE, n[i] * 2, n[i] * 2, len, 0.08f * g, t, 1, 0.01f, 2.2f); } break; }
    case SFX_SAVE:    spawn(W_SINE, 660, 660, 0.08f, 0.2f * g); spawn(W_SINE, 990, 990, 0.16f, 0.2f * g, 0.08f); break;
    default: break;
  }
}

float Synth::sample() {
  float mix = 0;
  for (Voice& v : v_) {
    if (!v.on) continue;
    if (v.delay > 0) { v.delay--; continue; }
    const double u = (double)v.t / v.len;
    float s = 0;
    switch (v.wave) {
      case W_SINE: s = (float)std::sin(2 * kPi * v.ph); break;
      case W_SQUARE: s = std::fmod(v.ph, 1.0) < 0.5 ? 0.6f : -0.6f; break;
      case W_SAW: s = (float)(std::fmod(v.ph, 1.0) * 2 - 1) * 0.7f; break;
      case W_TRI: s = (float)(std::fabs(std::fmod(v.ph, 1.0) * 4 - 2) - 1); break;
      case W_NOISE: v.lp += v.lpK * (noise() - v.lp); s = v.lp * 1.6f; break;
    }
    v.ph += v.f / rate_; v.f *= v.mult;
    const float t = (float)v.t / rate_;
    float env = std::min(1.0f, t / std::max(1e-4f, v.atk));
    if (v.sustain) { const float rest = (float)(v.len - v.t) / rate_; env *= std::min(1.0f, rest / 1.2f); }
    else env *= std::exp(-v.decay * (float)u);
    mix += s * env * v.gain;
    if (++v.t >= v.len) v.on = false;
  }

  // ambience: wind + a machinery hum that follows how many machines are working
  actS_ += (activity_ - actS_) * 0.0002f; danS_ += (danger_ - danS_) * 0.0003f;
  windLp_ += 0.004 * (noise() - windLp_);
  trem_ += 0.23 / rate_; humPh_ += 55.0 / rate_;
  const float gust = 0.6f + 0.4f * (float)std::sin(2 * kPi * trem_ * 0.3);
  mix += (float)windLp_ * 0.5f * gust;
  mix += (float)(std::sin(2 * kPi * humPh_) + 0.5 * std::sin(4 * kPi * humPh_ * 1.002)) * 0.014f * (0.25f + 0.75f * actS_);

  // music: slow pad over a four-chord loop with a sparse pluck arpeggio; darker harmony and faster pulse when enemies are near
  if (musicOn_) {
    const double chordLen = 9.0; mt_ += 1.0 / rate_;
    if (mt_ >= chordLen) { mt_ -= chordLen; chord_ = (chord_ + 1) & 3; }
    const double ph = mt_ / chordLen, swell = std::sin(kPi * ph);   // each chord swells in and out
    const double (*ch)[3] = danS_ > 0.5f ? kDanger : kCalm;
    float pad = 0;
    for (int i = 0; i < 3; i++) for (int d = 0; d < 2; d++) {
      double& p = padPh_[i * 2 + d]; p += ch[chord_][i] * (d ? 1.003 : 0.997) / rate_; if (p >= 1) p -= 1;
      pad += (float)std::sin(2 * kPi * p) * 0.5f;
    }
    mix += pad * 0.030f * (float)(0.15 + 0.85 * swell);
    stepT_ += 1.0 / rate_;
    const double stepLen = danS_ > 0.5f ? 0.30 : 0.55;
    if (stepT_ >= stepLen) {
      stepT_ -= stepLen;
      if (mnoise() < (danS_ > 0.5f ? 0.8f : 0.55f)) { arpF_ = ch[chord_][(int)(mnoise() * 3) % 3] * (mnoise() < 0.5f ? 4.0 : 2.0); arpEnv_ = 1; }
    }
    if (arpEnv_ > 1e-4) { arpPh_ += arpF_ / rate_; if (arpPh_ >= 1) arpPh_ -= 1; mix += (float)(std::sin(2 * kPi * arpPh_) * arpEnv_) * 0.04f; arpEnv_ *= 1.0 - 3.2 / rate_; }
  }

  return std::tanh(mix * master_ * 2.2f);   // soft limiter: never exceeds +-1
}

void Synth::render(int16_t* out, int frames) {
  for (int i = 0; i < frames; i++) out[i] = (int16_t)std::lrintf(sample() * 30000.0f);
}

}  // namespace ff::audio
