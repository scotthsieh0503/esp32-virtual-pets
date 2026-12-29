// Pictures: the pets, food, icons and scenery.
#pragma once
#include "canvas.h"
#include "pet.h"

enum class Mood : uint8_t { Happy, Okay, Sad, Sick, Asleep, Love };

struct Pose {
  float t = 0;       // seconds, drives idle movement
  float mouth = 0;   // 0 closed .. 1 wide open
  float shake = 0;   // -1..1, head shake for "no thanks"
  float hop = 0;     // pixels off the ground
  Mood mood = Mood::Happy;
};

enum class Icon : uint8_t { Feed, Play, Wash, Sleep, Wake, Medicine, Heart, Energy, Bubbles };

// (x, y) is the point on the ground between the feet; scale 1 is about 200px tall.
void drawPet(Canvas& c, const PetState& s, float hatch, float x, float y, float scale, const Pose& p);
float petHeight(const PetState& s);  // at scale 1

void drawFood(Canvas& c, Food f, float x, float y, float scale);
void drawIcon(Canvas& c, Icon i, float x, float y, float scale, Color ink);
void drawHeart(Canvas& c, float x, float y, float r, Color col, float alpha = 1);
void drawStar(Canvas& c, float x, float y, float r, Color col, float deg = 0);
void drawPoop(Canvas& c, float x, float y, float scale, float t);
void drawScene(Canvas& c, Species s, bool night, float t);
float petMouthY(const PetState& s);  // height of the mouth at scale 1 (negative = up)
