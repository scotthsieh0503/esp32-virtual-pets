#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "tuning.h"

using tuning::kNeedLow;

namespace {

static_assert(std::is_trivially_copyable<PetState>::value, "PetState is saved byte for byte");

constexpr uint32_t kMagic = 0x50455453;  // "PETS"
constexpr uint32_t kSaveVersion = 2;  // 1 had no settings; load() still accepts it
constexpr size_t kSaveSizeV1 = App::kSaveSize - 4;
// Settings word: bit 0 muted, bits 1-2 chosen pet + 1 (0 = none), bits 4-7 volume, bits 8-11 brightness,
// bits 12-14 auto-off choice + 1. A zero there means an older save: keep the default.
constexpr uint32_t kFlagMuted = 1;
constexpr uint32_t kAutosaveMs = 60 * 1000;
constexpr float kGameMs = 20000;
constexpr float kHoldMs = 1500;

constexpr float kPetX = kMid, kPetY = 340, kPetScale = 0.86f;
constexpr Color kInk = rgb(0x2B2440), kWhite = rgb(0xFFFFFF), kGold = rgb(0xFFD54A);

enum Button { kFeed, kPlay, kWash, kSleep, kMedicine, kButtons };
constexpr float kBtnR = 36;
const Pt kBtn[kButtons] = {{84, 334}, {148, 392}, {233, 414}, {318, 392}, {382, 334}};
const Color kBtnCol[kButtons] = {rgb(0xFF8A5C), rgb(0xF2B632), rgb(0x4DB6E8), rgb(0x7E78D8), rgb(0xEF5F7A)};

constexpr Pt kHomeGear = {431, 233};  // settings, while with a pet
constexpr Pt kMenuA = {138, 236}, kMenuB = {328, 236}, kBack = {233, 398};
constexpr Pt kYes = {140, 310}, kNo = {326, 310};
constexpr float kMenuR = 74;
constexpr Pt kSpeaker = {196, 408}, kGear = {270, 408};

// Settings screen
constexpr float kBarL = 138, kBarR = 388;
constexpr float kBarY[2] = {118, 180};  // volume, brightness
constexpr Pt kDone = {kMid, 410};
constexpr Pt kNextPage = {432, 233}, kPrevPage = {34, 233};
constexpr int kPages = 2;
// Page 2
constexpr int kOffChoices = 4;
constexpr int kOffSeconds[kOffChoices] = {10, 20, 30, 60};
constexpr Pt offAt(int i) { return {110.0f + i * 82, 178}; }
constexpr float kOverX = 145, kOverY = 284, kOverW = 176, kOverH = 50;
bool onStartOver(float x, float y) {
  return x > kOverX - 6 && x < kOverX + kOverW + 6 && y > kOverY - 8 && y < kOverY + kOverH + 8;
}
constexpr Pt kAmPm = {334, 292};
struct ClockArrow { Pt at; int step; };  // minutes
constexpr ClockArrow kArrows[4] = {{{143, 246}, 60}, {{143, 338}, -60}, {{233, 246}, 1}, {{233, 338}, -1}};

bool near(float x, float y, Pt p, float r) {
  return (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y) <= r * r;
}

uint32_t checksum(const uint8_t* p, size_t n) {
  uint32_t h = 2166136261u;
  while (n--) h = (h ^ *p++) * 16777619u;
  return h;
}

void label(Canvas& c, const char* s, float y, float size) {
  float w = Canvas::textWidth(s, size) + size * 1.6f;
  c.rrect(kMid - w / 2, y - size * 0.55f, w, size * 2.1f, size, kInk, 0.72f);
  c.text(s, kMid, y, size, kWhite);
}

void chevron(Canvas& c, Pt p, bool up, Color col) {
  float d = up ? 5 : -5;
  c.capsule({p.x - 9, p.y + d}, {p.x, p.y - d}, 3.6f, 3.6f, col);
  c.capsule({p.x + 9, p.y + d}, {p.x, p.y - d}, 3.6f, 3.6f, col);
}

void speakerIcon(Canvas& c, Pt k, bool muted) {
  c.rrect(k.x - 15, k.y - 5, 10, 10, 2, kWhite);
  const Pt cone[4] = {{k.x - 9, k.y - 4}, {k.x + 1, k.y - 12}, {k.x + 1, k.y + 12}, {k.x - 9, k.y + 4}};
  c.poly(cone, 4, kWhite);
  if (muted) {
    c.capsule({k.x + 7, k.y - 5}, {k.x + 16, k.y + 5}, 1.8f, 1.8f, kWhite);
    c.capsule({k.x + 16, k.y - 5}, {k.x + 7, k.y + 5}, 1.8f, 1.8f, kWhite);
  } else {
    c.curve({k.x + 6, k.y - 5}, {k.x + 10, k.y}, {k.x + 6, k.y + 5}, 3, kWhite);
    c.curve({k.x + 11, k.y - 9}, {k.x + 18, k.y}, {k.x + 11, k.y + 9}, 3, kWhite);
  }
}

void gearButton(Canvas& c, Pt g, float r) {
  const Color teal = rgb(0x4FA8C9);
  c.circle(g.x, g.y, r, teal);
  for (int i = 0; i < 4; i++) {
    float a = i * 0.7854f, cx = std::cos(a) * 14, cy = std::sin(a) * 14;
    c.capsule({g.x - cx, g.y - cy}, {g.x + cx, g.y + cy}, 3.4f, 3.4f, kWhite);
  }
  c.circle(g.x, g.y, 11.5f, kWhite);
  c.circle(g.x, g.y, 5, teal);
}

void backButton(Canvas& c) {
  c.circle(kBack.x, kBack.y, 34, kWhite, 0.95f);
  c.capsule({kBack.x - 9, kBack.y}, {kBack.x + 5, kBack.y - 13}, 4, 4, kInk);
  c.capsule({kBack.x - 9, kBack.y}, {kBack.x + 5, kBack.y + 13}, 4, 4, kInk);
}

void menuFoods(const Pet& p, Food& a, Food& b) {
  bool dino = p.state().species == Species::Dino;
  a = dino ? Food::Leaf : Food::Bamboo;
  b = dino ? Food::Meat : Food::Apple;
}

}  // namespace

