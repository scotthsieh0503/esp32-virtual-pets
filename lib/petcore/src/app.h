// Screens, touch handling and animation. Shared by the board and the emulator:
// each frame call touch(), update(), then render() into one or more Canvas strips.
#pragma once
#include <cstddef>

#include "art.h"
#include "pet.h"
#include "sound.h"

class App {
 public:
  static constexpr size_t kSaveSize = 2 * sizeof(PetState) + 16;

  void begin(uint32_t seed);
  void touch(bool down, float x, float y);
  // realMs drives animation, gameMs drives the pets (the emulator can speed it up).
  void update(uint32_t realMs, uint32_t gameMs);
  void render(Canvas& c) const;
  void goHome();  // physical button: back to choosing a pet

  bool takeSaveRequest();  // true when progress should be written to storage
  void save(uint8_t out[kSaveSize]) const;
  bool load(const uint8_t* data, size_t size);  // false if missing or damaged

  bool nextSound(Sfx& s);  // sounds to play since last asked; call until false
  bool muted() const { return muted_; }

  Pet& pet(int i) { return pets_[i]; }
  int current() const { return cur_; }

 private:
  enum class Screen : uint8_t { Select, Home, Menu, Game, Result, Reset };
  enum class Anim : uint8_t { None, Eat, Refuse, Wash, Medicine, Jump, Celebrate };
  enum class Spark : uint8_t { Heart, Bubble, Star };
  struct Particle { float x, y, vx, vy, life, size; Spark kind; };
  struct Star { float x, y, speed; bool on; };

  const Pet& active() const { return pets_[cur_]; }
  void open(int petIndex);
  void show(Screen s) { screen_ = s; screenMs_ = 0; holdMs_ = 0; armed_ = false; }
  void tap(float x, float y);
  void press(int button);
  void eat(Food f);
  void rub(float x, float y);
  void toast(const char* text) { toast_ = text; toastMs_ = 1800; }
  void play(Anim a, float ms) { anim_ = a; animMs_ = animLen_ = ms; }
  void spark(Spark k, float x, float y);
  void sound(Sfx s);
  void chirp();
  void events(int i, uint32_t ev);
  void celebrate();
  void startGame();
  void spawn(Star& s, bool anywhere);
  float rnd(float lo, float hi);

  Pose pose(int i) const;
  void drawSelect(Canvas& c) const;
  void drawHome(Canvas& c) const;
  void drawHud(Canvas& c) const;
  void drawMenu(Canvas& c) const;
  void drawGame(Canvas& c) const;
  void drawResult(Canvas& c) const;
  void drawReset(Canvas& c) const;
  void drawCelebrate(Canvas& c) const;
  void drawSparks(Canvas& c) const;
  bool held(float x, float y, float r) const;

  Pet pets_[2];
  uint32_t pending_[2] = {};  // growth not yet celebrated on screen
  int cur_ = 0;
  Screen screen_ = Screen::Select;
  Anim anim_ = Anim::None;
  Food food_ = Food::Leaf;
  float animMs_ = 0, animLen_ = 1, toastMs_ = 0, loveMs_ = 0, t_ = 0;
  float screenMs_ = 0, holdMs_ = 0, rubWait_ = 0;
  const char* toast_ = "";
  bool hatched_ = false, armed_ = false;
  Particle sparks_[14] = {};
  int nextSpark_ = 0;
  Star stars_[5] = {};
  int popped_ = 0;
  bool down_ = false, moved_ = false;
  float x0_ = 0, y0_ = 0, x_ = 0, y_ = 0, downMs_ = 0;
  uint32_t gameMs_ = 0, sinceSave_ = 0, rng_ = 1;
  bool wantSave_ = false, muted_ = false;
  Sfx sounds_[6] = {};
  int soundCount_ = 0;
};
