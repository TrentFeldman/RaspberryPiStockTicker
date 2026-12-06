// sim.cpp - draws the ticker's screens into images, no Pi or panel needed.
//
// Used by docs/screenshots.sh for the README pictures. It runs the ticker's
// real drawing code (ticker/src/screen.h) on an in-memory canvas, frame by
// frame as main.cpp does at 60 fps, and saves frames as PPM images in which
// every LED is a round dot, like the real panel.
//
//   sim DISPLAY_FILE OUT_PREFIX CLOCK FIRST COUNT STEP [FEATURED]
//
//   CLOCK     epoch the panel clock shows (also drives the OPENS/CLOSES countdown)
//   FIRST     first frame to save, then COUNT frames, one every STEP frames
//   FEATURED  market hours: which quote is on screen (default 0)
//
// Writes OUT_PREFIX-0000.ppm, OUT_PREFIX-0001.ppm, ...

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

#include "display_file.h"
#include "fonts.h"
#include "health.h"
#include "screen.h"

constexpr int kScale = 6;  // image pixels per LED

class MemCanvas : public rgb_matrix::Canvas {
 public:
  MemCanvas(int w, int h) : w_(w), h_(h), px_(w * h * 3) {}
  int width() const override { return w_; }
  int height() const override { return h_; }
  void SetPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) override {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    uint8_t *p = &px_[(y * w_ + x) * 3];
    p[0] = r, p[1] = g, p[2] = b;
  }
  void Clear() override { Fill(0, 0, 0); }
  void Fill(uint8_t r, uint8_t g, uint8_t b) override {
    for (size_t i = 0; i < px_.size(); i += 3) px_[i] = r, px_[i + 1] = g, px_[i + 2] = b;
  }

  // Each LED as a dot on the black panel face; unlit LEDs stay faintly visible
  // (lit ones add to that, so even the dimmest star is brighter than "off").
  bool SavePpm(const char *path) const {
    FILE *out = fopen(path, "wb");
    if (!out) return false;
    fprintf(out, "P6 %d %d 255\n", w_ * kScale, h_ * kScale);
    const int kUnlit = 16;
    const double c = (kScale - 1) / 2.0, r2 = (kScale / 2.0 - 0.4) * (kScale / 2.0 - 0.4);
    for (int y = 0; y < h_ * kScale; ++y)
      for (int x = 0; x < w_ * kScale; ++x) {
        const double dx = x % kScale - c, dy = y % kScale - c;
        const uint8_t *p = &px_[((y / kScale) * w_ + x / kScale) * 3];
        const bool dot = dx * dx + dy * dy <= r2;
        for (int i = 0; i < 3; ++i) fputc(dot ? std::min(255, p[i] + kUnlit) : 0, out);
      }
    return fclose(out) == 0;
  }

 private:
  int w_, h_;
  std::vector<uint8_t> px_;
};

int main(int argc, char **argv) {
  if (argc < 7) {
    fprintf(stderr, "usage: %s DISPLAY_FILE OUT_PREFIX CLOCK FIRST COUNT STEP [FEATURED]\n", argv[0]);
    return 1;
  }
  Display d;
  std::string error;
  if (!LoadDisplay(argv[1], &d, &error)) {
    fprintf(stderr, "%s\n", error.c_str());
    return 1;
  }
  const int first = atoi(argv[4]), count = atoi(argv[5]), step = atoi(argv[6]);
  d.offset = atoll(argv[3]) - time(nullptr);  // the panel clock follows `offset` (as in test mode)

  FontCache cache;
  Fonts f;
  if (!ResolveFonts(LoadFontChoice(), &cache, &f)) return 1;
  MemCanvas c(128, 64);
  const Layout layout = Layout::For(f, c.height());
  Animation anim{StripScroller(c.width(), 2), ShootingStar()};  // 30 px/s at 60 fps, as on the Pi
  FrameInfo fr;
  fr.loaded = true;
  fr.featured = argc > 7 ? atoi(argv[7]) : 0;

  for (int i = 0, saved = 0; saved < count; ++i) {
    fr.secs = i / 60.0;
    fr.alt_phase = static_cast<long>(fr.secs / 3) % 2 == 0;
    fr.health = HealthText(d, true, time(nullptr), 0, fr.alt_phase);
    fr.frame = i;
    fr.epoch = atoll(argv[3]) + i / 60;  // cards follow the CLOCK argument
    c.Clear();
    DrawScreen(&c, f, layout, d, fr, &anim);
    if (i < first || (i - first) % step) continue;
    char path[1024];
    snprintf(path, sizeof(path), "%s-%04d.ppm", argv[2], saved++);
    if (!c.SavePpm(path)) {
      perror(path);
      return 1;
    }
  }
  return 0;
}
