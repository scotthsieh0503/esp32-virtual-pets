// Game rule tests. Run with: make test
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>

#include "app.h"
#include "tuning.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)

static uint32_t run(Pet& p, uint32_t sec) {
  uint32_t ev = 0;
  while (sec--) ev |= p.tick();
  return ev;
}

static Pet hatchling() {
  Pet p;
  p.reset(Species::Dino, 7);
  run(p, tuning::kEggSeconds);
  return p;
}

// Feeds the menu in order, leaving time to get hungry, until the pet grows.
static void raise(Pet& p, std::vector<Food> menu) {
  for (Food f : menu) {
    run(p, 10 * 60);
    CHECK(p.feed(f) == FeedResult::Ate);
    p.wash();
  }
  run(p, 60);
}

static void eggHatches() {
  Pet p;
  p.reset(Species::Dino, 7);
  CHECK(p.isEgg());
  CHECK(p.feed(Food::Meat) == FeedResult::NotNow);
  CHECK(!(run(p, tuning::kEggSeconds - 1) & kEvHatched));
  CHECK(run(p, 1) & kEvHatched);
  CHECK(p.state().stage == Stage::Baby && p.state().diet == Diet::Undecided);

  Pet warm;
  warm.reset(Species::Dino, 7);
  for (int i = 0; i < 20; i++) warm.warmEgg();
  CHECK(run(warm, tuning::kEggSeconds - 20 * tuning::kEggWarmBonus) & kEvHatched);
}

static void pandaIsBornABaby() {
  Pet p;
  p.reset(Species::Panda, 7);
  CHECK(p.state().stage == Stage::Baby);
  CHECK(p.feed(Food::Meat) == FeedResult::Dislikes);
  CHECK(p.feed(Food::Bamboo) == FeedResult::Ate);
  raise(p, {Food::Bamboo, Food::Apple, Food::Bamboo});
  CHECK(p.state().stage == Stage::Young && p.state().diet == Diet::Undecided);
}

static void foodDecidesDinosaur() {
  const Food M = Food::Meat, L = Food::Leaf;
  Pet meat = hatchling();
  raise(meat, {M, L, M, M});
  CHECK(meat.state().stage == Stage::Young && meat.state().diet == Diet::Carnivore);
  CHECK(meat.feed(L) == FeedResult::Dislikes);

  Pet leaf = hatchling();
  raise(leaf, {L, M, L, L});
  CHECK(leaf.state().diet == Diet::Herbivore);
  CHECK(leaf.feed(M) == FeedResult::Dislikes);

  Pet tie = hatchling();  // a tie goes to the last thing eaten
  raise(tie, {L, M, M, L});
  CHECK(tie.state().diet == Diet::Herbivore);
}

static void babyWaitsForMeals() {
  Pet p = hatchling();
  run(p, 5 * tuning::kBabySeconds);
  CHECK(p.state().stage == Stage::Baby);
}

static void needsAndCare() {
  Pet p = hatchling();
  while (p.feed(Food::Leaf) == FeedResult::Ate) {}
  CHECK(p.feed(Food::Leaf) == FeedResult::TooFull);
  CHECK(run(p, tuning::kPoopMax) & kEvPooped);
  CHECK(p.needsHelp());
  p.wash();
  CHECK(p.state().poops == 0 && p.state().clean == 100);

  // Totally ignored for a week: sick and sad, but always recoverable.
  uint32_t ev = run(p, 7 * 24 * 3600);
  CHECK(ev & kEvSick);
  CHECK(!p.canPlay());
  p.setAsleep(false);
  CHECK(p.giveMedicine() && !p.giveMedicine());
  CHECK(p.feed(Food::Leaf) == FeedResult::Ate);
}

static void sleeping() {
  Pet p = hatchling();
  p.finishGame(3);
  p.setAsleep(true);
  CHECK(p.feed(Food::Leaf) == FeedResult::NotNow && !p.canPlay());
  CHECK(run(p, uint32_t(tuning::kSleepFillIn) + 1) & kEvWoke);
  CHECK(!p.state().asleep);
}

static void savingWorks() {
  App a, b;
  a.begin(5);
  b.begin(99);
  a.update(33, 700 * 1000);
  uint8_t d[App::kSaveSize];
  a.save(d);
  CHECK(b.load(d, sizeof d));
  CHECK(b.pet(0).state().ageSec == a.pet(0).state().ageSec);
  CHECK(b.pet(1).state().full == a.pet(1).state().full);
  d[20] ^= 1;
  CHECK(!b.load(d, sizeof d));
  CHECK(!b.load(d, 3));

  PetState bad = a.pet(0).state();
  bad.full = NAN;
  bad.stage = Stage(200);
  b.pet(0).restore(bad);
  CHECK(b.pet(0).state().full == 50 && b.pet(0).state().stage == Stage::Baby);
}

