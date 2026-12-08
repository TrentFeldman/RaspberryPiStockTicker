// display_file.h - reading display.txt, the fetcher's instructions for the panel.
//
// The fetcher (fetcher/src/display_file.py) writes the file; this is the
// reading side. It's plain text, one setting per line; lines starting with #
// are comments. Example (market hours):
//
//   updated 1790455209           epoch of the last successful quote refresh (drives STALE)
//   mode market                  market | after | pre | weekend | overnight | sleep
//   brightness 70                1-100, applied live
//   status ok                    or: status error <short message>
//   moon 0.43                    moon phase 0 new .. 0.5 full .. 1 (sleep screen)
//   test Mon 10:00               only while test mode is on
//   rotate 6                     seconds per stock turn
//   event close 1790625600       countdown target: today's close, or the next open
//   offset 172800                test mode: pretend minus real seconds (the clock follows it)
//   account 12345.67 98.76 0.80 value, change $, change % ("na" if unknown)
//   quote NVDA 118.02 6.21 chg=6.90 lo=111.80 hi=118.30 big=1 turn=298409335
//         name price  change%  then optional key=value stats:
//           chg prev open lo hi ylo yhi halted
//           big=1   a big mover (gold frame)      turn=N  shown during turn N
//   weather {label}Today {hot}93{label}/{mild}68F
//                                one line per weather item for the strip (off hours);
//                                {name} switches colour (names: colors.h WeatherColor)
//
// Cards (full-screen extras, cards.h): "cards CYCLE SPAN name ...", then each
// listed card's data lines: chart, tiles, gainers, losers, book, vol,
// earnings, week, futures, departures, curve, wxnow, wxday, sun, orbit,
// track. Their format is documented once, in fetcher/src/display_file.py.
//
// Unknown lines and keys are ignored, so the fetcher can add things without
// breaking an older ticker. DisplayWatcher re-reads the file whenever it
// changes.
#pragma once

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

// One `quote` line.
struct Quote {
  std::string sym;    // "AAPL", "BRK.B"
  double price;
  double change_pct;  // today's change in %
  // Optional stats for the full-screen view (see the list above).
  std::map<std::string, double> stats;
  long long turn = -1;  // market hours: the turn this stock was picked for (-1 = none)
  bool text_only = false;  // strip only: not a price, just `sym` as (colour-tagged) text: the weather

  bool Has(const char *k) const { return stats.count(k) > 0; }
  // The stat's value, or 0 if it's missing.
  double Get(const char *k) const { auto it = stats.find(k); return it == stats.end() ? 0 : it->second; }
};

// A "label:value" pair (sector tile, mover, holding's P&L).
struct Named {
  std::string name;
  double value = 0;
};

// One day of weather for the cards: temperatures with their colour names.
struct WeatherDay {
  std::string label, icon;  // "Sat"; sun partly cloud fog rain snow storm
  int hi = 0, lo = 0, rain = 0;
  std::string hi_band, lo_band;
};

// Everything parsed from display.txt.
struct Display {
  long updated = 0;
  std::string mode = "market";
  int brightness = 0;  // 0 = not specified
  std::string status = "ok";
  bool has_account = false;
  double account = 0;
  bool account_change_known = false;
  double account_change = 0, account_pct = 0;
  std::vector<Quote> quotes;
  double moon = 0;         // moon phase 0..1 (sleep screen)
  std::string test_label;  // non-empty while the fetcher's test mode is on
  double rotate = 0;       // seconds per stock turn (0 = none given: 5)
  std::string event_kind;  // "open" or "close": the countdown's target...
  long long event_at = 0;  // ...and its epoch (0 = unknown)
  long long offset = 0;    // test mode: pretend minus real seconds (the clock follows it)
  std::vector<std::string> weather;  // strip text items ("{mild}68F {sun}Sunny", ...), after the quotes

  // Cards (see fetcher/src/display_file.py for each line).
  int card_cycle = 0, card_span = 0;  // seconds
  std::vector<std::string> cards;     // names, in turn order
  std::string chart_name;             // chart: one symbol's session so far
  double chart_prev = 0;
  long long chart_open = 0, chart_close = 0;
  std::vector<double> chart;          // a price per LED column; NAN = not sampled
  std::vector<Named> tiles, gainers, losers, book;
  double book_total = 0;
  std::vector<double> vol;            // VIX, VIX change %, IV rank %, IV30, HV30
  std::vector<std::vector<std::string>> earnings;  // {name, "BTO"/"AMC", change % or "na"}
  std::string week_monday;            // "2026-12-07"
  std::vector<std::vector<std::string>> week;      // Mon..Fri: "NAME:a" / ":p" / ":$"
  std::vector<std::vector<std::string>> futures;   // {label, price, change %}
  std::vector<std::pair<std::string, long long>> departures;  // label ("_" = space), epoch (0: a joke)
  std::vector<double> curve;          // 11 yields today, then 11 the day before
  std::string wx_unit, wx_desc;
  int wx_temp = 0;                    // the temperature now...
  std::string wx_temp_band;           // ...and its colour name
  WeatherDay wx_now;                  // the sky now; today's high, low, rain chance
  std::vector<WeatherDay> wx_days;
  long long sunrise = 0, sunset = 0;
  long long orbit_t0 = 0, orbit_step = 60;
  std::vector<std::pair<double, double>> orbit, track;  // lat, lon
};

