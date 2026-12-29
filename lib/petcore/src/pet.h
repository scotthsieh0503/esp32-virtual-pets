// Pet rules only: no drawing, no hardware, no clock. Advance it with tick().
#pragma once
#include <cstdint>

enum class Species : uint8_t { Dino, Panda };
enum class Stage : uint8_t { Egg, Baby, Young, Adult };
enum class Diet : uint8_t { Undecided, Herbivore, Carnivore };
enum class Food : uint8_t { Meat, Leaf, Bamboo, Apple };

enum class FeedResult : uint8_t { Ate, TooFull, Dislikes, NotNow };

// Things that happened during a tick, as bit flags.
enum PetEvent : uint32_t {
  kEvHatched = 1,
  kEvGrew = 2,
  kEvPooped = 4,
  kEvSick = 8,
  kEvFellAsleep = 16,
  kEvWoke = 32,
};

// Plain data so it can be saved as-is. Bump kSaveVersion if you change it.
struct PetState {
  uint32_t stageSec;  // time spent in the current stage
  uint32_t ageSec;    // time since hatching / birth
  uint32_t rng;
  uint32_t poopIn;  // seconds until next poop, 0 = none due
  uint32_t badSec;  // seconds spent starving or filthy
  float full, happy, energy, clean;  // 0..100
  uint16_t meals;                    // meals in the current stage
  uint16_t meatMeals, leafMeals;     // decides the dinosaur's diet
  Species species;
  Stage stage;
  Diet diet;
  Food lastFood;
  uint8_t poops;
  uint8_t sick;
  uint8_t asleep;
  uint8_t pad[3];
};

class Pet {
 public:
  void reset(Species s, uint32_t seed);

  uint32_t tick();  // advance exactly one second; returns PetEvent flags

  FeedResult feed(Food f);
  void warmEgg();
  void stroke();
  void wash();
  bool giveMedicine();  // false if it wasn't sick
  void setAsleep(bool asleep);
  bool canPlay() const;
  void finishGame(int popped);

  bool isEgg() const { return s_.stage == Stage::Egg; }
  bool needsHelp() const;
  float hatchProgress() const;  // 0..1
  const char* title() const;    // "BABY DINO", "T-REX", ...

  const PetState& state() const { return s_; }
  void restore(const PetState& s);  // repairs out-of-range values

 private:
  uint32_t rand(uint32_t lo, uint32_t hi);
  uint32_t grow();
  PetState s_{};
};
