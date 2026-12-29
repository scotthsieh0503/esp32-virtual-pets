#include "pet.h"

#include <cmath>
#include <initializer_list>

#include "tuning.h"

using namespace tuning;

static float clamp100(float v) { return v < 0 ? 0 : v > 100 ? 100 : v; }

void Pet::reset(Species sp, uint32_t seed) {
  s_ = PetState{};
  s_.species = sp;
  s_.stage = sp == Species::Dino ? Stage::Egg : Stage::Baby;
  s_.rng = seed ? seed : 1;
  s_.full = 50;
  s_.happy = 70;
  s_.energy = 90;
  s_.clean = 100;
}

uint32_t Pet::rand(uint32_t lo, uint32_t hi) {
  s_.rng ^= s_.rng << 13;
  s_.rng ^= s_.rng >> 17;
  s_.rng ^= s_.rng << 5;
  return lo + s_.rng % (hi - lo + 1);
}

uint32_t Pet::grow() {
  if (s_.stage == Stage::Egg && s_.stageSec >= kEggSeconds) {
    s_.stage = Stage::Baby;
    s_.stageSec = 0;
    s_.meals = 0;
    return kEvHatched;
  }
  if (s_.stage == Stage::Baby && s_.stageSec >= kBabySeconds && s_.meals >= kBabyMeals) {
    if (s_.species == Species::Dino) {
      bool meat = s_.meatMeals != s_.leafMeals ? s_.meatMeals > s_.leafMeals
                                               : s_.lastFood == Food::Meat;
      s_.diet = meat ? Diet::Carnivore : Diet::Herbivore;
    }
    s_.stage = Stage::Young;
    s_.stageSec = 0;
    s_.meals = 0;
    return kEvGrew;
  }
  if (s_.stage == Stage::Young && s_.stageSec >= kYoungSeconds) {
    s_.stage = Stage::Adult;
    s_.stageSec = 0;
    s_.meals = 0;
    return kEvGrew;
  }
  return 0;
}

uint32_t Pet::tick() {
  uint32_t ev = 0;
  s_.stageSec++;
  if (isEgg()) return grow();
  s_.ageSec++;

  // Needs run slower while asleep, so bedtime is never a punishment.
  float rate = s_.asleep ? 0.4f : 1.0f;
  s_.full = clamp100(s_.full - rate * 100 / kFullEmptyIn);
  s_.happy = clamp100(s_.happy - rate * (s_.sick ? 2.5f : 1) * 100 / kHappyEmptyIn);
  s_.clean = clamp100(s_.clean - rate * (1 + s_.poops * kPoopCleanMult) * 100 / kCleanEmptyIn);

  if (s_.asleep) {
    s_.energy = clamp100(s_.energy + 100 / kSleepFillIn);
    if (s_.energy >= 100) {
      s_.asleep = 0;
      ev |= kEvWoke;
    }
  } else {
    s_.energy = clamp100(s_.energy - 100 / kEnergyEmptyIn);
    if (s_.energy <= 0) {
      s_.asleep = 1;
      ev |= kEvFellAsleep;
    }
    if (s_.poopIn && --s_.poopIn == 0 && s_.poops < kMaxPoops) {
      s_.poops++;
      ev |= kEvPooped;
    }
  }

  if (s_.full <= 0 || s_.clean <= 10) {
    if (++s_.badSec >= kSickAfter && !s_.sick) {
      s_.sick = 1;
      ev |= kEvSick;
    }
  } else {
    s_.badSec = 0;
  }

  // Growing up is a big moment: wait until someone could be watching.
  if (!s_.asleep) ev |= grow();
  return ev;
}

FeedResult Pet::feed(Food f) {
  if (isEgg() || s_.asleep) return FeedResult::NotNow;
  if (s_.species == Species::Dino) {
    if (f != Food::Meat && f != Food::Leaf) return FeedResult::Dislikes;
    if (s_.diet == Diet::Herbivore && f == Food::Meat) return FeedResult::Dislikes;
    if (s_.diet == Diet::Carnivore && f == Food::Leaf) return FeedResult::Dislikes;
  } else if (f != Food::Bamboo && f != Food::Apple) {
    return FeedResult::Dislikes;
  }
  if (s_.full > kTooFull) return FeedResult::TooFull;

  s_.full = clamp100(s_.full + kMealFill);
  s_.happy = clamp100(s_.happy + 3);
  if (s_.meals < 0xFFFF) s_.meals++;
  if (s_.stage == Stage::Baby) {
    if (f == Food::Meat) s_.meatMeals++;
    if (f == Food::Leaf) s_.leafMeals++;
  }
  s_.lastFood = f;
  if (!s_.poopIn) s_.poopIn = rand(kPoopMin, kPoopMax);
  return FeedResult::Ate;
}

void Pet::warmEgg() {
  if (isEgg()) s_.stageSec += kEggWarmBonus;
}

void Pet::stroke() {
  if (!isEgg() && !s_.asleep) s_.happy = clamp100(s_.happy + kPetHappy);
}

void Pet::wash() {
  if (isEgg()) return;
  s_.poops = 0;
  s_.clean = 100;
}

bool Pet::giveMedicine() {
  if (!s_.sick) return false;
  s_.sick = 0;
  s_.badSec = 0;
  return true;
}

void Pet::setAsleep(bool a) {
  if (!isEgg()) s_.asleep = a;
}

bool Pet::canPlay() const {
  return !isEgg() && !s_.asleep && !s_.sick && s_.energy >= kGameMinEnergy;
}

void Pet::finishGame(int popped) {
  float gain = popped * kGameHappy;
  s_.happy = clamp100(s_.happy + (gain > kGameHappyMax ? kGameHappyMax : gain));
  s_.energy = clamp100(s_.energy - kGameEnergy);
}

bool Pet::needsHelp() const {
  if (isEgg()) return false;
  if (s_.sick) return true;
  if (s_.asleep) return false;
  return s_.poops || s_.full < kNeedLow || s_.happy < kNeedLow || s_.energy < kNeedLow ||
         s_.clean < kNeedLow;
}

float Pet::hatchProgress() const {
  if (!isEgg()) return 1;
  float p = float(s_.stageSec) / kEggSeconds;
  return p > 1 ? 1 : p;
}

const char* Pet::title() const {
  bool dino = s_.species == Species::Dino;
  bool meat = s_.diet == Diet::Carnivore;
  switch (s_.stage) {
    case Stage::Egg: return "DINO EGG";
    case Stage::Baby: return dino ? "BABY DINO" : "BABY PANDA";
    case Stage::Young: return !dino ? "LITTLE PANDA" : meat ? "LITTLE T-REX" : "LITTLE TRIKE";
    case Stage::Adult: return !dino ? "BIG PANDA" : meat ? "T-REX" : "TRICERATOPS";
  }
  return "";
}

void Pet::restore(const PetState& in) {
  Species sp = s_.species;
  s_ = in;
  s_.species = sp;
  for (float* v : {&s_.full, &s_.happy, &s_.energy, &s_.clean})
    *v = std::isfinite(*v) ? clamp100(*v) : 50;
  if (s_.stage > Stage::Adult) s_.stage = Stage::Baby;
  if (s_.diet > Diet::Carnivore) s_.diet = Diet::Undecided;
  if (s_.poops > kMaxPoops) s_.poops = kMaxPoops;
  if (!s_.rng) s_.rng = 1;
}