// --- Setup and saving --------------------------------------------------------

void App::begin(uint32_t seed) {
  rng_ = seed | 1;
  pets_[0].reset(Species::Dino, seed ^ 0x9E3779B9u);
  pets_[1].reset(Species::Panda, seed ^ 0x51ED270Bu);
}

void App::save(uint8_t* out) const {
  std::memcpy(out, &kMagic, 4);
  std::memcpy(out + 4, &kSaveVersion, 4);
  std::memcpy(out + 8, &pets_[0].state(), sizeof(PetState));
  std::memcpy(out + 8 + sizeof(PetState), &pets_[1].state(), sizeof(PetState));
  uint32_t flags = (muted_ ? kFlagMuted : 0) | uint32_t(chosen_ + 1) << 1 | uint32_t(volume_) << 4 | uint32_t(brightness_) << 8 |
                   uint32_t(offChoice_ + 1) << 12;
  std::memcpy(out + 8 + 2 * sizeof(PetState), &flags, 4);
  uint32_t sum = checksum(out, kSaveSize - 4);
  std::memcpy(out + kSaveSize - 4, &sum, 4);
}

bool App::load(const uint8_t* d, size_t n) {
  if (n != kSaveSize && n != kSaveSizeV1) return false;
  uint32_t magic, ver, sum, flags = 0;
  std::memcpy(&magic, d, 4);
  std::memcpy(&ver, d + 4, 4);
  std::memcpy(&sum, d + n - 4, 4);
  if (magic != kMagic || ver != (n == kSaveSize ? kSaveVersion : 1) || sum != checksum(d, n - 4)) return false;
  if (ver >= 2) std::memcpy(&flags, d + 8 + 2 * sizeof(PetState), 4);
  muted_ = flags & kFlagMuted;
  if (int b = flags >> 8 & 15) {
    brightness_ = std::min(b, 10);
    volume_ = std::min<int>(flags >> 4 & 15, 10);
  }
  if (int o = flags >> 12 & 7) offChoice_ = std::min(o - 1, kOffChoices - 1);
  for (int i = 0; i < 2; i++) {
    PetState s;
    std::memcpy(&s, d + 8 + i * sizeof(PetState), sizeof s);
    pets_[i].restore(s);
  }
  chosen_ = std::min<int>(flags >> 1 & 3, 2) - 1;
  if (chosen_ >= 0) open(chosen_);
  return true;
}

void App::sound(Sfx s) {
  if (!muted() && soundCount_ < int(sizeof sounds_ / sizeof *sounds_)) sounds_[soundCount_++] = s;
}

bool App::nextSound(Sfx& s) {
  if (!soundCount_) return false;
  s = sounds_[0];
  soundCount_--;
  for (int i = 0; i < soundCount_; i++) sounds_[i] = sounds_[i + 1];
  return true;
}

// The pet's own voice.
void App::chirp() {
  const PetState& s = active().state();
  if (s.asleep) return;
  if (s.stage == Stage::Egg) sound(Sfx::Knock);
  else if (s.species == Species::Panda) sound(Sfx::PandaChirp);
  else sound(s.diet == Diet::Carnivore ? Sfx::Roar : Sfx::DinoChirp);
}

bool App::takeSaveRequest() {
  bool w = wantSave_ || sinceSave_ >= kAutosaveMs;
  if (w) { wantSave_ = false; sinceSave_ = 0; }
  return w;
}

float App::rnd(float lo, float hi) {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return lo + (hi - lo) * ((rng_ >> 8) / 16777216.0f);
}

// --- Settings ----------------------------------------------------------------

bool App::takeClockChange(int& m) {
  if (!clockChanged_) return false;
  clockChanged_ = false;
  m = clock_;
  return true;
}

void App::toggleMute() {
  muted_ = !muted();
  if (!muted_ && !volume_) volume_ = 3;
  wantSave_ = true;
  sound(Sfx::Morning);
}

void App::slide(float x) {
  int v = int(std::lround((x - kBarL) / (kBarR - kBarL) * 10));
  int& value = slider_ ? brightness_ : volume_;
  v = std::max(slider_ ? 1 : 0, std::min(v, 10));  // never let the screen go black
  if (v == value) return;
  value = v;
  if (!slider_) { muted_ = false; sound(Sfx::Pop); }
}

int App::screenOffSeconds() const { return kOffSeconds[offChoice_]; }

void App::openSettings(Screen from) {
  sound(Sfx::Tick);
  settingsFrom_ = from;
  page_ = 0;
  show(Screen::Settings);
}

void App::turnPage(int page) {
  if (page < 0 || page >= kPages) return;
  page_ = page;
  sound(Sfx::Tick);
}

