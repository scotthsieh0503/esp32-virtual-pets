#include "art.h"

#include <cmath>

namespace {

constexpr Color kInk = rgb(0x2B2440), kWhite = rgb(0xFFFFFF), kBlush = rgb(0xFF9DB0);
constexpr float kPi = 3.14159265f;

// Draws in a pet-sized coordinate system; y goes up from the ground as negative.
struct Pen {
  Canvas& c;
  float x, y, s;
  Pt at(float px, float py) const { return {x + px * s, y + py * s}; }
  void ell(float px, float py, float rx, float ry, Color col, float deg = 0, float a = 1) const {
    c.ellipse(x + px * s, y + py * s, rx * s, ry * s, col, deg, a);
  }
  void both(float px, float py, float rx, float ry, Color col, float deg = 0, float a = 1) const {
    ell(-px, py, rx, ry, col, -deg, a);
    ell(px, py, rx, ry, col, deg, a);
  }
  void tri(Pt a, Pt b, Pt d, Color col) const { c.tri(at(a.x, a.y), at(b.x, b.y), at(d.x, d.y), col); }
  void cap(Pt a, Pt b, float ra, float rb, Color col) const {
    c.capsule(at(a.x, a.y), at(b.x, b.y), ra * s, rb * s, col);
  }
  void arc(Pt a, Pt k, Pt b, float th, Color col) const {
    c.curve(at(a.x, a.y), at(k.x, k.y), at(b.x, b.y), th * s, col);
  }
  Pen moved(float dx, float dy) const { return {c, x + dx * s, y + dy * s, s}; }
};

bool blinking(float t) { return std::fmod(t, 3.7f) < 0.14f; }

void eyes(const Pen& p, float gap, float y, float r, const Pose& pose, Color ink) {
  for (int side = -1; side <= 1; side += 2) {
    float x = side * gap;
    if (pose.mood == Mood::Asleep || (blinking(pose.t) && pose.mood != Mood::Love)) {
      p.arc({x - r, y}, {x, y + r * 1.1f}, {x + r, y}, r * 0.4f, ink);
    } else if (pose.mood == Mood::Love) {
      p.arc({x - r, y + r * 0.4f}, {x, y - r * 1.5f}, {x + r, y + r * 0.4f}, r * 0.42f, ink);
    } else {
      p.ell(x, y, r, r * 1.15f, ink);
      p.ell(x - r * 0.25f, y - r * 0.4f, r * 0.38f, r * 0.38f, kWhite);
      p.ell(x + r * 0.35f, y + r * 0.4f, r * 0.18f, r * 0.18f, kWhite);
      if (pose.mood == Mood::Sad || pose.mood == Mood::Sick)
        p.cap({x - side * r * 0.9f, y - r * 1.9f}, {x + side * r * 0.9f, y - r * 1.4f}, r * 0.17f, r * 0.17f, ink);
    }
  }
}

void mouth(const Pen& p, float y, float w, const Pose& pose, Color ink) {
  if (pose.mouth > 0.05f) {
    p.ell(0, y + w * 0.3f, w * 0.75f, w * 0.75f * pose.mouth, ink);
    p.ell(0, y + w * (0.3f + 0.35f * pose.mouth), w * 0.42f, w * 0.32f * pose.mouth, rgb(0xFF6F80));
  } else if (pose.mood == Mood::Sad || pose.mood == Mood::Sick) {
    p.arc({-w * 0.7f, y + w * 0.5f}, {0, y - w * 0.4f}, {w * 0.7f, y + w * 0.5f}, w * 0.24f, ink);
  } else if (pose.mood == Mood::Okay || pose.mood == Mood::Asleep) {
    p.arc({-w * 0.5f, y + w * 0.1f}, {0, y + w * 0.4f}, {w * 0.5f, y + w * 0.1f}, w * 0.22f, ink);
  } else {
    p.arc({-w, y}, {0, y + w * 1.3f}, {w, y}, w * 0.24f, ink);
  }
}

void sickFace(const Pen& p, float y, float r, const Pose& pose) {
  if (pose.mood != Mood::Sick) return;
  p.cap({r * 0.15f, y}, {r * 0.95f, y - r * 0.25f}, 4.6f, 4.6f, rgb(0x6C7BA8));
  p.cap({r * 0.15f, y}, {r * 0.95f, y - r * 0.25f}, 3, 3, kWhite);
  p.ell(r * 0.98f, y - r * 0.26f, 5, 5, rgb(0xFF4D4D));
}

// --- Panda -----------------------------------------------------------------
void panda(const Pen& g, Stage st, const Pose& pose) {
  const Color white = kWhite, shade = rgb(0xE4E6F2), black = rgb(0x34314A);
  float br = std::sin(pose.t * 2.2f) * 1.5f;
  float body = st == Stage::Baby ? 0.72f : st == Stage::Young ? 0.88f : 1.0f;
  float bh = 56 * body, bw = 58 * body;
  float cy = -bh - 6;

  g.both(bw * 0.62f, -14, 24 * body + 3, 17, black, 12);  // legs
  g.ell(0, cy, bw, bh + br, white);
  g.ell(0, cy + bh * 0.35f, bw * 0.78f, bh * 0.6f, shade, 0, 0.5f);
  g.both(bw * 0.62f, -13, 11, 9, rgb(0x8C88A8), 12);  // paw pads
  // Arms, with a little wave when happy.
  float wave = pose.mood == Mood::Love ? std::sin(pose.t * 9) * 8 - 26 : 0;
  g.cap({-bw * 0.7f, cy - bh * 0.35f}, {-bw * 0.98f, cy + bh * 0.25f + wave}, 15 * body, 13 * body, black);
  g.cap({bw * 0.7f, cy - bh * 0.35f}, {bw * 0.98f, cy + bh * 0.25f + wave}, 15 * body, 13 * body, black);

  float hr = st == Stage::Baby ? 60 : 62;
  Pen h = g.moved(pose.shake * 9, cy - bh * 0.72f - hr * 0.62f + br);
  float ear = st == Stage::Baby ? 21 : 20;
  h.both(hr * 0.78f, -hr * 0.68f, ear, ear, black);
  h.both(hr * 0.78f, -hr * 0.66f, ear * 0.5f, ear * 0.5f, rgb(0x5C5878));
  h.ell(0, 0, hr * 1.1f, hr * 0.94f, white);
  h.both(hr * 0.45f, 4, 17, 22, black, 24);
  Pose e = pose;
  // White eyes on the dark patches.
  if (pose.mood == Mood::Asleep || pose.mood == Mood::Love || blinking(pose.t)) {
    eyes(h, hr * 0.42f, 3, 9, e, white);
  } else {
    h.both(hr * 0.42f, 2, 10.5f, 11.5f, white);
    eyes(h, hr * 0.41f, 3, 7.5f, e, kInk);
  }
  h.both(hr * 0.74f, 25, 11, 7, kBlush, 0, 0.75f);
  h.ell(0, 19, 8, 5.5f, kInk);
  mouth(h, 28, 10, pose, kInk);
  if (st == Stage::Baby) {  // a tuft of baby hair
    h.arc({-2, -hr * 0.9f}, {-6, -hr * 1.18f}, {6, -hr * 1.2f}, 5, black);
    h.arc({3, -hr * 0.9f}, {6, -hr * 1.1f}, {14, -hr * 1.08f}, 5, black);
  }
  if (st == Stage::Adult) {  // leaf crown
    for (int i = -2; i <= 2; i++)
      h.ell(i * 15.0f, -hr * 0.9f + std::fabs(float(i)) * 4, 6, 13, i % 2 ? rgb(0x4DAA57) : rgb(0x7BC950), i * 20.0f);
  }
  sickFace(h, 34, 26, pose);
}

// --- Dinosaurs ---------------------------------------------------------------
struct Skin { Color main, dark, belly, accent; };

void dinoBody(const Pen& g, const Skin& k, float bw, float bh, float br, float t, float tailLen) {
  float wag = std::sin(t * 2.6f) * 8;
  Pt mid = {bw * 1.15f, -16}, tip = {bw * 1.15f + tailLen, -34 + wag};
  g.cap({bw * 0.4f, -26}, mid, 22, 15, k.dark);
  g.cap(mid, tip, 15, 4, k.dark);
  g.both(bw * 0.58f, -13, 23, 14, k.dark);
  g.ell(0, -bh - 6, bw, bh + br, k.main);
  g.ell(0, -bh * 0.86f, bw * 0.66f, bh * 0.76f + br, k.belly);
  for (int i = -1; i <= 1; i++)
    for (int side = -1; side <= 1; side += 2)
      g.ell(side * bw * 0.58f + i * 9, -6, 4, 4, kWhite);
}

void babyDino(const Pen& g, const Pose& pose) {
  const Skin k = {rgb(0x8EDB6B), rgb(0x5DB551), rgb(0xF4F7B8), rgb(0xFFB347)};
  float br = std::sin(pose.t * 2.4f) * 1.5f;
  dinoBody(g, k, 42, 38, br, pose.t, 24);
  float lift = pose.mood == Mood::Love ? -18 + std::sin(pose.t * 9) * 5 : 0;
  g.cap({-36, -52}, {-52, -40 + lift}, 9, 7, k.dark);
  g.cap({36, -52}, {52, -40 + lift}, 9, 7, k.dark);
  Pen h = g.moved(pose.shake * 9, -108 + br);
  for (int i = -1; i <= 1; i++) h.ell(i * 24.0f, -50 + std::abs(i) * 7, 10, 14, k.accent, i * 24.0f);
  h.ell(0, 0, 62, 53, k.main);
  h.ell(0, 23, 44, 27, k.belly);
  h.both(25, -1, 13, 14, kWhite);
  eyes(h, 24, 0, 10, pose, kInk);
  h.both(44, 18, 10, 7, kBlush, 0, 0.8f);
  h.both(7, 15, 2.5f, 2, k.dark);
  mouth(h, 24, 11, pose, kInk);
  // Still wearing a bit of eggshell.
  Pen sh = h.moved(2, -44);
  const Color shell = rgb(0xFFF6E0);
  h.c.clipRows(-1e4f, sh.y);
  sh.ell(0, 0, 34, 27, shell);
  sh.ell(-10, -12, 6, 5, rgb(0x9ED8C6));
  sh.ell(13, -8, 5, 4, rgb(0x9ED8C6));
  h.c.unclip();
  for (int i = -2; i <= 2; i++) sh.tri({i * 13.0f - 8, -1}, {i * 13.0f + 8, -1}, {i * 13.0f, 10}, shell);
  sickFace(h, 34, 26, pose);
}

void trike(const Pen& g, bool adult, const Pose& pose) {
  const Skin k = {rgb(0x56C4B8), rgb(0x2F9A95), rgb(0xE3F6D8), rgb(0xFFC05C)};
  float br = std::sin(pose.t * 2.0f) * 1.5f;
  float bw = adult ? 62 : 50, bh = adult ? 46 : 40;
  dinoBody(g, k, bw, bh, br, pose.t, adult ? 38 : 28);
  float lift = pose.mood == Mood::Love ? -14 + std::sin(pose.t * 9) * 5 : 0;
  for (int side = -1; side <= 1; side += 2)
    g.cap({side * bw * 0.72f, -bh * 1.1f}, {side * bw * 0.95f, -bh * 0.55f + lift}, 14, 12, k.dark);

  float fr = adult ? 80 : 64;  // frill radius
  Pen h = g.moved(pose.shake * 9, -(adult ? 122 : 108) + br);
  for (int i = 0; i <= 8; i++) {
    float a = kPi * (1.0f + (i - 0.0f) / 8.0f);
    h.ell(std::cos(a) * fr * 0.98f, std::sin(a) * fr * 0.86f + 4, 12, 12, k.accent);
  }
  h.ell(0, 0, fr, fr * 0.88f, k.dark);
  h.ell(0, 0, fr * 0.84f, fr * 0.73f, rgb(0xFF9A76));
  for (int i = -1; i <= 1; i++) h.ell(i * fr * 0.46f, -fr * 0.5f + std::abs(i) * 12, 8, 8, rgb(0xFFD9A0));

  float r = adult ? 52 : 48;
  h.ell(0, 10, r, r * 0.86f, k.main);
  // Brow horns, then face, then nose horn and beak.
  float hl = adult ? 52 : 24;
  const Color horn = rgb(0xFFF4DC);
  for (int side = -1; side <= 1; side += 2)
    h.cap({side * r * 0.52f, -r * 0.42f}, {side * (r * 0.52f + hl * 0.22f), -r * 0.42f - hl}, adult ? 9 : 8, 2, horn);
  h.both(r * 0.5f, 5, 12, 13, kWhite);
  eyes(h, r * 0.48f, 6, 9.5f, pose, kInk);
  h.ell(0, 33, r * 0.6f, 21, k.belly);
  h.cap({0, 22}, {0, adult ? 1.0f : 10.0f}, 7.5f, 2, horn);
  h.both(10, 28, 2.5f, 2, k.dark);
  h.both(r * 0.78f, 24, 9, 6, kBlush, 0, 0.8f);
  mouth(h, 35, 10, pose, kInk);
  sickFace(h, 42, 26, pose);
}

void rex(const Pen& g, bool adult, const Pose& pose) {
  const Skin k = {rgb(0xF2784B), rgb(0xC24A35), rgb(0xFFE3B0), rgb(0x7A3B69)};
  float br = std::sin(pose.t * 2.0f) * 1.5f;
  float bw = adult ? 52 : 44, bh = adult ? 52 : 40;
  dinoBody(g, k, bw, bh, br, pose.t, adult ? 52 : 34);
  // Famous tiny arms.
  float lift = pose.mood == Mood::Love ? -12 + std::sin(pose.t * 12) * 5 : 0;
  for (int side = -1; side <= 1; side += 2) {
    Pt hand = {side * bw * 0.52f, -bh * 1.02f + lift};
    g.cap({side * bw * 0.86f, -bh * 1.3f}, hand, 8, 6, k.dark);
    g.ell(hand.x - side * 5, hand.y - 3, 3, 3, kWhite);
    g.ell(hand.x - side * 5, hand.y + 4, 3, 3, kWhite);
  }
  float r = adult ? 62 : 52;
  Pen h = g.moved(pose.shake * 9, -(adult ? 146 : 114) + br);
  for (int i = -1; i <= 1; i++) {  // spikes
    float x = i * r * 0.42f, y = -r * 0.72f + std::abs(i) * 6;
    h.tri({x - 12, y + 6}, {x + 12, y + 6}, {x + i * 5, y - (adult ? 24.0f : 15.0f)}, k.accent);
  }
  h.ell(0, -6, r * 0.92f, r * 0.8f, k.main);
  for (int side = -1; side <= 1; side += 2)  // stripes
    for (int i = 0; i < 2; i++)
      h.cap({side * r * 0.84f, -20.0f + i * 14}, {side * r * 0.6f, -18.0f + i * 14}, 3.5f, 2, k.dark);
  h.ell(0, 24, r * 1.02f, r * 0.52f, k.main);  // big jaw
  h.ell(0, 31, r * 0.86f, r * 0.36f, k.belly);
  h.both(r * 0.4f, -12, 13, 14, kWhite);
  eyes(h, r * 0.38f, -11, 10, pose, kInk);
  h.both(11, 11, 3.5f, 2.5f, k.dark);
  h.both(r * 0.84f, 15, 9, 6, kBlush, 0, 0.7f);
  float w = r * 0.52f;
  if (pose.mouth > 0.05f) {
    h.ell(0, 33, w, 15 * pose.mouth, kInk);
    h.ell(0, 33 + 7 * pose.mouth, w * 0.6f, 7 * pose.mouth, rgb(0xFF6F80));
  } else {
    float dip = pose.mood == Mood::Sad || pose.mood == Mood::Sick ? -9 : pose.mood == Mood::Okay ? 5 : 15;
    float y = dip < 0 ? 38 : 28;
    h.arc({-w, y}, {0, y + dip}, {w, y}, 4, kInk);
  }
  if (pose.mood != Mood::Sad && pose.mood != Mood::Sick)
    for (int side = -1; side <= 1; side += 2) {
      float x = side * w * 0.55f, y = pose.mouth > 0.05f ? 33 - 11 * pose.mouth : 34;
      h.tri({x - 5, y}, {x + 5, y}, {x, y + 10}, kWhite);
    }
  sickFace(h, 42, 28, pose);
}

void egg(const Pen& g0, float hatch, const Pose& pose) {
  float amp = 2 + hatch * 7;
  float beat = std::fmod(pose.t, 2.2f - hatch);
  float lean = beat < 0.5f ? std::sin(beat * 25) * amp : 0;
  Pen g = g0.moved(lean, 0);
  const Color shell = rgb(0xFFF6E0), spot = rgb(0x9ED8C6);
  for (int i = 0; i < 9; i++) {  // nest behind
    float a = -60 + i * 15.0f;
    g0.cap({a - 14, -8}, {a + 16, -20.0f + (i % 3) * 6}, 5, 4, i % 2 ? rgb(0xB98A4E) : rgb(0x9A6F3B));
  }
  g.ell(0, -64, 57, 58, shell);
  g.c.clipRows(-1e4f, g.y - 64 * g.s);
  g.ell(0, -64, 57, 84, shell);
  g.c.unclip();
  g.ell(-30, -72, 12, 14, spot, 15);
  g.ell(26, -98, 11, 12, spot);
  g.ell(22, -44, 14, 11, spot, -10);
  g.ell(-12, -122, 8, 8, spot);
  g.ell(-27, -104, 6, 13, kWhite, 24, 0.8f);
  if (hatch > 0.3f) {  // crack spreads across
    static const Pt z[] = {{-56, -76}, {-42, -66}, {-30, -80}, {-14, -64}, {2, -80}, {16, -66}, {32, -80}, {44, -68}, {56, -76}};
    int n = int((hatch - 0.3f) / 0.7f * 8 + 1);
    for (int i = 0; i < n && i < 8; i++) g.cap(z[i], z[i + 1], 2.2f, 2.2f, rgb(0x8A6F55));
  }
  for (int i = 0; i < 8; i++) {  // nest in front
    float a = -56 + i * 16.0f;
    g0.cap({a - 18, -4.0f - (i % 2) * 5}, {a + 18, -8.0f + (i % 3) * 5}, 5, 5, i % 2 ? rgb(0xD0A15F) : rgb(0xB98A4E));
  }
}

}  // namespace

