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

static void tapAt(App& a, float x, float y) {
  a.touch(true, x, y);
  a.update(33, 0);
  a.touch(false, x, y);
}

static void savingWorks() {
  App a, b;
  a.begin(5);
  b.begin(99);
  tapAt(a, 126, 235);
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

static void swipe(App& a, int dir) {
  a.touch(true, 233 - dir * 60, 250);
  a.update(33, 0);
  a.touch(true, 233 + dir * 60, 255);
  a.touch(false, 0, 0);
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
  tapAt(a, 340, 235);
  a.update(33, 700 * 1000);
  uint8_t d[App::kSaveSize];
  a.save(d);
  const size_t old = sizeof d - 4;
  uint32_t one = 1, h = 2166136261u;
  std::memcpy(d + 4, &one, 4);
  for (size_t i = 0; i < old - 4; i++) h = (h ^ d[i]) * 16777619u;
  std::memcpy(d + old - 4, &h, 4);
  CHECK(b.load(d, old));
  CHECK(b.pet(1).state().ageSec == 700 && !b.muted() && b.chosen() == -1);
}

static void soundsFollowTheGame() {
  App a;
  a.begin(5);
  tapAt(a, 126, 235);
  a.update(33, 700 * 1000);
  CHECK(heard(a, Sfx::Hatch) == 1);
  for (int i = 0; i < 200; i++) a.update(33, 0);
  tapAt(a, 84, 334);
  CHECK(heard(a, Sfx::Tick) == 1);
  tapAt(a, 138, 236);
  CHECK(heard(a, Sfx::Munch) == 1);

  tapAt(a, 431, 233);  // settings
  heard(a, Sfx::Tick);
  tapAt(a, 92, 118);   // speaker icon: mute
  CHECK(a.muted());
  tapAt(a, 233, 410);
  Sfx s;
  CHECK(!a.nextSound(s));
  uint8_t d[App::kSaveSize];
  a.save(d);
  App b;
  b.begin(1);
  CHECK(b.load(d, sizeof d) && b.muted());
}

static void settingsWork() {
  App a;
  a.begin(5);
  CHECK(a.volume() == 7 && a.brightness() == 8);
  tapAt(a, 270, 408);  // gear
  tapAt(a, 388, 118);
  CHECK(a.volume() == 10);
  a.touch(true, 300, 180);  // drag brightness all the way down
  a.touch(true, 0, 180);
  a.touch(false, 0, 180);
  CHECK(a.brightness() == 1 && a.volume() == 10);
  a.touch(true, 300, 118);
  a.touch(true, 0, 118);
  a.touch(false, 0, 118);
  CHECK(a.volume() == 0 && a.muted());

  int m = 0;
  CHECK(!a.takeClockChange(m));
  a.setClock(23 * 60 + 59);
  tapAt(a, 233, 246);  // minute up wraps within the hour
  CHECK(a.takeClockChange(m) && m == 23 * 60);
  tapAt(a, 143, 246);  // hour up wraps to midnight
  CHECK(a.takeClockChange(m) && m == 0);
  tapAt(a, 143, 338);
  CHECK(a.takeClockChange(m) && m == 23 * 60);
  tapAt(a, 334, 292);
  CHECK(a.takeClockChange(m) && m == 11 * 60);
  a.setClock(-1);
  tapAt(a, 143, 246);  // setting an unknown time starts from noon
  CHECK(a.takeClockChange(m) && m == 13 * 60);

  a.setClock(600);
  a.touch(true, 233, 246);  // hold to repeat
  for (int i = 0; i < 40; i++) a.update(33, 0);
  a.takeClockChange(m);
  int before = m;
  a.touch(false, 233, 246);
  CHECK(before > 605 && !a.takeClockChange(m));

  uint8_t d[App::kSaveSize];
  a.save(d);
  App b;
  b.begin(1);
  CHECK(b.load(d, sizeof d) && b.brightness() == 1 && b.volume() == 0);
  tapAt(b, 196, 408);  // speaker button brings sound back even from zero
  CHECK(!b.muted() && b.volume() > 0);
}

static void chosenPetStays() {
  App a;
  a.begin(5);
  tapAt(a, 340, 235);
  CHECK(a.current() == 1);
  tapAt(a, 34, 233);  // where the arrows used to be
  CHECK(a.current() == 1);
  tapAt(a, 431, 233);  // now the settings gear
  tapAt(a, 388, 118);
  CHECK(a.volume() == 10);
  heard(a, Sfx::Tick);
  tapAt(a, 233, 410);  // done: back with the panda, not the pet chooser
  heard(a, Sfx::Tick);
  tapAt(a, 84, 334);
  tapAt(a, 138, 236);
  CHECK(a.current() == 1 && heard(a, Sfx::Munch) == 1);
}

static void startOverFromSettings() {
  App a;
  a.begin(5);
  tapAt(a, 270, 408);  // no pet yet: nothing to start over
  swipe(a, -1);
  tapAt(a, 233, 310);
  tapAt(a, 233, 410);
  tapAt(a, 340, 235);
  CHECK(a.chosen() == 1);
  a.update(33, 700 * 1000);

  tapAt(a, 431, 233);
  swipe(a, -1);
  tapAt(a, 233, 310);  // START OVER
  tapAt(a, 326, 310);  // NO
  CHECK(a.chosen() == 1 && a.pet(1).state().ageSec == 700);

  tapAt(a, 431, 233);
  swipe(a, -1);
  tapAt(a, 233, 310);
  a.update(33, 0);
  a.touch(true, 140, 310);  // hold YES
  for (int i = 0; i < 52; i++) a.update(33, 0);
  a.touch(false, 140, 310);
  CHECK(a.chosen() == -1 && a.pet(1).state().ageSec == 0);
}

static void autoOffChoice() {
  App a;
  a.begin(5);
  CHECK(a.screenOffSeconds() == 60);
  tapAt(a, 270, 408);
  tapAt(a, 110, 178);  // still page 1
  CHECK(a.screenOffSeconds() == 60);
  swipe(a, 1);         // no page that way
  swipe(a, -1);
  const int want[4] = {10, 20, 30, 60};
  for (int i = 0; i < 4; i++) {
    tapAt(a, 110 + i * 82, 178);
    CHECK(a.screenOffSeconds() == want[i]);
  }
  tapAt(a, 192, 178);
  int volume = a.volume();
  tapAt(a, 388, 118);  // page 1's volume bar isn't here
  CHECK(a.volume() == volume);
  tapAt(a, 34, 233);   // the arrow goes back as well
  tapAt(a, 388, 118);
  CHECK(a.volume() == 10);

  uint8_t d[App::kSaveSize];
  a.save(d);
  App b;
  b.begin(1);
  CHECK(b.load(d, sizeof d) && b.screenOffSeconds() == 20 && b.volume() == 10);
}

static void choiceIsPermanent() {
  App a;
  a.begin(5);
  a.update(33, 700 * 1000);
  CHECK(a.pet(1).state().ageSec == 0);  // nobody lives until chosen
  tapAt(a, 340, 235);
  a.update(33, 700 * 1000);
  CHECK(a.pet(1).state().ageSec == 700 && a.pet(0).state().stageSec == 0);
  a.goHome();          // the BOOT button doesn't offer the choice again
  tapAt(a, 126, 235);
  CHECK(a.chosen() == 1 && a.current() == 1);

  uint8_t d[App::kSaveSize];
  a.save(d);
  App b;  // switched off and on
  b.begin(9);
  CHECK(b.load(d, sizeof d) && b.chosen() == 1 && b.current() == 1);
  tapAt(b, 126, 235);
  CHECK(b.current() == 1);
}

static void volumeChangesLoudness() {
  int last = -1;
  for (int level : {0, 1, 4, 7, 10}) {
    Synth y;
    y.setVolume(level);
    y.play(Sfx::Hatch);
    int peak = 0;
    int16_t buf[160];
    while (y.active()) {
      y.fill(buf, 160);
      for (int16_t v : buf) peak = std::max(peak, std::abs(int(v)));
    }
    CHECK(level ? peak > last : peak == 0);
    CHECK(peak < 32000);  // loudest setting must not distort
    last = peak;
  }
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
  tapAt(a, 126, 235);
  a.update(33, 700 * 1000);
  auto hold = [&](float x, float y, int ms) {
    a.touch(true, x, y);
    for (; ms > 0; ms -= 33) a.update(33, 0);
    a.touch(false, x, y);
    a.update(33, 0);
  };
  for (int i = 0; i < 200; i++) a.update(33, 0);  // hatching party
  hold(233, 110, 1700);   // hold the name
  hold(140, 310, 500);    // YES, but let go too early
  CHECK(!a.pet(0).isEgg());
  hold(140, 310, 1700);
  CHECK(a.pet(0).isEgg());
  CHECK(a.chosen() == -1);  // and the choice is back
  tapAt(a, 340, 235);
  CHECK(a.chosen() == 1);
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
  tapAt(a, 126, 235);
  a.update(33, 700 * 1000);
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
  settingsWork();
  chosenPetStays();
  startOverFromSettings();
  autoOffChoice();
  choiceIsPermanent();
  volumeChangesLoudness();
  everySoundPlaysAndEnds();
  startOverNeedsTwoHolds();
  stripsMatchFullFrame();
  std::printf(failures ? "%d check(s) FAILED\n" : "all tests passed\n", failures);
  return failures != 0;
}