void App::tapSettings(float x, float y) {
  if (near(x, y, kDone, 42)) {
    sound(Sfx::Tick);
    wantSave_ = true;
    return show(settingsFrom_);  // back to where the gear was tapped
  }
  if (near(x, y, kNextPage, 40)) return turnPage(page_ + 1);
  if (near(x, y, kPrevPage, 40)) return turnPage(page_ - 1);
  if (page_ == 0) {
    if (adjustClock()) sound(Sfx::Tick);
    else if (near(x, y, {92, kBarY[0]}, 30)) toggleMute();
    else if (near(x, y, kAmPm, 40)) {
      clock_ = ((clock_ < 0 ? 12 * 60 : clock_) + 720) % 1440;
      clockChanged_ = true;
      sound(Sfx::Tick);
    }
    return;
  }
  for (int i = 0; i < kOffChoices; i++)
    if (near(x, y, offAt(i), 40)) {
      offChoice_ = i;
      wantSave_ = true;
      return sound(Sfx::Tick);
    }
  if (chosen_ >= 0 && onStartOver(x, y)) {
    sound(Sfx::Tick);
    show(Screen::Reset);  // asks first, and YES must be held
  }
}

bool App::adjustClock() {
  for (const ClockArrow& a : kArrows)
    if (near(x0_, y0_, a.at, 33)) {
      int now = clock_ < 0 ? 12 * 60 : clock_;
      if (a.step == 60 || a.step == -60) now += a.step;
      else now = now / 60 * 60 + (now % 60 + a.step + 60) % 60;  // minutes don't carry into hours
      clock_ = (now + 1440) % 1440;
      clockChanged_ = true;
      return true;
    }
  return false;
}

void App::clockText(char out[12]) const {
  std::snprintf(out, 12, "%d:%02d %s", (clock_ / 60 + 11) % 12 + 1, clock_ % 60, clock_ < 720 ? "AM" : "PM");
}

// --- Touch -------------------------------------------------------------------

bool App::held(float x, float y, float r) const {
  return down_ && !moved_ && near(x0_, y0_, {x, y}, r);
}

void App::touch(bool down, float x, float y) {
  if (down && !down_) {
    down_ = true; moved_ = false; downMs_ = 0;
    x0_ = x_ = x; y0_ = y_ = y;
    repeated_ = false;
    slider_ = -1;
    if (screen_ == Screen::Settings && page_ == 0)
      for (int i = 0; i < 2; i++)
        if (std::fabs(y - kBarY[i]) < 28 && x > kBarL - 25) { slider_ = i; slide(x); }
    if (screen_ == Screen::Game)
      for (Star& s : stars_)
        if (s.on && near(x, y, {s.x, s.y}, 50)) {
          s.on = false;
          popped_++;
          sound(Sfx::Pop);
          for (int i = 0; i < 3; i++) spark(Spark::Star, s.x, s.y);
          break;
        }
  } else if (down) {
    x_ = x; y_ = y;
    if (std::fabs(x - x0_) + std::fabs(y - y0_) > 30) moved_ = true;
    if (slider_ >= 0) slide(x);
    if (moved_ && screen_ == Screen::Home) rub(x, y);
  } else if (down_) {
    down_ = false;
    if (slider_ >= 0) { slider_ = -1; wantSave_ = true; return; }
    float dx = x_ - x0_;
    if (screen_ == Screen::Settings && !repeated_ && std::fabs(dx) > 60 && std::fabs(dx) > 1.5f * std::fabs(y_ - y0_))
      return turnPage(page_ + (dx < 0 ? 1 : -1));  // swipe
    if (!repeated_ && !moved_ && downMs_ < 900) tap(x0_, y0_);
  }
}

void App::rub(float x, float y) {
  if (rubWait_ > 0 || anim_ == Anim::Celebrate || !near(x, y, {kPetX, 235}, 100)) return;
  Pet& p = pets_[cur_];
  if (p.isEgg()) { p.warmEgg(); rubWait_ = 500; sound(Sfx::Knock); }
  else if (!p.state().asleep) {
    if (loveMs_ <= 0) chirp();  // once per cuddle, not once per stroke
    p.stroke(); rubWait_ = 300; loveMs_ = 900;
  }
  else return;
  spark(Spark::Heart, x, y - 20);
}

void App::goHome() {
  show(chosen_ < 0 ? Screen::Select : Screen::Home);
  anim_ = Anim::None;
  wantSave_ = true;
}

void App::open(int i) {
  cur_ = chosen_ = i;
  wantSave_ = true;
  anim_ = Anim::None;
  toastMs_ = loveMs_ = 0;
  for (Particle& p : sparks_) p.life = 0;
  show(Screen::Home);
  if (pending_[i]) celebrate();
  else chirp();
}

void App::tap(float x, float y) {
  switch (screen_) {
    case Screen::Select:
      if (near(x, y, kSpeaker, 36)) {
        toggleMute();
      } else if (near(x, y, kGear, 36)) {
        openSettings(Screen::Select);
      } else if (y > 110 && y < 362) open(x < kMid ? 0 : 1);
      break;
    case Screen::Home:
      if (anim_ == Anim::Celebrate) return;
      if (near(x, y, kHomeGear, 40)) {
        return openSettings(Screen::Home);
      }
      if (!active().isEgg())
        for (int i = 0; i < kButtons; i++)
          if (near(x, y, kBtn[i], kBtnR + 6)) return press(i);
      rub(x, y);
      break;
    case Screen::Menu: {
      Food a, b;
      menuFoods(active(), a, b);
      if (near(x, y, kMenuA, kMenuR + 8)) eat(a);
      else if (near(x, y, kMenuB, kMenuR + 8)) eat(b);
      else if (near(x, y, kBack, 50)) { sound(Sfx::Tick); show(Screen::Home); }
      break;
    }
    case Screen::Settings: tapSettings(x, y); break;
    case Screen::Reset:
      if (near(x, y, kNo, 66)) { sound(Sfx::Tick); show(Screen::Home); }
      break;
    default: break;
  }
}