float petHeight(const PetState& s) {
  switch (s.stage) {
    case Stage::Egg: return 148;
    case Stage::Baby: return s.species == Species::Dino ? 180 : 205;
    case Stage::Young: return s.species == Species::Dino ? 185 : 225;
    default: return s.species == Species::Dino ? 220 : 245;
  }
}

void drawPet(Canvas& c, const PetState& s, float hatch, float x, float y, float scale, const Pose& p) {
  float k = 1 - std::fmin(p.hop, 60.0f) / 120;
  c.ellipse(x, y + 1, 66 * scale * k, 11 * scale * k, rgb(0x000000), 0, 0.22f);
  Pen g{c, x, y - p.hop, scale};
  if (s.stage == Stage::Egg) return egg(g, hatch, p);
  if (s.species == Species::Panda) return panda(g, s.stage, p);
  if (s.stage == Stage::Baby || s.diet == Diet::Undecided) return babyDino(g, p);
  if (s.diet == Diet::Herbivore) return trike(g, s.stage == Stage::Adult, p);
  rex(g, s.stage == Stage::Adult, p);
}

void drawHeart(Canvas& c, float x, float y, float r, Color col, float a) {
  if (a <= 0) return;
  c.circle(x - r * 0.48f, y - r * 0.3f, r * 0.56f, col, a);
  c.circle(x + r * 0.48f, y - r * 0.3f, r * 0.56f, col, a);
  c.tri({x - r * 0.96f, y - r * 0.02f}, {x + r * 0.96f, y - r * 0.02f}, {x, y + r}, col, a);
}

