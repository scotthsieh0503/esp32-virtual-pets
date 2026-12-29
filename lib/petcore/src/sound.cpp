#include "sound.h"

#include <cmath>
#include <cstddef>

enum Wave : uint8_t { kSine, kTri, kSquare, kNoise };

// One slide from one pitch to another. Pitch 0 is silence.
struct Note { uint16_t from, to, ms; Wave wave; uint8_t vol; };

namespace {

constexpr int C5 = 523, D5 = 587, E5 = 659, F5 = 698, G5 = 784, A5 = 880, C6 = 1047, D6 = 1175, E6 = 1319, G6 = 1568;
#define REST(ms) {0, 0, ms, kSine, 0}

const Note tick[] = {{1100, 1400, 35, kSine, 45}};
const Note knock[] = {{420, 260, 45, kTri, 80}, REST(60), {460, 280, 45, kTri, 70}};
const Note dinoChirp[] = {{700, 1250, 90, kTri, 75}, REST(40), {850, 1500, 80, kTri, 80}, {1500, 1000, 90, kTri, 70}};
const Note pandaChirp[] = {{950, 1250, 110, kSine, 80}, {1250, 900, 130, kSine, 75}, REST(50), {1050, 1400, 120, kSine, 70}};
const Note roar[] = {{260, 420, 120, kSquare, 45}, {420, 330, 220, kSquare, 50}, {330, 180, 260, kSquare, 40}};
// Crunches line up with the chewing animation in app.cpp.
#define CRUNCH {3800, 1500, 55, kNoise, 75}, {1800, 700, 50, kNoise, 60}, REST(209)
const Note munch[] = {REST(550), CRUNCH, CRUNCH, CRUNCH, CRUNCH, {700, 1100, 120, kSine, 60}};
const Note nope[] = {{520, 470, 130, kTri, 75}, REST(50), {400, 330, 220, kTri, 75}};
const Note wash[] = {{500, 1200, 90, kSine, 60}, REST(70), {700, 1600, 80, kSine, 60}, REST(90), {450, 1000, 100, kSine, 60},
                     REST(60), {800, 1800, 70, kSine, 60}, REST(110), {550, 1300, 90, kSine, 60}, REST(70),
                     {900, 1900, 80, kSine, 60}, REST(120), {C6, C6, 90, kSine, 60}, {G6, G6, 260, kSine, 60}};
const Note sparkle[] = {{C6, C6, 80, kSine, 65}, {E6, E6, 80, kSine, 65}, {G6, G6, 80, kSine, 65}, {2093, 2093, 280, kSine, 60}};
const Note lullaby[] = {{E5, E5, 280, kSine, 60}, {G5, G5, 420, kSine, 60}, {E5, E5, 280, kSine, 55}, {D5, D5, 280, kSine, 50}, {C5, C5, 700, kSine, 45}};
const Note morning[] = {{G5, G5, 120, kSine, 60}, {C6, C6, 120, kSine, 65}, {E6, E6, 260, kSine, 65}};
const Note toot[] = {{290, 340, 90, kSquare, 45}, {320, 210, 190, kSquare, 45}};
const Note sad[] = {{G5, F5, 260, kTri, 65}, {E5, D5, 280, kTri, 60}, {C5, 440, 480, kTri, 55}};
const Note pop[] = {{900, 2000, 60, kSine, 75}, {E6, E6, 90, kSine, 60}};
const Note go[] = {{C5, C5, 110, kTri, 65}, {E5, E5, 110, kTri, 65}, {G5, G5, 110, kTri, 65}, {C6, C6, 240, kTri, 70}};
const Note finish[] = {{G5, G5, 120, kTri, 70}, {G5, G5, 120, kTri, 70}, {C6, C6, 180, kTri, 75}, {A5, A5, 120, kTri, 70}, {C6, C6, 420, kTri, 75}};
// Shell cracks, then a tune.
const Note hatch[] = {{3000, 900, 45, kNoise, 80}, REST(110), {3400, 1000, 45, kNoise, 80}, REST(80), {3800, 700, 90, kNoise, 85}, REST(120),
                      {C5, C5, 150, kTri, 70}, {E5, E5, 150, kTri, 70}, {G5, G5, 150, kTri, 75}, {C6, C6, 300, kTri, 80},
                      {G5, G5, 150, kTri, 70}, {C6, C6, 150, kTri, 75}, {E6, E6, 650, kTri, 80}};
const Note growTune[] = {{G5, G5, 130, kTri, 75}, {G5, G5, 130, kTri, 75}, {G5, G5, 130, kTri, 75}, {C6, C6, 380, kTri, 80},
                     {A5, A5, 190, kTri, 75}, {C6, C6, 190, kTri, 75}, {D6, D6, 190, kTri, 75}, {E6, E6, 700, kTri, 80}};

struct Clip { const Note* notes; int count; };
template <int N> constexpr Clip clip(const Note (&n)[N]) { return {n, N}; }
const Clip clips[] = {clip(tick), clip(knock), clip(dinoChirp), clip(pandaChirp), clip(roar), clip(munch),
                      clip(nope), clip(wash), clip(sparkle), clip(lullaby), clip(morning), clip(toot),
                      clip(sad), clip(pop), clip(go), clip(finish), clip(hatch), clip(growTune)};
static_assert(sizeof clips / sizeof *clips == size_t(Sfx::Count), "one clip per sound, in order");

}  // namespace

