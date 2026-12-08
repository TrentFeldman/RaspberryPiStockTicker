"""Tests for the cards' data: src/extras.py, src/public.py and src/cards.py."""

import time
import unittest
from datetime import date

from helpers import CFG, et, session, week_info
from src import cards
from src.app import Fetcher
from src.credentials import Credentials
from src.extras import Calendar, book_rows, chart_line
from src.public import parse_curves


class BookTests(unittest.TestCase):
    def test_pnl_today(self):
        items = [  # real field names; "mark" is the position's value, "mark-price" the share price
            {"symbol": "SPY", "quantity": 2, "quantity-direction": "Long", "mark": "1446.42", "mark-price": "723.21",
             "close-price": "728.08", "multiplier": "1.0", "created-at": "2025-10-20T15:05:44.170Z"},
            {"symbol": "BRK/B", "quantity": 10, "quantity-direction": "Short", "mark-price": "500",
             "close-price": "505", "multiplier": "1"},
            {"symbol": "NEW", "quantity": 1, "quantity-direction": "Long", "mark-price": "12", "close-price": "8",
             "average-open-price": "11", "multiplier": "1", "created-at": "2026-09-28T14:00:00Z"},
        ]
        rows, total = book_rows(items, date(2026, 9, 28), CFG)
        self.assertEqual([n for n, _ in rows], ["BRK.B", "NEW", "SPY"])  # best first, panel names
        self.assertAlmostEqual(dict(rows)["SPY"], -9.74)
        self.assertAlmostEqual(dict(rows)["BRK.B"], 50.0)  # short: a drop is a gain
        self.assertAlmostEqual(dict(rows)["NEW"], 1.0)     # bought today: since the purchase
        self.assertAlmostEqual(total, 41.26)


class CalendarTests(unittest.TestCase):
    def setUp(self):
        self.cal = Calendar(CFG, None)
        self.cal.reports = {date(2026, 12, 7): {"ORCL": "AMC"}, date(2026, 12, 8): {"KO": "BTO", "ADBE": "AMC"},
                            date(2026, 12, 4): {"AVGO": "AMC"}}
        self.cal.cap = {"ADBE": 2e11, "KO": 3e11, "ORCL": 4e11}
        self.cal.exdiv = {"SPY": date(2026, 12, 9)}

    def test_week_ahead(self):
        line = self.cal.week_lines(date(2026, 12, 5), {"SPY", "ADBE"})  # a Saturday: next week
        self.assertEqual(line, ["week 2026-12-07 ORCL:p ADBE:p,KO:a SPY:$ - -"])  # holdings first

    def test_earnings_today(self):
        # Monday morning: Friday's after-close reporters still matter; tonight's don't yet.
        self.assertEqual(self.cal.earnings_lines(date(2026, 12, 7), False, set(), {"AVGO": -2.5}),
                         ["earnings AVGO:AMC:-2.50"])
        self.assertEqual(self.cal.earnings_lines(date(2026, 12, 7), True, set(), {}), ["earnings ORCL:AMC:na"])


class ChartTests(unittest.TestCase):
    def test_columns_follow_the_samples(self):
        s = session(2026, 9, 28)
        t0 = s.open.timestamp()
        span = s.close.timestamp() - t0
        pts = [(t0 + span * 0.5, 100.0), (t0 + span * 0.6, 101.0)]
        cols = chart_line("SPY", 99.5, s, pts).split()[5:]
        self.assertEqual(cols[0], "-")             # before the first sample (started mid-day)
        self.assertEqual(cols[62], "100.00")
        self.assertEqual(cols[-1], "101.00")
        self.assertLess(len(cols), 124)            # stops at the latest sample
        self.assertIsNone(chart_line("SPY", 99.5, s, pts[:1]))


class CurveTests(unittest.TestCase):
    def test_parse(self):
        xml = ('<feed xmlns="http://www.w3.org/2005/Atom" xmlns:m="m" xmlns:d="d"><entry><content><m:properties>'
               '<d:NEW_DATE>2026-12-03T00:00:00</d:NEW_DATE>'
               + "".join(f"<d:BC_{t}>{4 + i / 10:.2f}</d:BC_{t}>" for i, t in enumerate(
                   ("1MONTH", "3MONTH", "6MONTH", "1YEAR", "2YEAR", "3YEAR", "5YEAR", "7YEAR", "10YEAR",
                    "20YEAR", "30YEAR")))
               + '</m:properties></content></entry></feed>')
        got = parse_curves(xml)
        self.assertEqual(list(got), ["2026-12-03"])
        self.assertEqual(got["2026-12-03"][4], 4.4)  # 2 years
        self.assertEqual(parse_curves(xml.replace("<d:BC_30YEAR>5.00", "<d:BC_30YEAR>")), {})  # incomplete day


class CardsTests(unittest.TestCase):
    def test_timing(self):
        self.assertEqual(cards.timing("market", CFG), (36, 12))
        self.assertEqual(cards.timing("weekend", CFG), (CFG.home_sec + CFG.card_sec, CFG.card_sec))
        self.assertEqual(cards.timing("weekend", CFG, "orbit"), (CFG.home_sec + CFG.card_sec,) * 2)
        self.assertEqual(cards.sources_for("market", "orbit"), {"orbit"})
        self.assertFalse(cards.is_card_time(3 * 6, 36, 12))   # turn 3: a stock
        self.assertTrue(cards.is_card_time(4 * 6, 36, 12))    # turns 4 and 5: the card

    def test_cards_need_fresh_data(self):
        f = Fetcher(CFG, Credentials("s", "t"))
        f.session_info = week_info((2026, 12, 7))
        now = time.time()
        names, lines = cards.build(f, "weekend", now, et(2026, 12, 5, 12))
        self.assertEqual(names, ["life", "departures"])  # nothing fetched yet: no data cards
        self.assertTrue(lines[0].startswith("departures ") and " OVERNIGHT:" in lines[0])
        f.futures.rows, f.futures.at = [("S&P", 7366.75, -0.07)], now
        f.vol.value, f.vol.at = (17.4, 1.0, 23.0, 14.8, 12.1), now - 3600  # stale (and not a weekend card)
        names, lines = cards.build(f, "weekend", now, et(2026, 12, 5, 12))
        self.assertIn("futures", names)
        self.assertIn("futures S&P:7366.75:-0.07", lines)
        self.assertNotIn("vol", cards.build(f, "market", now, et(2026, 12, 7, 11))[0])


if __name__ == "__main__":
    unittest.main()