void drawStar(Canvas& c, float x, float y, float r, Color col, float deg) {
  Pt in[5];
  for (int i = 0; i < 5; i++) {
    float a = (deg - 54 + i * 72) * kPi / 180;
    in[i] = {x + std::cos(a) * r * 0.5f, y + std::sin(a) * r * 0.5f};
  }
  for (int i = 0; i < 5; i++) {
    float a = (deg - 90 + i * 72) * kPi / 180;
    c.tri(in[(i + 4) % 5], in[i], {x + std::cos(a) * r, y + std::sin(a) * r}, col);
  }
  c.poly(in, 5, col);
  c.circle(x, y, r * 0.5f, col);
}

void drawPoop(Canvas& c, float x, float y, float s, float t) {
  const Color a = rgb(0x9C6B45), b = rgb(0xB98258);
  c.ellipse(x, y - 8 * s, 25 * s, 12 * s, a);
  c.ellipse(x, y - 21 * s, 18 * s, 10 * s, b);
  c.ellipse(x + 1 * s, y - 33 * s, 10 * s, 8 * s, a);
  c.capsule({x + 2 * s, y - 38 * s}, {x + 6 * s, y - 45 * s}, 4 * s, 1.5f * s, a);
  c.circle(x - 7 * s, y - 19 * s, 3 * s, kInk);
  c.circle(x + 7 * s, y - 19 * s, 3 * s, kInk);
  c.curve({x - 4 * s, y - 12 * s}, {x, y - 8 * s}, {x + 4 * s, y - 12 * s}, 2 * s, kInk);
  for (int i = -1; i <= 1; i += 2) {
    float w = std::sin(t * 3 + i) * 4 * s;
    c.curve({x + i * 24 * s, y - 28 * s}, {x + i * 24 * s + w * 2, y - 38 * s}, {x + i * 24 * s, y - 48 * s}, 3 * s, rgb(0xB8C77A));
  }
}

