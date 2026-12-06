// ambient.h - the cards without numbers, for evenings and weekends.
//
//   Life   Conway's Game of Life on 64 x 32 cells of 2 x 2 LEDs; newborn
//          cells are pale cyan, older ones settle into deep blue, dead ones
//          fade out. A new random start each time the card comes up.
//   Orbit  where the ISS is right now over a world map with the night side
//          shaded, and dots along its path for the next 90 minutes
//
// Life keeps state from frame to frame (it lives in screen.h's Animation).
// It advances at most once per frame, so drawing a card twice
// in one frame (during a slide) doesn't speed it up.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <vector>

#include "clock.h"
#include "colors.h"
#include "display_file.h"
#include "led.h"
#include "night_sky.h"
#include "world_map.h"

inline void FillRect(Canvas *c, int x0, int y0, int x1, int y1, const Color &col) {
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x) c->SetPixel(x, y, col.r, col.g, col.b);
}

inline Color Scale(const Color &c, double k) {
  return Color((uint8_t)std::lround(c.r * k), (uint8_t)std::lround(c.g * k), (uint8_t)std::lround(c.b * k));
}

class Life {
 public:
  // Advance (a generation every 8 frames) and draw. A fresh random start if
  // the card wasn't on screen a moment ago, or the colony died down.
  void Draw(Canvas *c, long frame) {
    if (frame - last_frame_ > 30 || alive_ < 40 || gen_ > 900) Seed(frame);
    if (frame != last_frame_ && frame % 8 == 0) Step();
    last_frame_ = frame;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        const int a = age_[y * W + x];
        Color col;
        if (a == 1) col = Color(150, 230, 255);           // just born
        else if (a > 1 && a < 6) col = Color(30, 150, 220);
        else if (a >= 6) col = Color(70, 50, 170);         // settled
        else if (a < 0) col = Color(12, 25 + 8 * a, 45 + 12 * a);  // fading out
        if (col.r | col.g | col.b) FillRect(c, 2 * x, 2 * y, 2 * x + 1, 2 * y + 1, col);
      }
  }

 private:
  static constexpr int W = 64, H = 32;
  void Seed(long frame) {
    uint32_t h = Hash((uint32_t)frame ^ (uint32_t)time(nullptr));
    for (int &a : age_) a = (h = Hash(h)) % 100 < 32 ? 1 : 0;
    gen_ = 0, alive_ = W * H;
  }
  void Step() {
    std::vector<int> next(W * H);
    alive_ = 0;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        int n = 0;
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx)
            if ((dx || dy) && age_[((y + dy + H) % H) * W + (x + dx + W) % W] > 0) ++n;
        const int a = age_[y * W + x];
        if (a > 0) next[y * W + x] = (n == 2 || n == 3) ? a + 1 : -1;
        else next[y * W + x] = n == 3 ? 1 : (a < 0 && a > -3 ? a - 1 : 0);
        alive_ += next[y * W + x] > 0;
      }
    age_.swap(next);
    ++gen_;
  }
  std::vector<int> age_ = std::vector<int>(W * H, 0);  // >0 alive (generations), <0 recently died
  long last_frame_ = -1000;
  int alive_ = 0, gen_ = 0;
};

// --- the ISS ----------------------------------------------------------------

// Map cell for a position (the map's top-left LED is at 2, 3).
inline int OrbitX(double lon) { return 2 + (int)std::lround((lon + 180) / 360 * (kWorldW - 1)); }
inline int OrbitY(double lat) { return 3 + (int)std::lround((90 - lat) / 180 * (kWorldH - 1)); }

// Is it night at this cell at time t? The sun is overhead at latitude
// `decl` (the season) and at the longitude where it's noon UTC-wise.
// ponytail: ignores the equation of time (the terminator can be ~1 degree off).
inline bool NightAt(int x, int y, double decl, double sun_lon) {
  const double lat = (90 - (y + 0.5) * 180.0 / kWorldH) * kPi / 180;
  const double lon = (-180 + (x + 0.5) * 360.0 / kWorldW) * kPi / 180;
  return std::sin(lat) * std::sin(decl) + std::cos(lat) * std::cos(decl) * std::cos(lon - sun_lon) < 0;
}

// The ISS's position now: between the fetcher's samples (a minute apart).
inline bool IssNow(const Display &d, double now, double *lat, double *lon) {
  if (d.orbit.empty()) return false;
  const double k = std::max(0.0, std::min((double)d.orbit.size() - 1, (now - d.orbit_t0) / std::max(1LL, d.orbit_step)));
  const size_t i = std::min(d.orbit.size() - 1, (size_t)k);
  const size_t j = std::min(d.orbit.size() - 1, i + 1);
  const double f = k - i;
  double dlon = d.orbit[j].second - d.orbit[i].second;
  if (dlon > 180) dlon -= 360;  // crossing the date line
  if (dlon < -180) dlon += 360;
  *lat = d.orbit[i].first + (d.orbit[j].first - d.orbit[i].first) * f;
  *lon = d.orbit[i].second + dlon * f;
  if (*lon > 180) *lon -= 360;
  if (*lon < -180) *lon += 360;
  return true;
}

inline void DrawOrbit(Canvas *c, const Display &d, double secs) {
  static long cached_minute = -1;
  static std::vector<char> night(kWorldW * kWorldH);
  const time_t now = EffNow(d);
  if (now / 60 != cached_minute) {  // the terminator moves slowly: once a minute
    cached_minute = now / 60;
    struct tm g;
    gmtime_r(&now, &g);
    const double decl = -23.44 * kPi / 180 * std::cos(2 * kPi / 365 * (g.tm_yday + 10));
    const double hours = g.tm_hour + g.tm_min / 60.0;
    const double sun_lon = -(hours - 12) * 15 * kPi / 180;
    for (int y = 0; y < kWorldH; ++y)
      for (int x = 0; x < kWorldW; ++x) night[y * kWorldW + x] = NightAt(x, y, decl, sun_lon);
  }
  const Color land(0, 110, 95), sea(0, 18, 40);
  for (int y = 0; y < kWorldH; ++y)
    for (int x = 0; x < kWorldW; ++x) {
      const bool dark = night[y * kWorldW + x];
      if (kWorld[y][x] == '#') {
        const Color col = dark ? Scale(land, 0.4) : land;
        c->SetPixel(2 + x, 3 + y, col.r, col.g, col.b);
      } else if (!dark) {
        c->SetPixel(2 + x, 3 + y, sea.r, sea.g, sea.b);
      }
    }
  for (const auto &p : d.track) c->SetPixel(OrbitX(p.second), OrbitY(p.first), 170, 170, 170);  // the next 90 min
  double lat, lon;
  if (!IssNow(d, (double)now, &lat, &lon)) return;
  const Color iss = std::fmod(secs, 1.0) < 0.6 ? kGold : Scale(kGold, 0.35);  // blinks once a second
  FillRect(c, OrbitX(lon) - 1, OrbitY(lat) - 1, OrbitX(lon) + 1, OrbitY(lat) + 1, iss);
}
