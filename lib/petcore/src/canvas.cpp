#include "canvas.h"

#include <algorithm>
#include <cmath>

using std::max;
using std::min;

static inline void blend(uint16_t& d, Color c, float a) {
  uint32_t k = uint32_t(a * 32 + 0.5f);
  if (!k) return;
  uint32_t f = (c | uint32_t(c) << 16) & 0x07E0F81F;
  uint32_t b = (d | uint32_t(d) << 16) & 0x07E0F81F;
  b = (b + (((f - b) * k) >> 5)) & 0x07E0F81F;
  d = uint16_t(b | b >> 16);
}

Color mix(Color a, Color b, float t) {
  blend(a, b, t < 0 ? 0 : t > 1 ? 1 : t);
  return a;
}

void Canvas::clipRows(float top, float bottom) {
  clipT_ = max(y0_, int(std::lround(top)));
  clipB_ = min(y1_, int(std::lround(bottom)));
}

// Fills a convex shape. span(y, l, r) gives its left/right edge at height y, or
// returns false when the shape isn't there. Four sub-rows give smooth edges.
template <class F>
void Canvas::fill(float top, float bottom, Color c, float alpha, F span) {
  int ya = max(clipT_, int(std::floor(top)));
  int yb = min(clipB_, int(std::ceil(bottom)));
  for (int y = ya; y < yb; y++) {
    float l[4], r[4];
    int n = 0;
    float outL = 1e9f, outR = -1e9f, inL = -1e9f, inR = 1e9f;
    for (int i = 0; i < 4; i++) {
      float a, b;
      if (!span(y + 0.125f + 0.25f * i, a, b) || b <= a) continue;
      l[n] = a; r[n] = b; n++;
      outL = min(outL, a); outR = max(outR, b);
      inL = max(inL, a); inR = min(inR, b);
    }
    if (!n) continue;
    int x0 = max(0, int(std::floor(outL))), x1 = min(kScreen, int(std::ceil(outR)));
    int s0 = x1, s1 = x1;  // solid middle part
    if (n == 4) {
      s0 = max(x0, int(std::ceil(max(inL, 0.0f))));
      s1 = min(x1, int(std::floor(min(inR, float(kScreen)))));
      if (s1 <= s0) s0 = s1 = x1;
    }
    uint16_t* row = buf_ + (y - y0_) * kScreen;
    auto edge = [&](int from, int to) {
      for (int x = from; x < to; x++) {
        float cov = 0;
        for (int i = 0; i < n; i++) {
          float w = min(r[i], x + 1.0f) - max(l[i], float(x));
          if (w > 0) cov += w;
        }
        blend(row[x], c, cov * 0.25f * alpha);
      }
    };
    edge(x0, s0);
    if (alpha >= 0.99f) std::fill(row + s0, row + s1, c);
    else for (int x = s0; x < s1; x++) blend(row[x], c, alpha);
    edge(s1, x1);
  }
}

void Canvas::rows(int top, int bottom, Color a, Color b) {
  // 565 has few shades, so dither with a 4x4 pattern to hide the steps.
  static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const float ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
  const float dr = (b >> 11) - ar, dg = ((b >> 5) & 63) - ag, db = (b & 31) - ab;
  for (int y = max(top, clipT_); y < min(bottom, clipB_); y++) {
    float t = float(y - top) / (bottom - top);
    uint16_t px[4];
    for (int i = 0; i < 4; i++) {
      float d = (bayer[y & 3][i] + 0.5f) / 16;
      px[i] = uint16_t(int(ar + dr * t + d) << 11 | int(ag + dg * t + d) << 5 | int(ab + db * t + d));
    }
    uint16_t* row = buf_ + (y - y0_) * kScreen;
    for (int x = 0; x < kScreen; x++) row[x] = px[x & 3];
  }
}

void Canvas::ellipse(float cx, float cy, float rx, float ry, Color c, float deg, float alpha) {
  if (rx <= 0.1f || ry <= 0.1f) return;
  float t = deg * 0.0174533f, cs = std::cos(t), sn = std::sin(t);
  float ia = 1 / (rx * rx), ib = 1 / (ry * ry);
  // A x^2 + 2B xy + C y^2 = 1
  float A = cs * cs * ia + sn * sn * ib, B = cs * sn * (ia - ib), C = sn * sn * ia + cs * cs * ib;
  float h = std::sqrt(rx * rx * sn * sn + ry * ry * cs * cs);
  float iA = 1 / A;
  fill(cy - h, cy + h, c, alpha, [=](float y, float& l, float& r) {
    y -= cy;
    float d = B * B * y * y - A * (C * y * y - 1);
    if (d <= 0) return false;
    d = std::sqrt(d) * iA;
    float m = cx - B * y * iA;
    l = m - d; r = m + d;
    return true;
  });
}

static bool polySpan(const Pt* p, int n, float y, float& l, float& r) {
  l = 1e9f; r = -1e9f;
  for (int i = 0; i < n; i++) {
    Pt a = p[i], b = p[(i + 1) % n];
    if ((a.y <= y) == (b.y <= y)) continue;
    float x = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y);
    l = min(l, x); r = max(r, x);
  }
  return r > l;
}

