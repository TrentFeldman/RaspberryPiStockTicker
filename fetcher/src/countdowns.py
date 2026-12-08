"""The departures board's countdowns (cards.py puts them in display.txt).

Each source is a function (fetcher, now) -> [(NAME, when), ...]; countdowns()
merges them: each NAME once, at its next time, soonest first, then the JOKES
(epoch 0: the board makes their time up, cards.h). NAME: up to 9 letters,
digits or spaces. To add one: write a source and list it in SOURCES; a plain
date needs no code, just a line in config.toml [countdowns].

Market dates follow the NYSE calendar worked out below (holidays, 13:00 early
closes). ponytail: by rule; one-off closures (a day of mourning) aren't known.
The economic releases are typed in from the official calendars (RELEASES):
add the next year's every December, or those names drop off the board.
"""

from __future__ import annotations

from datetime import date, datetime, timedelta, timezone
from datetime import time as dtime
from functools import lru_cache

from .quotes import display_name
from .schedule import SYNODIC_MONTH, moon_phase
from .sessions import departures

DAY = timedelta(days=1)
JOKES = ("DOOMSDAY", "RETIRE", "MARGIN")

# From federalreserve.gov, bls.gov and bea.gov (Dec 2026), "time days...".
# FOMC: decision days (Oct 26-27 2027 is a strategy meeting, no decision).
RELEASES = {
    "FOMC": ("14:00", "2026-12-09 2027-01-27 2027-03-17 2027-04-28 2027-06-09 2027-07-28 2027-09-15 2027-11-17"),
    "CPI": ("08:30", "2026-12-10 2027-01-13 2027-02-11 2027-03-10 2027-04-13 2027-05-12 2027-06-10 2027-07-14"
                     " 2027-08-11 2027-09-14 2027-10-14 2027-11-10 2027-12-10"),
    "JOBS": ("08:30", "2027-01-08 2027-02-05 2027-03-05 2027-04-02 2027-05-07 2027-06-04 2027-07-02 2027-08-06"
                      " 2027-09-03 2027-10-08 2027-11-05 2027-12-03"),
    "GDP": ("08:30", "2027-01-28 2027-04-29 2027-07-29 2027-10-28"),  # the advance estimates
}


# --- the calendar ----------------------------------------------------------------