void App::press(int b) {
  if (anim_ == Anim::Eat || anim_ == Anim::Wash || anim_ == Anim::Medicine) return;
  Pet& p = pets_[cur_];
  if (b == kSleep) {
    p.setAsleep(!p.state().asleep);
    toast(p.state().asleep ? "NIGHT NIGHT!" : "GOOD MORNING!");
    sound(p.state().asleep ? Sfx::Lullaby : Sfx::Morning);
    wantSave_ = true;
    return;
  }
  if (p.state().asleep) return toast("SHH! SLEEPING");
  switch (b) {
    case kFeed: sound(Sfx::Tick); show(Screen::Menu); break;
    case kPlay:
      if (p.canPlay()) startGame();
      else { sound(Sfx::Nope); toast(p.state().sick ? "I FEEL SICK" : "TOO SLEEPY"); }
      break;
    case kWash:
      p.wash();
      play(Anim::Wash, 2400);
      sound(Sfx::Wash);
      toast("SPLISH SPLASH!");
      wantSave_ = true;
      break;
    case kMedicine:
      if (p.giveMedicine()) { play(Anim::Medicine, 1800); sound(Sfx::Sparkle); toast("ALL BETTER!"); wantSave_ = true; }
      else { sound(Sfx::Nope); play(Anim::Refuse, 700); toast("I FEEL GREAT!"); }
      break;
  }
}

void App::eat(Food f) {
  show(Screen::Home);
  food_ = f;
  switch (pets_[cur_].feed(f)) {
    case FeedResult::Ate: play(Anim::Eat, 2200); sound(Sfx::Munch); toast("YUM YUM!"); wantSave_ = true; break;
    case FeedResult::TooFull: play(Anim::Refuse, 1100); sound(Sfx::Nope); toast("I'M FULL!"); break;
    case FeedResult::Dislikes: play(Anim::Refuse, 1100); sound(Sfx::Nope); toast("YUCK!"); break;
    case FeedResult::NotNow: break;
  }
}

// --- Time --------------------------------------------------------------------

void App::spark(Spark k, float x, float y) {
  Particle& p = sparks_[nextSpark_];
  nextSpark_ = (nextSpark_ + 1) % int(sizeof sparks_ / sizeof *sparks_);
  float spread = k == Spark::Star ? 130 : 26;
  p = {x + rnd(-14, 14), y + rnd(-8, 8), rnd(-spread, spread), rnd(-90, -45), 1, rnd(9, 16), k};
}

void App::events(int i, uint32_t ev) {
  if (ev & (kEvHatched | kEvGrew)) { pending_[i] = ev; wantSave_ = true; }
  if (i != cur_ || screen_ != Screen::Home) return;
  if (ev & kEvPooped) { sound(Sfx::Toot); toast("OOPS!"); }
  if (ev & kEvSick) { sound(Sfx::Sad); toast("I FEEL SICK"); }
  if (ev & kEvFellAsleep) { sound(Sfx::Lullaby); toast("SO SLEEPY..."); }
  if (ev & kEvWoke) { sound(Sfx::Morning); toast("GOOD MORNING!"); }
}

void App::celebrate() {
  hatched_ = pending_[cur_] & kEvHatched;
  pending_[cur_] = 0;
  sound(hatched_ ? Sfx::Hatch : Sfx::Grow);
  play(Anim::Celebrate, 4500);
  toastMs_ = 0;
}

void App::spawn(Star& s, bool anywhere) {
  s = {rnd(105, 361), anywhere ? rnd(150, 330) : rnd(350, 400), rnd(55, 95) + popped_ * 2.0f, true};
}

void App::startGame() {
  popped_ = 0;
  for (Particle& p : sparks_) p.life = 0;
  for (Star& s : stars_) spawn(s, true);
  sound(Sfx::Start);
  show(Screen::Game);
}

