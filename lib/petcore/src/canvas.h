// Tiny anti-aliased shape renderer for RGB565.
//
// A Canvas covers rows [y0, y1) of the 466x466 screen. The board draws the
// screen as several short strips from fast internal RAM; the emulator does the
// same, so both show identical pixels.
#pragma once
#include <cstdint>

constexpr int kScreen = 466;
constexpr float kMid = kScreen / 2.0f;

using Color = uint16_t;
constexpr Color rgb(uint32_t hex) {
  return Color(((hex >> 8) & 0xF800) | ((hex >> 5) & 0x07E0) | ((hex >> 3) & 0x001F));
}
Color mix(Color a, Color b, float t);  // t=0 -> a, t=1 -> b

struct Pt { float x, y; };

class Canvas {
 public:
  Canvas(uint16_t* buf, int y0, int y1) : buf_(buf), y0_(y0), y1_(y1), clipT_(y0), clipB_(y1) {}

  void clipRows(float top, float bottom);  // limit drawing to these rows
  void unclip() { clipT_ = y0_; clipB_ = y1_; }

  // alpha is 0..1 everywhere.
  void rows(int top, int bottom, Color a, Color b);  // vertical gradient
  void ellipse(float cx, float cy, float rx, float ry, Color c, float deg = 0, float alpha = 1);
  void circle(float cx, float cy, float r, Color c, float alpha = 1) { ellipse(cx, cy, r, r, c, 0, alpha); }
  void poly(const Pt* p, int n, Color c, float alpha = 1);  // convex only
  void tri(Pt a, Pt b, Pt d, Color c, float alpha = 1) { Pt p[3] = {a, b, d}; poly(p, 3, c, alpha); }
  void capsule(Pt a, Pt b, float ra, float rb, Color c, float alpha = 1);  // tapered thick line
  void rrect(float x, float y, float w, float h, float r, Color c, float alpha = 1);
  void curve(Pt a, Pt ctrl, Pt b, float thick, Color c);  // quadratic bezier stroke

  // Rounded stroke font, centred on cx. size = letter height in pixels.
  void text(const char* s, float cx, float y, float size, Color c, float weight = 1);
  static float textWidth(const char* s, float size);

 private:
  template <class F> void fill(float top, float bottom, Color c, float alpha, F span);
  uint16_t* buf_;
  int y0_, y1_, clipT_, clipB_;
};
