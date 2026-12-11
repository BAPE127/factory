#include "game/audio_dev.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace ff {

void AudioOut::callback(void* ud, Uint8* stream, int len) {
  AudioOut* a = static_cast<AudioOut*>(ud);
  const int frames = len / (int)(2 * sizeof(int16_t));
  static thread_local std::vector<int16_t> mono; mono.resize(frames);
  a->syn_->render(mono.data(), frames);
  int16_t* o = reinterpret_cast<int16_t*>(stream);
  int pk = a->peak_;
  for (int i = 0; i < frames; i++) { o[2 * i] = o[2 * i + 1] = mono[i]; pk = std::max(pk, (int)std::abs((int)mono[i])); }
  a->peak_ = pk; a->frames_ += frames;
}

bool AudioOut::open(int volume) {
  if (dev_) return true;
  if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { std::fprintf(stderr, "audio: unavailable (%s)\n", SDL_GetError()); return false; }
  SDL_AudioSpec want{}, got{};
  want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = &AudioOut::callback; want.userdata = this;
  syn_ = new audio::Synth(44100); syn_->setVolume(volume);
  dev_ = SDL_OpenAudioDevice(nullptr, 0, &want, &got, 0);   // no allowed changes: SDL converts to exactly this format
  if (!dev_) { std::fprintf(stderr, "audio: cannot open device (%s)\n", SDL_GetError()); delete syn_; syn_ = nullptr; return false; }
  std::fprintf(stderr, "audio: %s, %d Hz, %d ch, %d-frame buffer\n", SDL_GetCurrentAudioDriver(), got.freq, got.channels, got.samples);
  SDL_PauseAudioDevice(dev_, 0);
  return true;
}

void AudioOut::close() {
  if (!dev_) return;
  std::fprintf(stderr, "audio: rendered %llu frames, peak %d\n", (unsigned long long)frames_, peak_);
  SDL_CloseAudioDevice(dev_); dev_ = 0; delete syn_; syn_ = nullptr;
}

void AudioOut::play(audio::Sfx s, float gain) { if (!dev_) return; SDL_LockAudioDevice(dev_); syn_->play(s, gain); SDL_UnlockAudioDevice(dev_); }
void AudioOut::setVolume(int v) { if (!dev_) return; SDL_LockAudioDevice(dev_); syn_->setVolume(v); SDL_UnlockAudioDevice(dev_); }
void AudioOut::setAmbient(float a, float d) { if (!dev_) return; SDL_LockAudioDevice(dev_); syn_->setAmbient(a, d); SDL_UnlockAudioDevice(dev_); }

void AudioWatch::reset(const World& w) {
  have_ = true; lastShot_ = 0; for (const Shot& s : w.shots()) lastShot_ = std::max(lastShot_, s.tick);
  kills_ = w.kills; lost_ = w.structuresLost; hurt_ = w.player.hurtTick; deaths_ = w.player.deaths; tech_ = w.lastTechDone; won_ = w.won;
  items_ = 0; for (int i = 1; i < I_COUNT; i++) items_ += w.player.inv.count((ItemId)i);
  siloPrev_ = 0; for (const Entity& e : w.entities()) if (e.alive && e.kind == E_SILO) siloPrev_ = std::max<int>(siloPrev_, e.siloState);
}

void AudioWatch::update(AudioOut& out, const World& w, double dt) {
  using namespace audio;
  if (!out.ok()) return;
  if (!have_) reset(w);
  mineT_ -= dt; pickT_ -= dt; shotT_ -= dt; killT_ -= dt; ambT_ -= dt; beepT_ -= dt;
  // combat
  int nShots = 0; uint64_t newest = lastShot_; bool engineer = false;
  for (const Shot& s : w.shots()) if (s.tick > lastShot_) { nShots++; newest = std::max(newest, s.tick); engineer |= s.kind == 1; }
  lastShot_ = newest;
  if (nShots && (engineer || shotT_ <= 0)) { out.play(SFX_SHOT, engineer ? 0.9f : 0.45f); shotT_ = 0.09; }
  if (w.player.deaths > deaths_) out.play(SFX_DEATH); else if (w.player.hurtTick != hurt_ && w.player.hurtTick > 0) out.play(SFX_HURT);
  deaths_ = w.player.deaths; hurt_ = w.player.hurtTick;
  if (w.kills > kills_ && killT_ <= 0) { out.play(SFX_KILL); killT_ = 0.12; }
  kills_ = w.kills;
  if (w.structuresLost > lost_) out.play(SFX_LOSS);
  lost_ = w.structuresLost;
  // progress
  if (w.lastTechDone != tech_ && w.lastTechDone >= 0) out.play(SFX_TECH);
  tech_ = w.lastTechDone;
  if (w.won && !won_) out.play(SFX_VICTORY);
  won_ = w.won;
  // hand work: mining ticks, pick-ups
  if (w.player.mining && mineT_ <= 0) { out.play(SFX_MINE); mineT_ = 0.24; }
  int items = 0; for (int i = 1; i < I_COUNT; i++) items += w.player.inv.count((ItemId)i);
  if (items > items_ && pickT_ <= 0) { out.play(SFX_PICKUP); pickT_ = 0.1; }
  items_ = items;
  // rocket silo: a beep each second of the countdown, a roar when the rocket leaves
  int silo = 0; for (const Entity& e : w.entities()) if (e.alive && e.kind == E_SILO) silo = std::max<int>(silo, e.siloState);
  if (silo == 1 && beepT_ <= 0) { out.play(SFX_BEEP); beepT_ = 1.0; }
  if (silo == 2 && siloPrev_ != 2) out.play(SFX_LAUNCH);
  siloPrev_ = silo;
  // ambience follows how many machines run and how many crawlers are close
  if (ambT_ <= 0) {
    ambT_ = 0.5; int working = 0, near = 0;
    for (const Entity& e : w.entities()) if (e.alive && e.working) working++;
    for (const Enemy& en : w.enemies()) if (std::hypot(en.x - w.player.x, en.y - w.player.y) < 24) near++;
    out.setAmbient(std::min(1.0f, working / 20.0f), std::min(1.0f, near / 4.0f));
  }
}

}  // namespace ff