void App::update(uint32_t ms, uint32_t gameMs) {
  float dt = ms / 1000.0f;
  t_ = std::fmod(t_ + dt, 3600.0f);
  screenMs_ += ms;
  downMs_ += ms;
  sinceSave_ += ms;
  toastMs_ = std::max(0.0f, toastMs_ - ms);
  loveMs_ = std::max(0.0f, loveMs_ - ms);
  rubWait_ = std::max(0.0f, rubWait_ - ms);
  if (anim_ != Anim::None && (animMs_ -= ms) <= 0) anim_ = Anim::None;

  gameMs_ += gameMs;
  for (; gameMs_ >= 1000; gameMs_ -= 1000)
    if (chosen_ >= 0)  // the pet nobody picked waits, so it can't go hungry unseen
      if (uint32_t ev = pets_[chosen_].tick()) events(chosen_, ev);

  if (screen_ == Screen::Home && pending_[cur_] && anim_ == Anim::None) celebrate();

  for (Particle& p : sparks_)
    if (p.life > 0) { p.x += p.vx * dt; p.y += p.vy * dt; p.life -= dt * 0.9f; }

  if (anim_ == Anim::Wash && rnd(0, 1) < dt * 14) spark(Spark::Bubble, kPetX + rnd(-70, 70), rnd(200, 330));
  if (anim_ == Anim::Celebrate && rnd(0, 1) < dt * 9) spark(Spark::Star, kPetX + rnd(-90, 90), rnd(180, 320));

  if (screen_ == Screen::Home && down_ && !moved_ && y0_ < 135 && y0_ > 88 && x0_ > 150 && x0_ < 316) {
    if ((holdMs_ += ms) > kHoldMs) show(Screen::Reset);  // hold the name to start over
  } else if (screen_ == Screen::Reset) {
    // Must lift the finger first, then hold YES, so it can't happen by accident.
    if (!down_) { armed_ = true; holdMs_ = 0; }
    else if (armed_ && held(kYes.x, kYes.y, 58) && (holdMs_ += ms) > kHoldMs) {
      pets_[cur_].reset(cur_ ? Species::Panda : Species::Dino, uint32_t(rnd(1, 1e7f)));
      pending_[cur_] = 0;
      chosen_ = -1;
      goHome();  // choose again
    }
  } else {
    holdMs_ = 0;
  }

  // Holding a clock arrow keeps it moving.
  if (screen_ == Screen::Settings && page_ == 0 && down_ && !moved_ && slider_ < 0 && downMs_ > 450) {
    if ((repeatMs_ += ms) >= 90 && adjustClock()) { repeatMs_ = 0; repeated_ = true; }
  }

  if (screen_ == Screen::Game) {
    for (Star& s : stars_) {
      if (s.on) s.y -= s.speed * dt;
      if (!s.on || s.y < 60) spawn(s, false);
    }
    if (screenMs_ >= kGameMs) {
      pets_[cur_].finishGame(popped_);
      wantSave_ = true;
      sound(Sfx::Finish);
      show(Screen::Result);
    }
  } else if (screen_ == Screen::Result && screenMs_ > 3200) {
    show(Screen::Home);
    play(Anim::Jump, 1500);
    chirp();
  }
}

// --- Drawing -----------------------------------------------------------------

Pose App::pose(int i) const {
  const PetState& s = pets_[i].state();
  Pose p;
  p.t = t_ + i * 1.3f;
  p.mood = s.asleep ? Mood::Asleep
           : s.sick ? Mood::Sick
           : (s.full < kNeedLow || s.happy < kNeedLow || s.clean < kNeedLow || s.energy < kNeedLow) ? Mood::Sad
           : s.happy < 55 ? Mood::Okay : Mood::Happy;
  if (i != cur_ || screen_ == Screen::Select) return p;
  if (screen_ == Screen::Game || screen_ == Screen::Result) {
    p.mood = Mood::Happy;
    p.hop = std::fabs(std::sin(t_ * 6)) * (screen_ == Screen::Result ? 22 : 7);
    return p;
  }
  float k = 1 - animMs_ / animLen_;
  switch (anim_) {
    case Anim::Eat:
      p.mood = Mood::Happy;
      p.mouth = k < 0.25f ? k * 4 : std::fabs(std::sin(k * 22));
      break;
    case Anim::Refuse: p.shake = std::sin(k * 25) * (1 - k); break;
    case Anim::Wash: case Anim::Medicine: p.mood = Mood::Love; break;
    case Anim::Jump: case Anim::Celebrate:
      p.mood = Mood::Love;
      p.hop = std::fabs(std::sin(t_ * 6)) * 20;
      break;
    default: if (loveMs_ > 0) p.mood = Mood::Love;
  }
  return p;
}

void App::render(Canvas& c) const {
  switch (screen_) {
    case Screen::Select: drawSelect(c); break;
    case Screen::Home: drawHome(c); break;
    case Screen::Menu: drawMenu(c); break;
    case Screen::Game: drawGame(c); break;
    case Screen::Result: drawResult(c); break;
    case Screen::Reset: drawReset(c); break;
    case Screen::Settings: drawSettings(c); break;
  }
}

void App::drawSelect(Canvas& c) const {
  c.rows(0, kScreen, rgb(0x2A2157), rgb(0x5B3F8C));
  for (int i = 0; i < 16; i++)
    c.circle(30 + (i * 151) % 410, 30 + (i * 97) % 410, 1.5f + std::sin(t_ * 1.4f + i) * 0.8f, rgb(0xCDBFFF));
  c.text("WHO WANTS", kMid, 54, 21, kWhite);
  c.text("TO PLAY?", kMid, 88, 21, kGold);
  for (int i = 0; i < 2; i++) {
    float x = i ? 340 : 126;
    bool down = down_ && !moved_ && (x0_ > kMid) == (i == 1) && y0_ > 110 && y0_ < 362;
    float r = down ? 92 : 97;
    c.circle(x, 235, r + 6, i ? rgb(0xFF9DC0) : rgb(0x8EDB6B));
    c.circle(x, 235, r, i ? rgb(0xE9F8DC) : rgb(0xBDE9F7));
    const Pet& p = pets_[i];
    float h = petHeight(p.state());
    drawPet(c, p.state(), p.hatchProgress(), x - (p.state().species == Species::Dino && !p.isEgg() ? 6 : 0),
            306, std::min(0.68f, 138 / h), pose(i));
    c.text(p.title(), i ? 330 : 136, 352, 13, kWhite, 1.15f);
    if (p.needsHelp()) {
      float b = std::fabs(std::sin(t_ * 3)) * 5;
      c.circle(x + (i ? 58 : -58), 158 - b, 19, rgb(0xFF4D6A));
      c.text("!", x + (i ? 58 : -58), 149 - b, 18, kWhite, 1.4f);
    }
  }
  const Pt k = kSpeaker, g = kGear;
  c.circle(k.x, k.y, held(k.x, k.y, 36) ? 25 : 28, muted() ? rgb(0x6B5A94) : rgb(0xFF7FA3));
  speakerIcon(c, k, muted());
  gearButton(c, g, held(g.x, g.y, 36) ? 25 : 28);
  if (clock_ >= 0) {
    char t[12];
    clockText(t);
    c.text(t, kMid, 25, 14, rgb(0xCDBFFF), 1.1f);
  }
}