static void tapAt(App& a, float x, float y) {
  a.touch(true, x, y);
  a.update(33, 0);
  a.touch(false, x, y);
}

static int heard(App& a, Sfx want) {
  int n = 0;
  for (Sfx s; a.nextSound(s);) n += s == want;
  return n;
}

// Saves from before sound existed must keep the kids' pets.
static void oldSavesStillLoad() {
  App a, b;
  a.begin(5);
  b.begin(99);
  a.update(33, 700 * 1000);
  uint8_t d[App::kSaveSize];
  a.save(d);
  const size_t old = sizeof d - 4;
  uint32_t one = 1, h = 2166136261u;
  std::memcpy(d + 4, &one, 4);
  for (size_t i = 0; i < old - 4; i++) h = (h ^ d[i]) * 16777619u;
  std::memcpy(d + old - 4, &h, 4);
  CHECK(b.load(d, old));
  CHECK(b.pet(1).state().ageSec == 700 && !b.muted());
}

static void soundsFollowTheGame() {
  App a;
  a.begin(5);
  a.update(33, 700 * 1000);
  tapAt(a, 126, 235);
  CHECK(heard(a, Sfx::Hatch) == 1);
  for (int i = 0; i < 200; i++) a.update(33, 0);
  tapAt(a, 84, 334);
  CHECK(heard(a, Sfx::Tick) == 1);
  tapAt(a, 138, 236);
  CHECK(heard(a, Sfx::Munch) == 1);

  a.goHome();
  tapAt(a, 233, 408);  // mute
  CHECK(a.muted());
  tapAt(a, 340, 235);
  Sfx s;
  CHECK(!a.nextSound(s));
  uint8_t d[App::kSaveSize];
  a.save(d);
  App b;
  b.begin(1);
  CHECK(b.load(d, sizeof d) && b.muted());
}

static void everySoundPlaysAndEnds() {
  for (int i = 0; i < int(Sfx::Count); i++) {
    Synth y;
    y.play(Sfx(i));
    int peak = 0, samples = 0;
    int16_t buf[160];
    while (y.active() && samples < Synth::kRate * 5) {
      y.fill(buf, 160);
      for (int16_t v : buf) peak = std::max(peak, std::abs(int(v)));
      samples += 160;
    }
    CHECK(!y.active());
    CHECK(peak > 4000 && peak < 32000);
  }
  Synth y;  // far more at once than there are voices or queue slots
  for (int i = 0; i < 50; i++) y.play(Sfx::Hatch);
  int16_t buf[160];
  for (int i = 0; i < 500; i++) y.fill(buf, 160);
  CHECK(!y.active());
}

static void startOverNeedsTwoHolds() {
  App a;
  a.begin(5);
  a.update(33, 700 * 1000);
  auto hold = [&](float x, float y, int ms) {
    a.touch(true, x, y);
    for (; ms > 0; ms -= 33) a.update(33, 0);
    a.touch(false, x, y);
    a.update(33, 0);
  };
  hold(126, 235, 60);     // open the dinosaur
  for (int i = 0; i < 200; i++) a.update(33, 0);  // hatching party
  hold(233, 110, 1700);   // hold the name
  hold(140, 310, 500);    // YES, but let go too early
  CHECK(!a.pet(0).isEgg());
  hold(140, 310, 1700);
  CHECK(a.pet(0).isEgg());
  CHECK(a.pet(1).state().ageSec == 700);  // the panda is untouched
}

// The board draws in strips; that must match drawing the screen in one go.
static void stripsMatchFullFrame() {
  App a;
  a.begin(5);
  a.update(33, 700 * 1000);
  const float taps[][2] = {{126, 235}, {84, 334}, {138, 236}, {233, 414}, {432, 233}, {148, 392}};
  std::vector<uint16_t> full(kScreen * kScreen), strips(kScreen * kScreen);
  auto compare = [&] {
    Canvas c(full.data(), 0, kScreen);
    a.render(c);
    for (int y = 0; y < kScreen; y += 58) {
      Canvas s(strips.data() + y * kScreen, y, y + 58 < kScreen ? y + 58 : kScreen);
      a.render(s);
    }
    CHECK(full == strips);
  };
  compare();
  for (auto& t : taps) {
    a.touch(true, t[0], t[1]);
    a.update(33, 33);
    a.touch(false, 0, 0);
    a.update(400, 400);
    compare();
    for (int i = 0; i < 160; i++) a.update(33, 33);
    compare();
  }
}

int main() {
  eggHatches();
  pandaIsBornABaby();
  foodDecidesDinosaur();
  babyWaitsForMeals();
  needsAndCare();
  sleeping();
  savingWorks();
  oldSavesStillLoad();
  soundsFollowTheGame();
  everySoundPlaysAndEnds();
  startOverNeedsTwoHolds();
  stripsMatchFullFrame();
  std::printf(failures ? "%d check(s) FAILED\n" : "all tests passed\n", failures);
  return failures != 0;
}