// "a:b:c" -> {"a", "b", "c"}.
inline std::vector<std::string> SplitOn(const std::string &s, char sep) {
  std::vector<std::string> out;
  size_t start = 0;
  for (size_t i = 0; i <= s.size(); ++i)
    if (i == s.size() || s[i] == sep) out.push_back(s.substr(start, i - start)), start = i + 1;
  return out;
}

// "72:warm" -> 72 and "warm".
inline void ParseTemp(const std::string &tok, int *t, std::string *band) {
  const std::vector<std::string> p = SplitOn(tok, ':');
  *t = atoi(p[0].c_str());
  *band = p.size() > 1 ? p[1] : "value";
}

// The card lines (keys listed above); false if `key` isn't one of them.
inline bool ParseCardLine(const std::string &key, std::istringstream &ss, Display *d) {
  std::string tok;
  auto named = [&](std::vector<Named> *out) {
    while (ss >> tok) {
      const size_t colon = tok.rfind(':');
      if (colon != std::string::npos) out->push_back({tok.substr(0, colon), atof(tok.c_str() + colon + 1)});
    }
  };
  auto latlon = [&](std::vector<std::pair<double, double>> *out) {
    while (ss >> tok) {
      const std::vector<std::string> p = SplitOn(tok, ',');
      if (p.size() == 2) out->push_back({atof(p[0].c_str()), atof(p[1].c_str())});
    }
  };
  if (key == "cards") {
    ss >> d->card_cycle >> d->card_span;
    while (ss >> tok) d->cards.push_back(tok);
  } else if (key == "chart") {
    ss >> d->chart_name >> d->chart_prev >> d->chart_open >> d->chart_close;
    while (ss >> tok) d->chart.push_back(tok == "-" ? NAN : atof(tok.c_str()));
  } else if (key == "tiles") {
    named(&d->tiles);
  } else if (key == "gainers") {
    named(&d->gainers);
  } else if (key == "losers") {
    named(&d->losers);
  } else if (key == "book") {
    ss >> d->book_total;
    named(&d->book);
  } else if (key == "vol") {
    double v;
    while (ss >> v) d->vol.push_back(v);
  } else if (key == "earnings" || key == "futures") {
    while (ss >> tok) (key == "earnings" ? d->earnings : d->futures).push_back(SplitOn(tok, ':'));
  } else if (key == "week") {
    ss >> d->week_monday;
    while (ss >> tok) d->week.push_back(tok == "-" ? std::vector<std::string>{} : SplitOn(tok, ','));
  } else if (key == "departures") {
    while (ss >> tok) {
      const size_t colon = tok.rfind(':');
      if (colon == std::string::npos) continue;
      std::string label = tok.substr(0, colon);
      for (char &ch : label) if (ch == '_') ch = ' ';
      d->departures.push_back({label, atoll(tok.c_str() + colon + 1)});
    }
  } else if (key == "curve") {
    double v;
    while (ss >> v) d->curve.push_back(v);
  } else if (key == "wxnow") {
    std::string now, hi, lo;
    ss >> d->wx_unit >> now >> d->wx_now.icon >> hi >> lo >> d->wx_now.rain;
    ParseTemp(now, &d->wx_temp, &d->wx_temp_band);
    ParseTemp(hi, &d->wx_now.hi, &d->wx_now.hi_band);
    ParseTemp(lo, &d->wx_now.lo, &d->wx_now.lo_band);
    std::getline(ss, d->wx_desc);
    d->wx_desc.erase(0, d->wx_desc.find_first_not_of(' '));
  } else if (key == "wxday") {
    WeatherDay w;
    std::string hi, lo;
    ss >> w.label >> w.icon >> hi >> lo >> w.rain;
    ParseTemp(hi, &w.hi, &w.hi_band);
    ParseTemp(lo, &w.lo, &w.lo_band);
    d->wx_days.push_back(w);
  } else if (key == "sun") {
    ss >> d->sunrise >> d->sunset;
  } else if (key == "orbit") {
    ss >> d->orbit_t0 >> d->orbit_step;
    latlon(&d->orbit);
  } else if (key == "track") {
    latlon(&d->track);
  } else {
    return false;
  }
  return true;
}

// Modes that show the account value on top and the scrolling strip below.
inline bool IsAccountMode(const std::string &mode) {
  return mode == "after" || mode == "pre" || mode == "weekend" || mode == "overnight";
}