void Canvas::poly(const Pt* p, int n, Color c, float alpha) {
  float t = 1e9f, b = -1e9f;
  for (int i = 0; i < n; i++) { t = min(t, p[i].y); b = max(b, p[i].y); }
  fill(t, b, c, alpha, [=](float y, float& l, float& r) { return polySpan(p, n, y, l, r); });
}

void Canvas::capsule(Pt a, Pt b, float ra, float rb, Color c, float alpha) {
  float top = min(a.y - ra, b.y - rb), bot = max(a.y + ra, b.y + rb);
  if (bot <= clipT_ || top >= clipB_) return;
  float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
  if (len < 0.01f) { circle(a.x, a.y, max(ra, rb), c, alpha); return; }
  float nx = -dy / len, ny = dx / len;
  Pt q[4] = {{a.x + nx * ra, a.y + ny * ra}, {b.x + nx * rb, b.y + ny * rb},
             {b.x - nx * rb, b.y - ny * rb}, {a.x - nx * ra, a.y - ny * ra}};
  fill(top, bot, c, alpha, [&](float y, float& l, float& r) {
    polySpan(q, 4, y, l, r);
    auto disc = [&](Pt p, float rad) {
      float d = rad * rad - (y - p.y) * (y - p.y);
      if (d <= 0) return;
      d = std::sqrt(d);
      l = min(l, p.x - d); r = max(r, p.x + d);
    };
    disc(a, ra); disc(b, rb);
    return r > l;
  });
}

void Canvas::rrect(float x, float y, float w, float h, float rad, Color c, float alpha) {
  rad = min(rad, min(w, h) / 2);
  fill(y, y + h, c, alpha, [=](float py, float& l, float& r) {
    if (py < y || py > y + h) return false;
    float d = max(y + rad - py, py - (y + h - rad)), in = 0;
    if (d > 0) in = rad - std::sqrt(max(0.0f, rad * rad - d * d));
    l = x + in; r = x + w - in;
    return true;
  });
}

void Canvas::curve(Pt a, Pt k, Pt b, float thick, Color c) {
  constexpr int N = 8;
  Pt prev = a;
  for (int i = 1; i <= N; i++) {
    float t = float(i) / N, u = 1 - t;
    Pt p = {u * u * a.x + 2 * u * t * k.x + t * t * b.x, u * u * a.y + 2 * u * t * k.y + t * t * b.y};
    capsule(prev, p, thick / 2, thick / 2, c);
    prev = p;
  }
}

// --- Font: strokes on a 4x6 grid, "xy" digit pairs, spaces lift the pen. ---
static const char* glyph(char ch) {
  if (ch >= 'a' && ch <= 'z') ch -= 32;
  static const char* const az[26] = {
      "0602204246 0444", "06003041423303 3344453606", "4130100105163645", "06002030414536 3606",
      "40000646 0333", "400006 0333", "41301001051636454323", "0006 4046 0343", "2026",
      "4045361605", "0006 4003 0346", "000646", "0600234046", "06004640",
      "103041453616050110", "06003041423303", "103041453616050110 2446", "06003041423303 2346",
      "413010010213334445361605", "0040 2026", "000516364540", "002640", "0016233640",
      "0046 4006", "002340 2326", "00400646"};
  static const char* const num[10] = {
      "103041453616050110", "112026", "01103041420646", "01103041423313 334445361605", "36300444",
      "400002324345361605", "4130100105163645443303", "004016",
      "103041423313020110 1304051636454433", "0516364541301001021343"};
  if (ch >= 'A' && ch <= 'Z') return az[ch - 'A'];
  if (ch >= '0' && ch <= '9') return num[ch - '0'];
  switch (ch) {
    case '!': return "2024 2626";
    case '?': return "01103041422324 2626";
    case '.': return "2626";
    case ',': return "2617";
    case '-': return "1333";
    case '\'': return "2021";
    case '+': return "0444 2226";
    case ':': return "2222 2525";
  }
  return nullptr;
}

static void extent(const char* g, int& lo, int& hi) {
  lo = 9; hi = 0;
  for (; *g; g += 2) {
    if (*g == ' ') g++;
    lo = min(lo, g[0] - '0'); hi = max(hi, g[0] - '0');
  }
}

static float advance(char ch) {
  const char* g = glyph(ch);
  if (!g) return 3;
  int lo, hi;
  extent(g, lo, hi);
  return hi - lo + 2.1f;
}

float Canvas::textWidth(const char* s, float size) {
  float w = 0;
  for (; *s; s++) w += advance(*s);
  return max(0.0f, w - 2.1f) * size / 6;
}

void Canvas::text(const char* s, float cx, float y, float size, Color c, float weight) {
  float th = size * 0.085f * weight;
  if (y + size + th < clipT_ || y - th > clipB_) return;
  float u = size / 6, x = cx - textWidth(s, size) / 2;
  for (; *s; s++) {
    if (const char* g = glyph(*s)) {
      int lo, hi;
      extent(g, lo, hi);
      auto at = [&](const char* p) { return Pt{x + (p[0] - '0' - lo) * u, y + (p[1] - '0') * u}; };
      Pt prev = at(g);
      for (g += 2; *g; g += 2) {
        if (*g == ' ') { prev = at(++g); continue; }
        Pt p = at(g);
        capsule(prev, p, th, th, c);
        prev = p;
      }
    }
    x += advance(*s) * u;
  }
}