void Synth::setVolume(int level) {
  // Loudness is heard in decibels, so equal steps need a curve.
  float db = (level - 7) * (level > 7 ? 1.4f : 4.0f);  // any louder would distort
  gain_ = level <= 0 ? 0 : std::pow(10.0f, db / 20);
}

void Synth::play(Sfx s) {
  uint8_t in = in_.load(std::memory_order_relaxed), nxt = (in + 1) % sizeof queue_;
  if (nxt == out_.load(std::memory_order_acquire)) return;  // full: skip it
  queue_[in] = uint8_t(s);
  in_.store(nxt, std::memory_order_release);
}

void Synth::start(Sfx s) {
  // Use a free voice, or cut off the one closest to finishing.
  Voice* v = &voices_[0];
  for (Voice& o : voices_) {
    if (!o.note) { v = &o; break; }
    if (o.left < v->left) v = &o;
  }
  const Clip& c = clips[int(s)];
  *v = Voice{};
  v->note = c.notes;
  v->left = c.count;
  v->len = c.notes->ms * kRate / 1000;
}

float Synth::next(Voice& v) {
  const Note& n = *v.note;
  float t = float(v.pos) / v.len, out = 0;
  if (n.from) {
    float before = v.phase;
    v.phase += (n.from + (n.to - n.from) * t) / kRate;
    if (v.phase >= 1) v.phase -= 1;
    switch (n.wave) {
      case kSine: { float x = v.phase * 2 - 1; out = 4 * x * (1 - std::fabs(x)); break; }
      case kTri: out = 4 * std::fabs(v.phase - 0.5f) - 1; break;
      case kSquare: out = v.phase < 0.5f ? 0.8f : -0.8f; break;
      case kNoise:
        if (v.phase < before) {
          rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
          v.noise = (rng_ & 0xFFFF) / 32768.0f - 1;
        }
        out = v.noise;
        break;
    }
    // Quick fade in and out so notes don't click.
    float in = v.pos / 64.0f, tail = (v.len - v.pos) / 160.0f;
    float env = (1 - 0.6f * t) * (in < 1 ? in : 1) * (tail < 1 ? tail : 1);
    out *= env * n.vol / 100;
  }
  if (++v.pos >= v.len) {
    v.pos = 0;
    if (--v.left > 0) v.len = (++v.note)->ms * kRate / 1000;
    else v.note = nullptr;
  }
  return out;
}

void Synth::fill(int16_t* out, int samples) {
  for (uint8_t o = out_.load(std::memory_order_relaxed); o != in_.load(std::memory_order_acquire);) {
    start(Sfx(queue_[o]));
    o = (o + 1) % sizeof queue_;
    out_.store(o, std::memory_order_release);
  }
  const float gain = 0.7f * gain_;
  for (int i = 0; i < samples; i++) {
    float s = 0;
    for (Voice& v : voices_)
      if (v.note) s += next(v);
    s *= gain;
    out[i] = int16_t((s > 1 ? 1 : s < -1 ? -1 : s) * 32000);
  }
}

bool Synth::active() const {
  if (in_.load() != out_.load()) return true;
  for (const Voice& v : voices_)
    if (v.note) return true;
  return false;
}
