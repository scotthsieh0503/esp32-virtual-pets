// Every number you might want to tweak to change how the game feels.
// All times are in seconds of powered-on time.
#pragma once
#include <cstdint>

namespace tuning {

// --- Growing up ---
constexpr uint32_t kEggSeconds = 3 * 60;         // egg hatches after this long...
constexpr uint32_t kEggWarmBonus = 4;            // ...and each rub/tap skips this much
constexpr uint32_t kBabySeconds = 20 * 60;       // baby -> young needs this age...
constexpr uint16_t kBabyMeals = 4;               // ...and this many meals
constexpr uint32_t kYoungSeconds = 3 * 60 * 60;  // young -> adult

// --- Needs: seconds to go from 100 to 0 ---
constexpr float kFullEmptyIn = 45 * 60;
constexpr float kHappyEmptyIn = 60 * 60;
constexpr float kEnergyEmptyIn = 90 * 60;
constexpr float kCleanEmptyIn = 120 * 60;  // with no poop around
constexpr float kPoopCleanMult = 3.0f;     // extra dirt speed per poop
constexpr float kSleepFillIn = 15 * 60;    // energy 0 -> 100 while asleep

// --- Care ---
constexpr float kMealFill = 22;
constexpr float kTooFull = 92;      // refuses food above this
constexpr float kNeedLow = 30;      // below this a need shows as "low"
constexpr float kPetHappy = 0.5f;   // happiness per stroke
constexpr float kGameHappy = 4;     // happiness per star popped
constexpr float kGameHappyMax = 45; // per round
constexpr float kGameEnergy = 8;
constexpr float kGameMinEnergy = 12;
constexpr uint32_t kPoopMin = 3 * 60, kPoopMax = 7 * 60;  // after a meal
constexpr int kMaxPoops = 3;
constexpr uint32_t kSickAfter = 10 * 60;  // this long starving or filthy -> sick

}  // namespace tuning
