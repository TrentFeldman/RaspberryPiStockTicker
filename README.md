# hub75 LED stock ticker

A 128×64 HUB75 RGB LED panel on a Raspberry Pi 4. During market hours it shows live stock and ETF
quotes, one full screen at a time. Outside them it shows your tastytrade account value, with a
scrolling strip of overnight-tradable stocks and the weather. At night it shows a moving night scene.

Two programs share one text file:

- **fetcher** (Python 3.11+, stdlib only) polls the tastytrade API, wttr.in, the US Treasury and
  wheretheiss.at, and writes `ticker/display.txt`.
- **ticker** (C++) reads that file and draws it on the panel at about 60 fps.

Either one can be restarted without the other. [CODE_GUIDE.md](CODE_GUIDE.md) is a guided tour of the code.

![Market hours: one stock at a time, full screen, a new one every 6 s](docs/market.gif)

![After hours: the account value on top, a scrolling strip of overnight stocks and the weather below](docs/after.gif)

![Night: four moving scenes take turns, here the lighthouse on Night Coast](docs/sleep.gif)

![Cards: weather, forecast, daylight, Game of Life, the week ahead, futures, the ISS, departures, the yield curve, a chart, sector heatmap, top movers, today's book, the VIX dial, earnings](docs/cards.gif)

<sub>Drawn by the ticker's own code from the sample files in `ticker/samples/`, one dot per LED
(`bash docs/screenshots.sh` re-renders them; no Pi needed).</sub>

## Hardware

- **Panel:** P2.5 128×64, 1/32 scan. Column driver FM6565 (S-PWM), row driver TC7559 (shift-register
  row select, not A–E address lines). Mainline hzeller/rpi-rgb-led-matrix, Adafruit and most
  tutorials show **nothing** on this panel.
- **Driver library:** the S-PWM fork of rpi-rgb-led-matrix (see hzeller/rpi-rgb-led-matrix #1866),
  using the FM6373 profile:
  `--led-panel-type=fm6373 --led-spwm-row-addr-type=1 --led-spwm-scan=64 --led-spwm-data-layout=1 --led-spwm-register-config=2`
  (calibrate mode 2).
- **Adapter:** Seengreat RGB Matrix Adapter, regular pinout. It also powers the Pi.
- **Power:** a 5 V 4 A supply, shared by the Pi and the panel. That's enough for mostly-dark
  content, but not for full white at high brightness.
- **Cabling:** the ribbon goes into the panel's **input** socket (the arrows point away from it).
  S-PWM panels don't always flash at power-up, so no flash doesn't mean it isn't working.

## Modes

The mode is picked from the clock (America/New_York). Session times come from tastytrade's
market-sessions API, so holidays and early closes are handled automatically.
Stocks trade 23 hours a day (Nasdaq / NYSE Arca 23/5, since 2026-12-06): from 21:00 the evening
before a trading day until after-hours ends at 20:00. The account screens' label alternates with
that countdown: `CLOSES 2h55m` while trading, `OPENS 42m` in the 20:00–21:00 pause, `OPENS SUN`
over the weekend.

| Mode | When | Screen |
|---|---|---|
| `market` | regular session | one random stock full screen, 6 s each: price, change, day and 52-week ranges, open/gap |
| `pre` / `after` | 06:30 → open, close → 20:00 | account value, plus a strip of overnight stocks and weather |
| `weekend` | weekends and holidays, 06:30–20:00 | account value, plus a weather strip |
| `overnight` | 20:00–23:00 | account value, plus a weather strip (and overnight stocks while an overnight session runs); dimmed |
| `sleep` | 23:00–06:30 | a moving night scene, a new one every 15 min: aurora over a fjord, a lighthouse, the milky way over dunes, Mumbai's Marine Drive |

- **Cards:** full-screen extras take turns with the usual screen. Market hours: 4 stocks (24 s),
  then a card for 12 s. Other modes: the account and strip for 30 s, then a card for 15 s
  (`config.toml` `[rotation]` `home_sec`, `card_sec`). Each mode
  has its own list (`fetcher/src/cards.py`); a card without fresh data is skipped.

  | Mode | Cards, in order |
  |---|---|
  | `market` | chart (index ETFs, then holdings, one per round), sector heatmap, top movers, today's book, VIX dial, earnings today, yield curve |
  | `pre` | departures board, futures, earnings today, weather, VIX dial, yield curve |
  | `after` | chart of the day, today's book, top movers, sector heatmap, earnings, weather, departures, yield curve |
  | `overnight` | futures, weather, departures, 3-day forecast, ISS, the week ahead, yield curve |
  | `weekend` | weather, forecast, daylight arc (sunrise to sunset), Game of Life, the week ahead, futures, ISS, departures, yield curve |
- **Departures board:** split-flap countdowns, about 40 of them: the session changes; OPEX, VIX
  expiry, the ES roll, month and quarter end, market holidays and half days (NYSE calendar
  worked out in `countdowns.py`); FOMC, CPI, jobs and GDP days (typed in: add next year's each
  December); earnings (holdings, and the watchlist's biggest) and ex-dividend dates; sunrise,
  sunset, full moon, solstice, equinox, DST, holidays, the Super Bowl, the election, Y2K38; lunch
  and the panel's own bedtime; and three jokes: DOOMSDAY, RETIRE and MARGIN. Three rows load in,
  then one flips to the next every quarter of the card's time, top row first. Your own dates
  (birthday, payday, ...): `[countdowns]` in `fetcher/config.toml`.
- **Slides:** each new stock, card or account screen slides in from the right.
- **Random picks:** stocks are dealt from a shuffled deck, so none repeats until all have been shown.
- **Big movers:** a stock that moved ≥ `big_move_pct` gets marching gold lights round the panel and one extra turn.
- **Overnight prices:** overnight stocks use the bid/ask midpoint, because `last` and `mark` stay frozen overnight.
- **Weather:** colour-coded, from wttr.in (no API key). It's fetched only while the strip is on
  screen, at most every 30 min.
- **Health:** problems show on the panel in red: `! NO NETWORK 12m`, `STALE 12m`, `! AUTH`, `! QUOTES …`, `NO DATA`.

## Setup

1. Raspberry Pi OS 64-bit, timezone America/New_York. Install the tools:
   `sudo apt install git g++ make python3`.
2. Clone and build the S-PWM fork to `~/matrix-pwm-test`.
3. Put this repo next to it, e.g. `~/hub75` beside `~/matrix-pwm-test` (see below). All paths are
   relative to the repo; a library elsewhere needs `make RGB_DIR=/path/to/it`.
4. Run `make`, then `sudo ./calibrate`. Keys: `m` mode, arrows shift, `p` pattern, Enter saves
   `panel.conf`.
5. Create a tastytrade OAuth app with **only the `read` scope** (my.tastytrade.com → API → OAuth
   Applications), then create a grant.
6. Write `ticker/tastytrade.conf` with `chmod 600`:
   ```
   client_secret=…
   refresh_token=…
   ```
7. `python3 fetcher/fetcher.py --check` checks the credentials, the API, the symbols and the weather.
8. `sudo deploy/install.sh` builds, checks, and installs and starts the `hub75-fetcher` and
   `hub75-ticker` services and the network watchdog timer. Use `--uninstall` to remove them.
9. Optional: keep system logs across reboots, so an outage can be diagnosed after a restart:
   `sudo mkdir -p /var/log/journal && sudo systemctl restart systemd-journald`.

### Push to the Pi and build

Clone on the Pi (`git clone … ~/hub75`, then `git pull` to update), or push from another machine:

```bash
rsync -av --exclude=.git --exclude-from=.gitignore ./ pi@raspberrypi:hub75/
ssh pi@raspberrypi 'cd hub75 && make && cd fetcher && python3 -m unittest discover tests'
ssh -t pi@raspberrypi 'sudo hub75/deploy/install.sh'   # installs the new build and restarts
```

From Windows, convert line endings to LF first (`git config core.autocrlf input`), or the scripts
won't run.

## Configuration

Everything is in `fetcher/config.toml`, and every key is required:

- symbols, by sector;
- schedule times;
- brightness per mode;
- polling intervals;
- rotation speed;
- weather location and units.

Restart `hub75-fetcher` after editing it.

Fonts are BDF files, set per role (big, mid, small, strip) in `fonts.conf`. The layout adapts to the
font sizes. The bundled fonts are in `fonts/`, with their licences.

The night scenes are ported from [ascii.rest](https://ascii.rest) (MIT, by bas3line): the same
procedural colour, drawn as pixels instead of text. Their licence is in `ticker/src/scenes/`.

## API usage

- **Market hours:** one small quote request per 6 s turn, for the next stock only.
- **Off hours:** one request per strip refresh (every 1–2 min), plus the account value (every 2–10 min).
- **Sleep:** only the market calendar.
- **Errors:** they back off exponentially (up to 5 min). An auth failure pauses all tastytrade calls
  for 30 min, because repeated failed logins get your IP blocked for about 8 h.
- **Logs:** secrets are redacted from all log output.

## Operation

| Task | Command |
|---|---|
| Health overview | `./status.sh` |
| Log | `logs/fetcher.log` (rotating), or `journalctl -u hub75-fetcher`; network repairs: `/var/log/hub75-netwatch.log` |
| Test the API connection | `python3 fetcher/fetcher.py --check` |
| Dry run (prints the display file) | `python3 fetcher/fetcher.py --once` |
| Preview another time of day | `./pretend.sh "mon 10:00"` … `./pretend.sh off` (turns itself off after 30 min) |
| Show one card all the time (e.g. to check for flicker) | `./pretend.sh card orbit` … `./pretend.sh off` (names: `CARDS` in `fetcher/src/cards.py`) |
| Draw a sample without live data | stop `hub75-ticker`, then `sudo ticker/ticker --display=ticker/samples/after.txt --stale-after=0` |
| Unit tests | `cd fetcher && python3 -m unittest discover tests` |
| Ticker smoke test | `bash tests/ticker_samples.sh` (stop `hub75-ticker` first) |
| Network watchdog test | `bash tests/netwatch_test.sh` (no root, no network) |

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Panel dark, services running | Panel settings changed: re-run `calibrate`. |
| Scrambled or doubled image | Re-run `calibrate`. |
| `! NO NETWORK 12m` | The Pi can't resolve names or connect: Wi-Fi, router or DNS. After 10 min the network watchdog (`deploy/netwatch.sh`, a systemd timer set up by `install.sh`) restarts tailscaled (if installed) and reconnects Wi-Fi via NetworkManager, repeating every 10 min. It never reboots. What it did is in `/var/log/hub75-netwatch.log`. |
| `STALE` | No fresh quotes for 5 min, but the network is fine: the fetcher stopped or tastytrade is failing. Check `logs/fetcher.log`. |
| `! AUTH` | The grant was deleted or the secret regenerated: create a new grant. Don't restart in a loop; each start is a login attempt. |
| Every tastytrade request times out | The IP is blocked after failed logins (~8 h). Wait it out. |
| `! QUOTES HTTP 403` | REST quotes need a funded account. |
| Wrong mode | Check the Pi's timezone and NTP (`timedatectl`). |
| Flicker, random resets | Run `vcgencmd get_throttled`. `0x50005` means under-voltage: use a better supply or lower the brightness. |

**Flicker and glitch lines:** the Pi itself clocks the S-PWM chips, bit by bit, from a real-time
thread on CPU 3. Anything that interrupts that thread or starves the panel of power shows up as
flicker or a stray line. In order of what helps most (from the S-PWM fork's own guide):
1. **Power:** `vcgencmd get_throttled` must say `0x0`. Anything else means under-voltage, a classic
   cause of both symptoms; give the panel its own 5 V supply.
2. **Don't let kernel jobs cut in:** since kernel 6.12 ordinary tasks may interrupt even the
   top-priority refresh thread for up to 50 ms a second. `hub75-ticker.service` turns that off
   for CPU 3 (`fair_server/cpu3/runtime` = 0); on this Pi that took the thread from 25 forced
   pauses per 10 s to none.
3. **Keep CPUs 2–3 for the panel:** append
   `isolcpus=domain,managed_irq,2,3 nohz_full=2,3 rcu_nocbs=2,3 irqaffinity=0,1 idle=poll` to the
   single line in `/boot/firmware/cmdline.txt` and reboot. The ticker service is pinned to CPU 2;
   the library puts its refresh thread on CPU 3.
4. **A tickless kernel:** `nohz_full` and `rcu_nocbs` only work on a kernel built with
   `CONFIG_NO_HZ_FULL` ("Full dynticks") and `CONFIG_RCU_NOCB_CPU`. Raspberry Pi OS's kernel
   isn't, and ignores them without a word: if `/sys/devices/system/cpu/nohz_full` doesn't exist,
   the timer still interrupts the panel thread ~300 times a second (the CPU3 column of
   `grep arch_timer /proc/interrupts` keeps climbing). Each tick stalls the core 4–7 µs, enough
   for a faint flicker. **This is what finally fixed it on this Pi** (Pi 4, 6.18.65): the same
   kernel rebuilt with only those two options took CPU 3 from ~310 timer interrupts a second
   to ~55 (the panel's own between-frame timer). Recipe, cross-compiled on a PC with clang:
   fetch `raspberrypi/linux` at the commit in
   `/usr/share/doc/linux-image-$(uname -r)/changelog.Debian.gz`, copy `/boot/config-$(uname -r)`
   to `.config`, then `scripts/config --set-str LOCALVERSION -v8-nohz --disable NO_HZ_IDLE
   --enable NO_HZ_FULL --enable RCU_NOCB_CPU` and `make ARCH=arm64 LLVM=1 LOCALVERSION=
   olddefconfig Image modules`. Install the modules under `/usr/lib/modules` and the `Image` as
   `/boot/firmware/kernel8-nohz.img`; try it once with `kernel=kernel8-nohz.img` in
   `/boot/firmware/tryboot.txt` and `sudo reboot '0 tryboot'` (a power cycle brings back the stock
   kernel), then put that line in `config.txt`. `apt` kernel updates don't replace it: rebuild
   for security fixes, or delete the line to go back.
5. **No clock changes:** add `force_turbo=1` to `/boot/firmware/config.txt`, and at boot run
   `echo performance > /sys/devices/system/cpu/cpufreq/policy0/scaling_governor`.
6. **Tune the frame gap:** stop the service and run the ticker by hand with `--led-show-refresh`;
   raise `SPWM_END_OF_FRAME_EXTRA_ROW_CYCLES=N` (an environment variable) until the rate drops
   below 60 Hz, then step back one. Keep the value with `Environment=` in `hub75-ticker.service`.

**One CPU core at 100%:** that's the refresh thread on CPU 3, and it's by design: the panel has no
clock of its own, so the Pi drives it continuously. Sending one 128×64 frame takes the whole
1/60 s, so there's no idle time to give back (`--led-no-busy-waiting` measured no difference), and
it can't be spread over threads: it's one serial stream on one set of pins. The drawing itself
(CPU 2) measured 1.5%.

## Disclaimer

This is a hobby project and not affiliated with tastytrade. It only reads data, and never places orders.
