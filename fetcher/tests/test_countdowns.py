import dataclasses
import re
import unittest
from datetime import date, datetime
from datetime import time as dtime
from types import SimpleNamespace

from helpers import CFG, et, week_info
from src import countdowns as cd
from src.app import Fetcher
from src.config import _parse_countdown
from src.credentials import Credentials


def at(name, now, f=None):
    """The next time of `name` after `now` (all sources), as a New York datetime."""
    f = f or Fetcher(CFG, Credentials("s", "t"))
    got = dict(cd.countdowns(f, now))
    return datetime.fromtimestamp(got[name], CFG.tz) if name in got else None


class CalendarTests(unittest.TestCase):
    def test_easter(self):
        for y, m, d in ((2019, 4, 21), (2025, 4, 20), (2026, 4, 5), (2027, 3, 28), (2028, 4, 16), (2038, 4, 25)):
            self.assertEqual(cd.easter(y), date(y, m, d))

    def test_nyse_holidays(self):
        self.assertEqual(sorted(cd.market_holidays(2027)), [
            date(2027, 1, 1), date(2027, 1, 18), date(2027, 2, 15), date(2027, 3, 26), date(2027, 5, 31),
            date(2027, 6, 18), date(2027, 7, 5), date(2027, 9, 6), date(2027, 11, 25), date(2027, 12, 24)])
        self.assertNotIn(date(2027, 12, 31), cd.market_holidays(2027))  # New Year 2028 is a Saturday
        self.assertEqual(len(cd.market_holidays(2028)), 9)

    def test_half_days(self):
        self.assertEqual(cd.half_days(2026), {date(2026, 11, 27), date(2026, 12, 24)})  # Jul 3: a holiday
        self.assertEqual(cd.half_days(2027), {date(2027, 11, 26)})  # Jul 3: Saturday; Dec 24: a holiday
        self.assertEqual(cd.half_days(2028), {date(2028, 7, 3), date(2028, 11, 24)})


class MarketDatesTests(unittest.TestCase):
    def test_monday_evening(self):
        now = et(2026, 12, 7, 22)
        want = {"OPEX": et(2026, 12, 18, 16), "MONTH END": et(2026, 12, 31, 16), "QTR END": et(2026, 12, 31, 16),
                "VIX EXP": et(2026, 12, 16, 9, 30), "ES ROLL": et(2026, 12, 10, 9, 30), "HOLIDAY": et(2026, 12, 25, 0),
                "HALF DAY": et(2026, 12, 24, 13), "SANTA": et(2026, 12, 24, 9, 30), "WEEKEND": et(2026, 12, 11, 20),
                "NEW YEAR": et(2027, 1, 1, 0), "SELL MAY": et(2027, 5, 1, 0), "FOMC": et(2026, 12, 9, 14),
                "CPI": et(2026, 12, 10, 8, 30), "JOBS": et(2027, 1, 8, 8, 30), "GDP": et(2027, 1, 28, 8, 30),
                "DST": et(2027, 3, 14, 2), "TAX DAY": et(2027, 4, 15, 0), "THANKSGVG": et(2027, 11, 25, 0),
                "XMAS": et(2026, 12, 25, 0), "SUPERBOWL": et(2027, 2, 14, 18, 30), "ELECTION": et(2028, 11, 7, 0),
                "LUNCH": et(2026, 12, 8, 12), "BEDTIME": et(2026, 12, 7, 23), "WAKE UP": et(2026, 12, 8, 6, 30)}
        for name, when in want.items():
            self.assertEqual(at(name, now).timestamp(), when.timestamp(), name)  # (DST: 2:00 EST is 3:00 EDT)
        self.assertEqual(at("SOLSTICE", now).date(), date(2026, 12, 21))
        self.assertEqual(at("EQUINOX", now).date(), date(2027, 3, 20))
        self.assertEqual(at("Y2K38", now).timestamp(), 2 ** 31)

    def test_holidays_move_things(self):
        self.assertEqual(at("OPEX", et(2025, 4, 10, 12)), et(2025, 4, 17, 16))  # Good Friday expiry: Thursday
        self.assertEqual(at("MONTH END", et(2024, 11, 20, 12)), et(2024, 11, 29, 13))  # a half day
        self.assertEqual(at("WEEKEND", et(2026, 11, 23, 12)), et(2026, 11, 27, 17))  # after Thanksgiving
        self.assertEqual(at("WEEKEND", et(2027, 3, 22, 12)), et(2027, 3, 25, 20))  # Good Friday
        self.assertEqual(at("VIX EXP", et(2026, 12, 17, 12)), et(2027, 1, 20, 9, 30))

    def test_rolls_on_once_passed(self):
        self.assertEqual(at("OPEX", et(2026, 12, 18, 21)), et(2027, 1, 15, 16))
        self.assertEqual(at("WEEKEND", et(2026, 12, 11, 21)), et(2026, 12, 18, 20))
        self.assertEqual(at("FOMC", et(2026, 12, 9, 15)), et(2027, 1, 27, 14))


