// night_sky.h - the sleep screen: a moving night scene instead of numbers.
//
// Four full-colour scenes, ported from ascii.rest (scenes/, MIT licence), take
// turns, each for kSceneMinutes, in step with the wall clock:
//
//   aurora fjord   aurora curtains over a fjord, a cabin with its lamps lit
//   night coast    a lighthouse turning its beam under moonlit clouds
//   desert night   the milky way over a lone acacia, now and then a meteor
//   marine drive   Mumbai's bay at night: lamps, cars, ships, reflections
//
// Two single dim pixels in the bottom corners are status markers (colors.h):
//   bottom-left red     the fetcher reports a problem
//   bottom-right yellow test mode is on
//
// The scenes need the tickless kernel (README "Flicker"): on a stock kernel a
// lit, dim full-screen picture shows flashing lines. Brightness is the
// config's brightness_sleep. The fetcher's `moon` line isn't drawn: the
// scenes have their own moons.
//
// Also here: Hash() and kPi, shared with the cards (ambient.h, cards.h).
#pragma once

#include <cstdint>
#include <ctime>
#include <memory>
#include <vector>

#include "colors.h"
#include "display_file.h"
#include "led.h"
#include "scenes/aurora_fjord.h"
#include "scenes/desert_night.h"
#include "scenes/marine_drive.h"
#include "scenes/night_coast.h"

inline constexpr double kPi = 3.14159265358979323846;

// Deterministic pseudo-random numbers: the same input always gives the same
// output, so "random" things stay put.
inline uint32_t Hash(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
  return x;
}

inline constexpr int kSceneMinutes = 15;  // how long each scene stays before the next
inline constexpr double kSceneFps = 15;    // the scenes' own frame rate (frames repeat in between)

// The scenes in turn. Each is built the first time it's needed and then kept
// (desert night takes ~0.6 s on a Pi 4; the panel holds its last frame meanwhile).
class NightScenes {
 public:
  // Draw the scene for wall-clock `epoch` at animation time t (seconds, steady clock).
  void Draw(Canvas *c, double t, long long epoch) {
    const int which = (int)((epoch / (kSceneMinutes * 60)) % kCount);
    if (!scenes_[which]) scenes_[which] = Make(which);
    const long frame = (long)(t * kSceneFps);
    if (which != shown_ || frame != frame_) {  // a new frame is due: render it
      rgb_.resize(scene::kW * scene::kH * 3);
      scenes_[which]->Render(t, rgb_.data());
      scene::Downscale(rgb_.data(), c->width(), c->height(), &pixels_);
      shown_ = which, frame_ = frame;
    }
    const int W = c->width(), H = c->height();
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        const uint8_t *p = &pixels_[(y * W + x) * 3];
        c->SetPixel(x, y, p[0], p[1], p[2]);
      }
  }

 private:
  static constexpr int kCount = 4;
  static std::unique_ptr<scene::Scene> Make(int which) {
    switch (which) {
      case 0: return std::make_unique<scene::AuroraFjord>();
      case 1: return std::make_unique<scene::NightCoast>();
      case 2: return std::make_unique<scene::DesertNight>();
      default: return std::make_unique<scene::MarineDrive>();
    }
  }

  std::unique_ptr<scene::Scene> scenes_[kCount];
  std::vector<float> rgb_;       // the scene's own 200 x 100 colours
  std::vector<uint8_t> pixels_;  // shrunk to the panel, reused until the next frame
  int shown_ = -1;
  long frame_ = -1;
};

// Unobtrusive health/test markers: one dim pixel each, bottom corners.
inline void DrawSleepMarkers(Canvas *c, const Display &d) {
  const int W = c->width(), H = c->height();
  if (d.status != "ok") c->SetPixel(0, H - 1, kSleepError.r, kSleepError.g, kSleepError.b);
  if (!d.test_label.empty()) c->SetPixel(W - 1, H - 1, kSleepTest.r, kSleepTest.g, kSleepTest.b);
}

// The whole sleep screen at time t (seconds since start); `epoch` picks the scene.
inline void DrawNightSky(Canvas *c, const Display &d, double t, long long epoch, NightScenes *scenes) {
  scenes->Draw(c, t, epoch);
  DrawSleepMarkers(c, d);
}
