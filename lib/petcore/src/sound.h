// Generated sound effects, shared by the board and the emulator.
#pragma once
#include <atomic>
#include <cstdint>

enum class Sfx : uint8_t {
  Tick, Knock, DinoChirp, PandaChirp, Roar, Munch, Nope, Wash, Sparkle,
  Lullaby, Morning, Toot, Sad, Pop, Start, Finish, Hatch, Grow, Count
};

struct Note;

// play() may be called from the game while another thread or core calls fill().
class Synth {
 public:
  static constexpr int kRate = 16000;
  void play(Sfx s);
  void fill(int16_t* out, int samples);  // mono
  void setVolume(int level);             // 0..10, 7 is normal loudness
  bool active() const;                   // call from the fill() side only

 private:
  struct Voice {
    const Note* note = nullptr;  // null = free
    int left = 0, pos = 0, len = 0;
    float phase = 0, noise = 0;
  };
  void start(Sfx s);
  float next(Voice& v);
  Voice voices_[3];
  uint8_t queue_[8] = {};
  std::atomic<uint8_t> in_{0}, out_{0};
  std::atomic<float> gain_{1};
  uint32_t rng_ = 0x1234567;
};