void drawFood(Canvas& c, Food f, float x, float y, float s) {
  Pen p{c, x, y, s};
  switch (f) {
    case Food::Meat:
      p.cap({10, 10}, {30, 30}, 6, 6, kWhite);
      p.ell(35, 28, 7, 7, kWhite);
      p.ell(28, 35, 7, 7, kWhite);
      p.ell(-6, -6, 31, 25, rgb(0xB5483A), 45);
      p.ell(-9, -9, 24, 18, rgb(0xE0705A), 45);
      p.ell(-16, -16, 8, 5, rgb(0xF6A48F), -45);
      break;
    case Food::Leaf:
      p.cap({-26, 28}, {20, -20}, 3.5f, 2, rgb(0x3C8A46));
      p.ell(3, -4, 36, 19, rgb(0x57B65A), -45);
      p.ell(7, -11, 25, 9, rgb(0x86D873), -45);
      p.cap({-20, 22}, {24, -24}, 2, 1.2f, rgb(0x3C8A46));
      p.cap({2, 1}, {2, -16}, 1.6f, 1, rgb(0x3C8A46));
      p.cap({2, 1}, {19, 1}, 1.6f, 1, rgb(0x3C8A46));
      break;
    case Food::Bamboo:
      p.ell(18, -22, 18, 6, rgb(0x86D873), -28);
      p.ell(21, 2, 17, 6, rgb(0x57B65A), 14);
      for (int i = 0; i < 3; i++) {
        Pen q = p.moved(-8 + i * 3.0f, 24 - i * 23.0f);
        q.cap({-1, 8}, {1, -8}, 9, 9, rgb(0x6CBF5A));
        q.cap({-4, 7}, {-2, -7}, 2.5f, 2.5f, rgb(0xB4EA8E));
        q.cap({-9, 11}, {8, 12}, 2.5f, 2.5f, rgb(0x3C8A46));
      }
      break;
    case Food::Apple:
      p.cap({0, -20}, {5, -34}, 3, 2.5f, rgb(0x7A5230));
      p.ell(16, -30, 12, 6, rgb(0x57B65A), -20);
      p.both(11, 4, 20, 26, rgb(0xE8434F));
      p.ell(-15, -6, 6, 9, rgb(0xFF9AA0), 20);
      break;
  }
}