void App::drawSettings(Canvas& c) const {
  c.rows(0, kScreen, rgb(0x20465E), rgb(0x2B2F5E));
  c.text("SETTINGS", kMid, 46, 21, kWhite);
  if (page_ == 0) drawSettingsMain(c);
  else drawSettingsMore(c);

  // Which page this is, and the way to the other one
  for (int i = 0; i < kPages; i++) c.circle(kMid + (i * 2 - 1) * 9, 453, 4.5f, i == page_ ? kWhite : rgb(0x66719C));
  Pt p = page_ ? kPrevPage : kNextPage;
  float d = page_ ? -1 : 1;
  c.circle(p.x, p.y, held(p.x, p.y, 40) ? 20 : 23, rgb(0x4A5590));
  c.capsule({p.x - 4 * d, p.y - 9}, {p.x + 5 * d, p.y}, 3.4f, 3.4f, kWhite);
  c.capsule({p.x - 4 * d, p.y + 9}, {p.x + 5 * d, p.y}, 3.4f, 3.4f, kWhite);

  c.circle(kDone.x, kDone.y, held(kDone.x, kDone.y, 42) ? 26 : 30, rgb(0x57B65A));
  c.capsule({kDone.x - 12, kDone.y + 1}, {kDone.x - 3, kDone.y + 10}, 3.8f, 3.8f, kWhite);
  c.capsule({kDone.x - 3, kDone.y + 10}, {kDone.x + 13, kDone.y - 9}, 3.8f, 3.8f, kWhite);
}

void App::drawSettingsMore(Canvas& c) const {
  c.text("SCREEN OFF AFTER", kMid, 108, 14, rgb(0xC9D6F5), 1.1f);
  for (int i = 0; i < kOffChoices; i++) {
    Pt p = offAt(i);
    bool on = i == offChoice_;
    float rad = held(p.x, p.y, 40) ? 31 : 35;
    if (on) c.circle(p.x, p.y, rad + 4, kWhite);
    c.circle(p.x, p.y, rad, on ? rgb(0xF2B632) : rgb(0x17233F));
    char n[4];
    std::snprintf(n, sizeof n, "%d", kOffSeconds[i]);
    c.text(n, p.x, p.y - 11, 22, on ? kWhite : rgb(0x9FB0DA), 1.1f);
  }
  c.text("SECONDS", kMid, 232, 13, rgb(0xC9D6F5), 1.1f);
  if (chosen_ >= 0) {
    float in = down_ && !moved_ && onStartOver(x0_, y0_) ? 3 : 0;
    c.rrect(kOverX + in, kOverY + in, kOverW - 2 * in, kOverH - 2 * in, 25, rgb(0xD9536B));
    c.text("START OVER", kMid, kOverY + 17, 16, kWhite, 1.1f);
  }
}

void App::drawSettingsMain(Canvas& c) const {
  const Color fill[2] = {rgb(0xFF7FA3), kGold};
  for (int i = 0; i < 2; i++) {
    float y = kBarY[i], x = kBarL + (kBarR - kBarL) * (i ? brightness_ : volume_) / 10;
    if (i) drawIcon(c, Icon::Wake, 94, y, 0.95f, kWhite);
    else speakerIcon(c, {92, y}, muted());
    c.capsule({kBarL, y}, {kBarR, y}, 8, 8, rgb(0x17233F));
    c.capsule({kBarL, y}, {x, y}, 8, 8, !i && muted() ? rgb(0x7B7F9E) : fill[i]);
    c.circle(x, y, slider_ == i ? 21 : 18, kWhite);
  }

  for (int i = 0; i < 4; i++) {
    Pt p = kArrows[i].at;
    c.circle(p.x, p.y, held(p.x, p.y, 33) ? 21 : 24, rgb(0x4FA8C9));
    chevron(c, p, kArrows[i].step > 0, kWhite);
  }
  char h[4] = "--", m[4] = "--";
  if (clock_ >= 0) {
    std::snprintf(h, sizeof h, "%d", (clock_ / 60 + 11) % 12 + 1);
    std::snprintf(m, sizeof m, "%02d", clock_ % 60);
  }
  c.text(h, 143, 277, 30, kWhite);
  c.text(":", 188, 277, 30, kWhite);
  c.text(m, 233, 277, 30, kWhite);
  c.circle(kAmPm.x, kAmPm.y, held(kAmPm.x, kAmPm.y, 40) ? 29 : 33, clock_ >= 720 ? rgb(0x7E78D8) : rgb(0xF2B632));
  c.text(clock_ < 0 ? "--" : clock_ < 720 ? "AM" : "PM", kAmPm.x, kAmPm.y - 9, 18, kWhite, 1.1f);
}