class YoursTests(unittest.TestCase):
    def times(self, specs, now):
        cfg = dataclasses.replace(CFG, countdowns=[_parse_countdown("c", n, s) for n, s in specs.items()])
        return sorted(cd._yours(SimpleNamespace(cfg=cfg), now))

    def test_kinds(self):
        got = self.times({"payday": "15, last", "leap": "02-29 09:15", "trip": "2027-03-02 8:15"}, et(2027, 1, 10, 12))
        self.assertIn(("PAYDAY", et(2027, 1, 15, 0)), got)
        self.assertIn(("PAYDAY", et(2027, 1, 29, 0)), got)  # the 31st is a Sunday: the Friday
        self.assertIn(("LEAP", et(2028, 2, 29, 9, 15)), got)
        self.assertIn(("TRIP", et(2027, 3, 2, 8, 15)), got)

    def test_bad_lines_stop_the_fetcher(self):
        for name, spec in (("TOO LONG NAME", "06-12"), ("BDAY", "13-01"), ("BDAY", "tomorrow"), ("PAY", "15, 40")):
            with self.assertRaises(SystemExit):
                _parse_countdown("c", name, spec)
        self.assertEqual(_parse_countdown("c", "Bday", "06-12"), ("BDAY", "yearly", (6, 12), dtime()))


class CountdownsTests(unittest.TestCase):
    def test_merged(self):
        f = Fetcher(CFG, Credentials("s", "t"))
        f.session_info = week_info((2026, 12, 7), (2026, 12, 8))
        f.book.held = ["NVDA"]
        f.calendar.reports = {date(2026, 12, 9): {"NVDA": "AMC", "AAPL": "BTO", "ZZZZ": "BTO"}}  # AAPL: watchlist
        f.calendar.exdiv = {"NVDA": date(2026, 12, 10), "KO": date(2026, 12, 10)}
        got = cd.countdowns(f, et(2026, 12, 7, 17))  # Monday after hours
        names = [n for n, _ in got]
        self.assertEqual(names[:3], ["AH CLOSE", "OVERNIGHT", "BEDTIME"])
        self.assertEqual(len(names), len(set(names)))  # each once
        self.assertIn(("NVDA ERN", round(et(2026, 12, 9, 16).timestamp())), got)
        self.assertIn(("AAPL ERN", round(et(2026, 12, 9, 8).timestamp())), got)
        self.assertIn(("NVDA XD", round(et(2026, 12, 10, 9, 30).timestamp())), got)
        self.assertNotIn("ZZZZ ERN", names)  # not held, not on the watchlist
        self.assertNotIn("KO XD", names)     # ex-dividend: holdings only
        self.assertEqual(got[-3:], [(j, 0) for j in cd.JOKES])
        self.assertEqual([t for _, t in got[:-3]], sorted(t for _, t in got[:-3]))
        self.assertTrue(all(re.fullmatch(r"[A-Z0-9 ]{1,9}", n) for n in names), names)


if __name__ == "__main__":
    unittest.main()