void drawIcon(Canvas& c, Icon i, float x, float y, float s, Color ink) {
  Pen p{c, x, y, s};
  switch (i) {
    case Icon::Feed:  // fork and spoon
      p.cap({-9, -2}, {-9, 17}, 3, 3, ink);
      p.cap({-15, -16}, {-15, -7}, 2, 2, ink);
      p.cap({-9, -16}, {-9, -4}, 2, 2, ink);
      p.cap({-3, -16}, {-3, -7}, 2, 2, ink);
      p.cap({-14, -5}, {-4, -5}, 3, 3, ink);
      p.ell(10, -9, 7, 9.5f, ink);
      p.cap({10, 0}, {10, 17}, 3, 3, ink);
      break;
    case Icon::Play: drawStar(c, x, y + 1 * s, 20 * s, ink); break;
    case Icon::Wash:  // shower
      p.arc({-14, 17}, {-16, -20}, {2, -14}, 5, ink);
      p.cap({-5, -6}, {14, -10}, 4, 4, ink);
      for (int k = 0; k < 3; k++) {
        p.cap({-2 + k * 7.0f, 4 - k * 1.5f}, {-3 + k * 7.0f, 7 - k * 1.5f}, 2, 2, ink);
        p.cap({-1 + k * 7.0f, 13 - k * 1.5f}, {-2 + k * 7.0f, 16 - k * 1.5f}, 2, 2, ink);
      }
      break;
    case Icon::Sleep:  // crescent: drawn as a fan of tapered strokes
      for (int k = 0; k < 20; k++) {
        auto at = [&](int n) { float a = (50 + n * 13.0f) * kPi / 180; return Pt{4 + std::cos(a) * 13, std::sin(a) * 13}; };
        auto w = [](int n) { return 1.0f + 6.0f * std::sin(n * kPi / 20); };
        p.cap(at(k), at(k + 1), w(k), w(k + 1), ink);
      }
      break;
    case Icon::Wake:
      p.ell(0, 0, 9, 9, ink);
      for (int k = 0; k < 8; k++) {
        float a = k * kPi / 4;
        p.cap({std::cos(a) * 14, std::sin(a) * 14}, {std::cos(a) * 18, std::sin(a) * 18}, 2.2f, 2.2f, ink);
      }
      break;
    case Icon::Medicine:
      p.cap({-13, 0}, {13, 0}, 5.5f, 5.5f, ink);
      p.cap({0, -13}, {0, 13}, 5.5f, 5.5f, ink);
      break;
    case Icon::Heart: drawHeart(c, x, y, 15 * s, ink); break;
    case Icon::Energy:
      p.tri({5, -18}, {-11, 4}, {2, 4}, ink);
      p.tri({-5, 18}, {11, -4}, {-2, -4}, ink);
      break;
    case Icon::Bubbles:
      p.ell(-5, 4, 11, 11, ink);
      p.ell(9, -7, 7, 7, ink);
      p.ell(-6, -13, 4, 4, ink);
      break;
  }
}