void App::drawHud(Canvas& c) const {
  const PetState& s = active().state();
  // Four needs along the top: the circle drains as the need runs low.
  const Pt at[4] = {{99, 113}, {183, 60}, {283, 60}, {367, 113}};
  const float val[4] = {s.full, s.happy, s.energy, s.clean};
  const Color col[4] = {kBtnCol[kFeed], rgb(0xFF6F9A), rgb(0xF2B632), kBtnCol[kWash]};
  const Icon ic[4] = {Icon::Feed, Icon::Heart, Icon::Energy, Icon::Bubbles};
  for (int i = 0; i < 4; i++) {
    bool low = val[i] < kNeedLow;
    float r = 27 + (low ? std::sin(t_ * 7) * 2.5f : 0);
    c.circle(at[i].x, at[i].y, r + 4, low ? rgb(0xFF4D4D) : kWhite);
    c.circle(at[i].x, at[i].y, r, rgb(0x5A5570));
    c.clipRows(at[i].y + r - 2 * r * val[i] / 100, 1e4f);
    c.circle(at[i].x, at[i].y, r, col[i]);
    c.unclip();
    drawIcon(c, ic[i], at[i].x, at[i].y, 0.82f, kWhite);
  }
  const bool hint[kButtons] = {s.full < kNeedLow, s.happy < kNeedLow && !s.sick, s.poops || s.clean < kNeedLow,
                               s.energy < kNeedLow, s.sick != 0};
  for (int i = 0; i < kButtons; i++) {
    bool faded = s.asleep && i != kSleep;
    float r = kBtnR - (held(kBtn[i].x, kBtn[i].y, kBtnR + 6) ? 4 : 0);
    if (hint[i] && !s.asleep) r += std::fabs(std::sin(t_ * 4)) * 4;
    c.circle(kBtn[i].x, kBtn[i].y, r + 4, kWhite, faded ? 0.35f : 1);
    c.circle(kBtn[i].x, kBtn[i].y, r, faded ? rgb(0x4A4A70) : kBtnCol[i]);
    const Icon icons[kButtons] = {Icon::Feed, Icon::Play, Icon::Wash, s.asleep ? Icon::Wake : Icon::Sleep, Icon::Medicine};
    drawIcon(c, icons[i], kBtn[i].x, kBtn[i].y, 1.05f, faded ? rgb(0x9A9AC0) : kWhite);
  }
}

void App::drawSparks(Canvas& c) const {
  for (const Particle& p : sparks_) {
    if (p.life <= 0) continue;
    float a = std::min(1.0f, p.life * 2);
    if (p.kind == Spark::Heart) drawHeart(c, p.x, p.y, p.size, rgb(0xFF5C8A), a);
    else if (p.kind == Spark::Star) drawStar(c, p.x, p.y, p.size * p.life, kGold, p.x);
    else {
      c.circle(p.x, p.y, p.size, rgb(0xD8F3FF), a * 0.75f);
      c.circle(p.x - p.size * 0.3f, p.y - p.size * 0.3f, p.size * 0.28f, kWhite, a);
    }
  }
}

void App::drawHome(Canvas& c) const {
  const Pet& p = active();
  const PetState& s = p.state();
  if (anim_ == Anim::Celebrate) return drawCelebrate(c);
  drawScene(c, s.species, s.asleep, t_);

  const Pt poo[3] = {{148, 345}, {330, 349}, {182, 354}};
  float off = anim_ == Anim::Wash ? 1 : 0;
  for (int i = 0; i < s.poops && !off; i++) drawPoop(c, poo[i].x, poo[i].y, 0.75f, t_ + i);

  drawPet(c, s, p.hatchProgress(), kPetX, kPetY, p.isEgg() ? 1.15f : kPetScale, pose(cur_));

  if (s.clean < kNeedLow && !p.isEgg())  // mud splats
    for (int i = 0; i < 4; i++)
      c.ellipse(kPetX - 34 + i * 23, 282 + (i * 17) % 32, 8, 6, rgb(0x8A6242), i * 40.0f, 0.75f);

  if (anim_ == Anim::Eat) {
    float k = 1 - animMs_ / animLen_, size = k < 0.25f ? 1 : std::max(0.0f, 1 - (k - 0.25f) / 0.65f);
    float my = kPetY + petMouthY(s) * kPetScale + 26;
    if (size > 0.08f) drawFood(c, food_, kPetX, my + (k < 0.25f ? (0.25f - k) * 240 : 0), 0.7f * size);
  }
  if (anim_ == Anim::Medicine) {
    float y = 200 + std::sin(t_ * 8) * 6;
    c.capsule({300, y}, {332, y - 22}, 13, 13, rgb(0xFF6F80));
    c.capsule({316, y - 11}, {332, y - 22}, 13, 13, kWhite);
  }
  if (s.asleep)
    for (int i = 0; i < 3; i++) {
      float k = std::fmod(t_ * 0.35f + i / 3.0f, 1.0f);
      c.text("Z", 292 + k * 34 + std::sin(k * 9) * 5, 205 - k * 70, 12 + k * 14, mix(kWhite, rgb(0x8D93D6), k));
    }
  drawSparks(c);

  float gr = held(kHomeGear.x, kHomeGear.y, 40) ? 22 : 25;
  c.circle(kHomeGear.x, kHomeGear.y, gr + 3, kWhite);
  gearButton(c, kHomeGear, gr);

  if (p.isEgg()) {
    label(c, p.title(), 74, 18);
    label(c, "RUB THE EGG", 378, 17);
    c.text("TO KEEP IT WARM", kMid, 418, 12, kWhite, 1.15f);
  } else {
    drawHud(c);
    if (clock_ >= 0) {
      char t[12];
      clockText(t);
      c.text(t, kMid, 14, 11, s.asleep ? kWhite : kInk, 1.2f);
    }
    label(c, toastMs_ > 0 ? toast_ : p.title(), 105, 15);
  }
}