def month_end(y: int, m: int) -> date:
    return date(y + m // 12, m % 12 + 1, 1) - DAY


def nth_weekday(y: int, m: int, weekday: int, n: int) -> date:
    """The n-th `weekday` (0 = Monday) of the month; n = -1: the last one."""
    if n < 0:
        last = month_end(y, m)
        return last - timedelta(days=(last.weekday() - weekday) % 7)
    first = date(y, m, 1)
    return first + timedelta(days=(weekday - first.weekday()) % 7 + 7 * (n - 1))


def easter(y: int) -> date:
    """Easter Sunday (the anonymous Gregorian algorithm)."""
    a, b, c = y % 19, y // 100, y % 100
    h = (19 * a + b - b // 4 - (b - (b + 8) // 25 + 1) // 3 + 15) % 30
    l = (32 + 2 * (b % 4) + 2 * (c // 4) - h - c % 4) % 7
    n = h + l - 7 * ((a + 11 * h + 22 * l) // 451) + 114
    return date(y, n // 31, n % 31 + 1)


def _observed(d: date) -> date:
    """A holiday on a Saturday is taken the Friday before; on a Sunday, the Monday after."""
    return d + timedelta(days={5: -1, 6: 1}.get(d.weekday(), 0))


@lru_cache(maxsize=8)
def market_holidays(y: int) -> frozenset[date]:
    """The NYSE's full closures in year y."""
    days = {nth_weekday(y, 1, 0, 3), nth_weekday(y, 2, 0, 3), easter(y) - 2 * DAY, nth_weekday(y, 5, 0, -1),
            _observed(date(y, 6, 19)), _observed(date(y, 7, 4)), nth_weekday(y, 9, 0, 1),
            nth_weekday(y, 11, 3, 4), _observed(date(y, 12, 25))}
    if date(y, 1, 1).weekday() != 5:  # New Year's Day on a Saturday isn't made up
        days.add(_observed(date(y, 1, 1)))
    return frozenset(days)


def is_trading_day(d: date) -> bool:
    return d.weekday() < 5 and d not in market_holidays(d.year)


def half_days(y: int) -> set[date]:
    """13:00 early closes: July 3, the day after Thanksgiving, Christmas Eve (if trading days)."""
    return {d for d in (date(y, 7, 3), nth_weekday(y, 11, 3, 4) + DAY, date(y, 12, 24)) if is_trading_day(d)}


def trading_day_by(d: date) -> date:
    """d, or the last trading day before it if the market is shut on d."""
    while not is_trading_day(d):
        d -= DAY
    return d


def _months(local: datetime, n: int):
    """(year, month): local's month and the n - 1 after it."""
    for i in range(n):
        yield local.year + (local.month - 1 + i) // 12, (local.month - 1 + i) % 12 + 1


# Equinoxes and solstices: Meeus's mean formulas (Astronomical Algorithms, table
# 27.B), within an hour of the real moment for centuries around 2000.
_SEASONS = (("EQUINOX", (2451623.80984, 365242.37404, 0.05169, -0.00411, -0.00057)),
            ("SOLSTICE", (2451716.56767, 365241.62603, 0.00325, 0.00888, -0.00030)),
            ("EQUINOX", (2451810.21715, 365242.01767, -0.11575, 0.00337, 0.00078)),
            ("SOLSTICE", (2451900.05952, 365242.74049, -0.06223, -0.00823, 0.00032)))


def _seasons(y: int):
    t = (y - 2000) / 1000
    for name, k in _SEASONS:
        jd = sum(c * t ** i for i, c in enumerate(k))
        yield name, datetime.fromtimestamp((jd - 2440587.5) * 86400, timezone.utc)


# --- the sources -------------------------------------------------------------------

def _sessions(f, now):
    """OVERNIGHT, PREMARKET, OPEN, CLOSE, AH CLOSE (from tastytrade's sessions)."""
    return departures(now, f.session_eff if f.pretending else f.session_info, f.cfg.tz, n=99)


def _market(f, now):
    """OPEX, MONTH END, QTR END, VIX EXP, ES ROLL, HOLIDAY, HALF DAY, SANTA,
    SELL MAY, WEEKEND, NEW YEAR."""
    tz, local = f.cfg.tz, now.astimezone(f.cfg.tz)
    at = lambda d, h=0, m=0: datetime.combine(d, dtime(h, m), tzinfo=tz)
    close = lambda d: at(d, 13 if d in half_days(d.year) else 16)
    months = list(_months(local, 13))
    years = (local.year, local.year + 1)
    out = [("OPEX", close(trading_day_by(nth_weekday(y, m, 4, 3)))) for y, m in months]
    out += [("MONTH END", close(trading_day_by(month_end(y, m)))) for y, m in months]
    out += [("QTR END", close(trading_day_by(month_end(y, m)))) for y, m in months if m % 3 == 0]
    # VIX futures settle 30 days before the next month's SPX expiry (Cboe's rule).
    out += [("VIX EXP", at(trading_day_by(trading_day_by(nth_weekday(y, m, 4, 3)) - 30 * DAY), 9, 30))
            for y, m in months[1:]]
    # S&P futures roll: 8 days before the quarterly expiry.
    out += [("ES ROLL", at(nth_weekday(y, m, 4, 3) - 8 * DAY, 9, 30)) for y, m in months if m % 3 == 0]
    out += [("HOLIDAY", at(d)) for y in years for d in market_holidays(y)]
    out += [("HALF DAY", at(d, 13)) for y in years for d in half_days(y)]
    for y in years:  # the Santa Claus rally: the year's last 5 trading days (and the next year's first 2)
        d = trading_day_by(date(y, 12, 31))
        for _ in range(4):
            d = trading_day_by(d - DAY)
        out += [("SANTA", at(d, 9, 30)), ("SELL MAY", at(date(y, 5, 1))), ("NEW YEAR", at(date(y + 1, 1, 1)))]
    for week in (0, 7):  # the week's last trading day, when after-hours ends
        fri = local.date() + timedelta(days=4 - local.weekday() + week)
        d = trading_day_by(fri)
        if d > fri - 5 * DAY:
            out.append(("WEEKEND", at(d, 17 if d in half_days(d.year) else 20)))
    return out


def _releases(f, now):
    """FOMC, CPI, JOBS, GDP (RELEASES)."""
    return [(name, datetime.fromisoformat(f"{d}T{hhmm}").replace(tzinfo=f.cfg.tz))
            for name, (hhmm, days) in RELEASES.items() for d in days.split()]


def _calendar(f, now):
    """DST, TAX DAY, holidays, PI DAY, SUPERBOWL, ELECTION, the seasons, FULL MOON, Y2K38."""
    tz, local = f.cfg.tz, now.astimezone(f.cfg.tz)
    at = lambda d, h=0, m=0, s=0: datetime.combine(d, dtime(h, m, s), tzinfo=tz)
    out = []
    for y in range(local.year, local.year + 3):
        tax = date(y, 4, 15)
        while tax.weekday() >= 5:
            tax += DAY
        out += [("DST", at(nth_weekday(y, 3, 6, 2), 2)), ("DST", at(nth_weekday(y, 11, 6, 1), 2)),  # US rule
                ("TAX DAY", at(tax)), ("HALLOWEEN", at(date(y, 10, 31))), ("THANKSGVG", at(nth_weekday(y, 11, 3, 4))),
                ("XMAS", at(date(y, 12, 25))), ("JULY 4TH", at(date(y, 7, 4))),
                ("PI DAY", at(date(y, 3, 14), 13, 59, 26)), ("SUPERBOWL", at(nth_weekday(y, 2, 6, 2), 18, 30))]
        if y % 2 == 0:  # the Tuesday after the first Monday in November
            out.append(("ELECTION", at(nth_weekday(y, 11, 0, 1) + DAY)))
        out += [(name, when.astimezone(tz)) for name, when in _seasons(y)]
    # ponytail: the average lunar month, so within about half a day.
    out.append(("FULL MOON", now + (0.5 - moon_phase(now)) % 1 * SYNODIC_MONTH * DAY))
    out.append(("Y2K38", datetime.fromtimestamp(2 ** 31, tz)))  # 32-bit Unix time runs out
    return out


def _ticker(f, now):
    """LUNCH (weekdays, noon), BEDTIME (the panel goes to sleep), WAKE UP."""
    tz, local = f.cfg.tz, now.astimezone(f.cfg.tz)
    days = [local.date() + i * DAY for i in range(4)]
    at = lambda d, t: datetime.combine(d, t, tzinfo=tz)
    return ([("LUNCH", at(d, dtime(12))) for d in days if d.weekday() < 5]
            + [("BEDTIME", at(d, f.cfg.sleep_start)) for d in days]
            + [("WAKE UP", at(d, f.cfg.night_end)) for d in days])


def _earnings(f, now):
    """Earnings ("NVDA ERN": 8:00 before the open, 16:00 after the close):
    holdings' in the next 14 days, and the 6 biggest of the rest of the
    watchlist in the next 7; holdings' ex-dividend dates ("KO XD", at the open)."""
    tz = f.cfg.tz
    held = {display_name(s) for s in f.book.held}
    watched = {display_name(s) for s in f.cfg.stocks} - held
    today = now.astimezone(tz).date()
    at = lambda day, h, m=0: datetime.combine(day, dtime(h, m), tzinfo=tz)
    reports = [(n, day, when) for day, reps in f.calendar.reports.items() for n, when in reps.items()]
    biggest = sorted({n for n, day, _ in reports if n in watched and day <= today + 7 * DAY},
                     key=lambda n: -f.calendar.cap.get(n, 0.0))[:6]
    out = [(f"{n[:5]} ERN", at(day, 8 if when == "BTO" else 16)) for n, day, when in reports
           if (n in held and day <= today + 14 * DAY) or (n in biggest and day <= today + 7 * DAY)]
    out += [(f"{n[:5]} XD", at(day, 9, 30)) for n, day in f.calendar.exdiv.items()
            if n in held and day <= today + 14 * DAY]
    return out


def _sun(f, now):
    """Today's SUNRISE and SUNSET (from the weather)."""
    sun = f.weather.sun
    return [(n, datetime.fromtimestamp(t, f.cfg.tz)) for n, t in zip(("SUNRISE", "SUNSET"), sun)] if sun else []


def _date(y: int, m: int, d: int) -> date | None:
    try:
        return date(y, m, d)
    except ValueError:  # Feb 29 in a common year
        return None


def _yours(f, now):
    """config.toml [countdowns] (parsed by config.py)."""
    local = now.astimezone(f.cfg.tz)
    out = []
    for name, kind, value, t in f.cfg.countdowns:
        if kind == "once":
            days = [value]
        elif kind == "yearly":
            days = [d for y in range(local.year, local.year + 5) if (d := _date(y, *value))]
        else:  # monthly; a weekend day moves back to the Friday (as paydays do)
            days = []
            for y, m in _months(local, 2):
                for n in value:  # 0: the last day; the 31st in a 30-day month: the 30th
                    d = (n and _date(y, m, n)) or month_end(y, m)
                    days.append(d - timedelta(days=max(0, d.weekday() - 4)))
        out += [(name, datetime.combine(d, t, tzinfo=f.cfg.tz)) for d in days]
    return out


SOURCES = (_sessions, _market, _releases, _calendar, _ticker, _earnings, _sun, _yours)


def countdowns(f, now: datetime) -> list[tuple[str, int]]:
    """(NAME, epoch) for the board: each name's next time, soonest first, then the jokes."""
    nxt: dict[str, datetime] = {}
    for source in SOURCES:
        for name, when in source(f, now):
            if when > now and (name not in nxt or when < nxt[name]):
                nxt[name] = when
    return [(n, round(t.timestamp())) for n, t in sorted(nxt.items(), key=lambda e: e[1])] + [(j, 0) for j in JOKES]
