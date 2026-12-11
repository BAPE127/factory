// SDL audio output for the procedural synthesiser, plus the glue that turns simulation changes into sounds.
#pragma once
#include <SDL.h>
#include <cstdint>
#include "audio/synth.h"
#include "sim/world.h"

namespace ff {

class AudioOut {
 public:
  ~AudioOut() { close(); }
  bool open(int volume);            // false (and silent no-ops afterwards) when there is no audio device
  void close();
  bool ok() const { return dev_ != 0; }
  void play(audio::Sfx s, float gain = 1.0f);
  void setVolume(int v);
  void setAmbient(float activity, float danger);
  uint64_t framesRendered() const { return frames_; }
  int peakSeen() const { return peak_; }
 private:
  static void callback(void* ud, Uint8* stream, int len);
  SDL_AudioDeviceID dev_ = 0;
  audio::Synth* syn_ = nullptr;
  uint64_t frames_ = 0; int peak_ = 0;
};

// Watches the world between frames and plays what changed: shots, hits, kills, research, rocket launches, pick-ups, mining.
class AudioWatch {
 public:
  void reset(const World& w);       // call after the world is replaced (new game / load) so old counters don't fire sounds
  void update(AudioOut& out, const World& w, double dt);
 private:
  bool have_ = false;
  uint64_t lastShot_ = 0, kills_ = 0, lost_ = 0, hurt_ = 0; int deaths_ = 0, tech_ = -1; bool won_ = false; int items_ = 0;
  double mineT_ = 0, pickT_ = 0, shotT_ = 0, killT_ = 0, ambT_ = 0, beepT_ = 0; int siloPrev_ = 0;
};

}  // namespace ff