void drawScene(Canvas& c, Species sp, bool night, float t) {
  bool dino = sp == Species::Dino;
  Color top = night ? rgb(0x0B1030) : dino ? rgb(0x7FCDEE) : rgb(0xBFE8F5);
  Color low = night ? rgb(0x2A2F63) : dino ? rgb(0xFFE3B8) : rgb(0xF3FBDD);
  Color hill = night ? rgb(0x232B55) : dino ? rgb(0xB7D98A) : rgb(0xBFE3A0);
  Color ground = night ? rgb(0x1C3A46) : dino ? rgb(0x8CCB6A) : rgb(0x98D47C);
  Color ground2 = night ? rgb(0x152C38) : dino ? rgb(0x6DB455) : rgb(0x78BE62);
  c.rows(0, 320, top, low);
  c.rows(320, kScreen, ground, ground2);
  if (night) {
    for (int i = 0; i < 14; i++) {
      float x = 40 + (i * 137) % 390, y = 60 + (i * 71) % 170;
      c.circle(x, y, 1.6f + (std::sin(t * 1.5f + i * 2) + 1) * 0.9f, rgb(0xFFF3C4));
    }
  } else {
    for (int i = 0; i < 2; i++) {
      float x = std::fmod(t * 5 + i * 270, 560.0f) - 50, y = 150 + i * 42;
      c.ellipse(x, y, 34, 13, kWhite, 0, 0.8f);
      c.ellipse(x - 8, y - 10, 17, 14, kWhite, 0, 0.8f);
      c.ellipse(x + 12, y - 7, 13, 11, kWhite, 0, 0.8f);
    }
  }
  if (dino) {
    Color rock = night ? rgb(0x3A3560) : rgb(0xB48A86);
    Pt v[4] = {{18, 322}, {82, 208}, {122, 208}, {190, 322}};
    c.poly(v, 4, rock);
    c.ellipse(102, 208, 20, 6, rgb(0xFF7A45));
    c.capsule({98, 210}, {92, 240}, 6, 3, rgb(0xFF7A45));
    for (int i = 0; i < 3; i++) {
      float k = std::fmod(t * 0.25f + i / 3.0f, 1.0f);
      c.circle(102 + std::sin(k * 5 + i) * 8, 200 - k * 60, 6 + k * 12, night ? rgb(0x6E6A92) : rgb(0xE8DEDC), 0.8f * (1 - k));
    }
    c.ellipse(390, 330, 130, 52, hill);
  } else {
    c.ellipse(90, 332, 150, 48, hill);
    c.ellipse(385, 334, 140, 60, hill);
    const float xs[] = {52, 88, 388, 424};
    for (int i = 0; i < 4; i++) {
      Color stem = night ? rgb(0x2D5A50) : i % 2 ? rgb(0x7CC063) : rgb(0x5FA850);
      Color joint = night ? rgb(0x1F453F) : rgb(0x468A41);
      float sway = std::sin(t * 0.8f + i) * 3, x = xs[i];
      for (int k = 0; k < 5; k++) {
        float y = 326 - k * 42.0f, dx = sway * k / 4;
        c.capsule({x + dx, y}, {x + dx, y - 36}, 7, 7, stem);
        c.capsule({x + dx - 6, y}, {x + dx + 6, y}, 2, 2, joint);
        if (k > 1) {
          int d = (k + i) % 2 ? 1 : -1;
          c.ellipse(x + dx + d * 20, y - 14, 18, 6, stem, d * -25.0f);
        }
      }
    }
  }
  c.ellipse(kMid, 330, 260, 24, ground);
}

float petMouthY(const PetState& s) {
  bool adult = s.stage == Stage::Adult;
  if (s.species == Species::Panda) return s.stage == Stage::Baby ? -84 : adult ? -110 : -100;
  if (s.diet == Diet::Undecided) return -82;
  if (s.diet == Diet::Herbivore) return adult ? -85 : -71;
  return adult ? -113 : -81;
}