// "12.5" -> 12.5. False for "na", junk, or infinity/NaN.
inline bool ParseNumber(const std::string &s, double *out) {
  if (s == "na") return false;
  char *end = nullptr;
  *out = strtod(s.c_str(), &end);
  return end && *end == '\0' && std::isfinite(*out);
}

// Reads the whole file into *out. Returns false (with a reason in *error) only
// if the file can't be read at all; a malformed line is skipped, so a
// partially odd file still shows something.
inline bool LoadDisplay(const std::string &path, Display *out, std::string *error) {
  std::ifstream in(path);
  if (!in) {
    *error = std::string("can't read ") + path + ": " + strerror(errno);
    return false;
  }
  Display d;
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream ss(line);
    std::string key;
    ss >> key;
    if (key == "updated") {
      ss >> d.updated;
    } else if (key == "mode") {
      ss >> d.mode;
    } else if (key == "brightness") {
      ss >> d.brightness;
    } else if (key == "status") {
      std::string kind;
      ss >> kind;
      if (kind == "ok") {
        d.status = "ok";
      } else {  // "status error <message>": keep the message
        std::getline(ss, d.status);
        d.status.erase(0, d.status.find_first_not_of(' '));
        if (d.status.empty()) d.status = "error";
      }
    } else if (key == "account") {
      std::string v, c, p;
      ss >> v >> c >> p;
      if (ParseNumber(v, &d.account)) {
        d.has_account = true;
        d.account_change_known = ParseNumber(c, &d.account_change) && ParseNumber(p, &d.account_pct);
      }
    } else if (key == "quote") {
      Quote q;
      std::string price, pct, extra;
      ss >> q.sym >> price >> pct;
      if (q.sym.empty() || !ParseNumber(price, &q.price) || !ParseNumber(pct, &q.change_pct)) continue;
      while (ss >> extra) {  // key=value stats; unknown keys are kept but unused
        const size_t eq = extra.find('=');
        double v;
        if (eq == std::string::npos) continue;
        if (extra.compare(0, eq, "turn") == 0) q.turn = strtoll(extra.c_str() + eq + 1, nullptr, 10);
        else if (ParseNumber(extra.substr(eq + 1), &v)) q.stats[extra.substr(0, eq)] = v;
      }
      d.quotes.push_back(q);
    } else if (key == "weather") {
      std::string w;
      std::getline(ss, w);
      w.erase(0, w.find_first_not_of(' '));
      if (!w.empty()) d.weather.push_back(w);
    } else if (key == "moon") {
      ss >> d.moon;
    } else if (key == "rotate") {
      ss >> d.rotate;
    } else if (key == "event") {
      ss >> d.event_kind >> d.event_at;
    } else if (key == "offset") {
      ss >> d.offset;
    } else if (key == "test") {
      std::getline(ss, d.test_label);
      d.test_label.erase(0, d.test_label.find_first_not_of(' '));
    } else {
      ParseCardLine(key, ss, &d);
    }
  }
  if (d.card_cycle <= 0 || d.card_span <= 0) d.cards.clear();  // no usable timing: no cards
  *out = d;
  return true;
}

// The file's modification time in nanoseconds (0 if it doesn't exist).
// Nanoseconds, not seconds: the fetcher can rewrite the file twice within one
// second (a just-fetched quote right after another update), and both must
// be noticed.
inline long long FileMtime(const std::string &path) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0) return 0;
  return st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
}

// Keeps a Display up to date with the file: re-reads it when it changes.
// If the file becomes unreadable, loaded() turns false (the panel shows
// NO DATA with the reason) until it can be read again.
class DisplayWatcher {
 public:
  explicit DisplayWatcher(const std::string &path) : path_(path) {}

  // The first read, at start-up. Failing isn't fatal: we keep checking.
  void Start(Display *d) {
    mtime_ = FileMtime(path_);
    loaded_ = LoadDisplay(path_, d, &error_);
    if (!loaded_) fprintf(stderr, "%s; will keep checking.\n", error_.c_str());
  }

  // Re-read the file if it changed since the last good read (or has been
  // unreadable). On a failed read *d keeps its previous content.
  void Poll(Display *d) {
    const long long m = FileMtime(path_);
    if (m == mtime_ && loaded_) return;
    Display fresh;
    if (LoadDisplay(path_, &fresh, &error_)) {
      if (!loaded_) fprintf(stderr, "display file readable again\n");
      *d = fresh;
      loaded_ = true;
      mtime_ = m;
    } else if (loaded_) {  // report it once, not every second
      fprintf(stderr, "%s\n", error_.c_str());
      loaded_ = false;
    }
  }

  bool loaded() const { return loaded_; }
  const std::string &error() const { return error_; }  // why it couldn't be read

 private:
  std::string path_;
  long long mtime_ = 0;  // FileMtime at the last good read
  bool loaded_ = false;
  std::string error_;
};