void App::drawMenu(Canvas& c) const {
  const PetState& s = active().state();
  bool dino = s.species == Species::Dino;
  c.rows(0, kScreen, dino ? rgb(0x2F6F63) : rgb(0x7A4E7E), dino ? rgb(0x1E4450) : rgb(0x47345F));
  c.text("YUMMY TIME!", kMid, 74, 22, kWhite);
  Food a, b;
  menuFoods(active(), a, b);
  for (int i = 0; i < 2; i++) {
    Pt at = i ? kMenuB : kMenuA;
    float r = kMenuR - (held(at.x, at.y, kMenuR + 8) ? 5 : 0);
    c.circle(at.x, at.y, r + 5, kGold);
    c.circle(at.x, at.y, r, rgb(0xFFF8E6));
    drawFood(c, i ? b : a, at.x, at.y, 1.3f);
    // A growing dinosaur shows what it has eaten so far: this picks its kind.
    if (dino && s.stage == Stage::Baby) {
      int n = std::min<int>(i ? s.meatMeals : s.leafMeals, 5);
      for (int k = 0; k < n; k++) c.circle(at.x + (k - (n - 1) / 2.0f) * 20, 336, 7, i ? rgb(0xFF8A6B) : rgb(0x86D873));
    }
  }
  backButton(c);
}

void App::drawGame(Canvas& c) const {
  const Pet& p = active();
  drawScene(c, p.state().species, true, t_);
  drawPet(c, p.state(), 1, kPetX, 438, 0.6f, pose(cur_));
  for (const Star& s : stars_)
    if (s.on) {
      c.circle(s.x, s.y, 38, kGold, 0.18f);
      drawStar(c, s.x, s.y, 34, kGold, std::sin(t_ * 2 + s.speed) * 15);
      c.circle(s.x - 7, s.y - 1, 3, kInk);
      c.circle(s.x + 7, s.y - 1, 3, kInk);
      c.curve({s.x - 5, s.y + 6}, {s.x, s.y + 11}, {s.x + 5, s.y + 6}, 2.5f, kInk);
    }
  drawSparks(c);
  float left = std::max(0.0f, 1 - screenMs_ / kGameMs);
  c.rrect(143, 38, 180, 16, 8, rgb(0x4A4A70));
  if (left > 0.05f) c.rrect(145, 40, 176 * left, 12, 6, left < 0.25f ? rgb(0xFF6F6F) : rgb(0x86D873));
  char n[12];
  std::snprintf(n, sizeof n, "%d", popped_);
  c.text(n, kMid, 68, 30, kWhite);
  if (screenMs_ < 1800) label(c, "TAP THE STARS!", 210, 20);
}

void App::drawResult(Canvas& c) const {
  const Pet& p = active();
  drawScene(c, p.state().species, true, t_);
  drawPet(c, p.state(), 1, kPetX, 400, 0.85f, pose(cur_));
  char n[24];
  std::snprintf(n, sizeof n, popped_ == 1 ? "%d STAR!" : "%d STARS!", popped_);
  c.text(n, kMid, 84, 32, kGold);
  c.text(popped_ ? "GREAT JOB!" : "GOOD TRY!", kMid, 138, 18, kWhite);
}

void App::drawReset(Canvas& c) const {
  c.rows(0, kScreen, rgb(0x3A2A4F), rgb(0x251C38));
  c.text("START OVER?", kMid, 96, 24, kWhite);
  c.text("THIS SAYS GOODBYE TO", kMid, 158, 13, rgb(0xD8CCEE));
  c.text(active().title(), kMid, 188, 18, kGold);
  c.circle(kYes.x, kYes.y, 58, rgb(0x8A3B4E));
  float k = std::min(1.0f, holdMs_ / kHoldMs);
  c.clipRows(kYes.y + 58 - 116 * k, 1e4f);
  c.circle(kYes.x, kYes.y, 58, rgb(0xFF5C6F));
  c.unclip();
  c.text("HOLD", kYes.x, kYes.y - 24, 15, kWhite);
  c.text("YES", kYes.x, kYes.y + 4, 22, kWhite);
  c.circle(kNo.x, kNo.y, 58, rgb(0x57B65A));
  c.text("NO", kNo.x, kNo.y - 13, 26, kWhite);
}

void App::drawCelebrate(Canvas& c) const {
  const Pet& p = active();
  c.rows(0, kScreen, rgb(0xFF8FB1), rgb(0xFFC46B));
  for (int i = 0; i < 10; i++) {  // spinning sun rays
    float a = t_ * 0.35f + i * 0.628f, b = a + 0.3f;
    c.tri({kMid, 250}, {kMid + std::cos(a) * 380, 250 + std::sin(a) * 380},
          {kMid + std::cos(b) * 380, 250 + std::sin(b) * 380}, rgb(0xFFE9A8), 0.55f);
  }
  drawPet(c, p.state(), 1, kPetX, 372, 0.95f, pose(cur_));
  drawSparks(c);
  c.text(hatched_ ? "HELLO," : "WOW! I'M A", kMid, 58, 19, kInk, 1.1f);
  label(c, p.title(), 96, 21);
  float since = animLen_ - animMs_;
  if (since < 350) c.rows(0, kScreen, kWhite, kWhite);  // flash
}
