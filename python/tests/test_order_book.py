import unittest

try:
    import microexchange
    from microexchange import OrderBook, Side
except ImportError:
    microexchange = None


@unittest.skipIf(microexchange is None, "python bindings not built")
class OrderBookTest(unittest.TestCase):
    def test_limit_order_matches_and_rests(self):
        book = OrderBook()
        book.add_limit_order(1, Side.Sell, 100, 5)
        book.add_limit_order(2, Side.Sell, 101, 10)
        book.add_limit_order(3, Side.Sell, 102, 7)

        result = book.add_limit_order(4, Side.Buy, 101, 15)

        self.assertEqual(result.filled, 15)
        self.assertEqual(result.resting, 0)
        self.assertEqual(result.cancelled, 0)
        self.assertEqual(len(result.trades), 2)
        self.assertEqual(result.trades[0].resting_order_id, 1)
        self.assertEqual(result.trades[0].incoming_order_id, 4)
        self.assertEqual(result.trades[0].price, 100)
        self.assertEqual(result.trades[0].quantity, 5)
        self.assertEqual(result.trades[1].price, 101)
        self.assertEqual(result.trades[1].quantity, 10)
        self.assertEqual(book.best_ask(), 102)
        self.assertIsNone(book.best_bid())
        self.assertEqual(book.active_order_count(), 1)

    def test_limit_order_rests_remainder(self):
        book = OrderBook()
        book.add_limit_order(1, Side.Sell, 100, 5)

        result = book.add_limit_order(2, Side.Buy, 100, 8)

        self.assertEqual(result.filled, 5)
        self.assertEqual(result.resting, 3)
        self.assertEqual(book.best_bid(), 100)
        self.assertIsNone(book.best_ask())
        levels = book.levels(Side.Buy)
        self.assertEqual([(level.price, level.quantity) for level in levels], [(100, 3)])

    def test_market_order_cancels_unfilled_quantity(self):
        book = OrderBook()
        book.add_limit_order(1, Side.Sell, 100, 4)
        book.add_limit_order(2, Side.Sell, 120, 6)

        result = book.add_market_order(3, Side.Buy, 15)

        self.assertEqual(result.filled, 10)
        self.assertEqual(result.resting, 0)
        self.assertEqual(result.cancelled, 5)
        self.assertEqual([t.price for t in result.trades], [100, 120])
        self.assertEqual(book.active_order_count(), 0)

    def test_cancel_order_and_reuse_id(self):
        book = OrderBook()
        book.add_limit_order(1, Side.Buy, 99, 5)

        self.assertTrue(book.cancel_order(1))
        self.assertFalse(book.cancel_order(1))
        self.assertIsNone(book.best_bid())

        book.add_limit_order(1, Side.Buy, 98, 2)
        self.assertEqual(book.best_bid(), 98)

    def test_levels_are_aggregated_best_price_first(self):
        book = OrderBook()
        book.add_limit_order(1, Side.Buy, 99, 3)
        book.add_limit_order(2, Side.Buy, 98, 4)
        book.add_limit_order(3, Side.Buy, 99, 5)
        book.add_limit_order(4, Side.Sell, 102, 6)
        book.add_limit_order(5, Side.Sell, 101, 7)

        self.assertEqual(
            [(level.price, level.quantity) for level in book.levels(Side.Buy)],
            [(99, 8), (98, 4)],
        )
        self.assertEqual(
            [(level.price, level.quantity) for level in book.levels(Side.Sell)],
            [(101, 7), (102, 6)],
        )

    def test_invalid_orders_raise_value_error(self):
        book = OrderBook()
        book.add_limit_order(1, Side.Buy, 100, 5)

        with self.assertRaises(ValueError):
            book.add_limit_order(0, Side.Buy, 100, 1)
        with self.assertRaises(ValueError):
            book.add_limit_order(2, Side.Buy, 100, 0)
        with self.assertRaises(ValueError):
            book.add_limit_order(2, Side.Buy, 0, 1)
        with self.assertRaises(ValueError):
            book.add_limit_order(1, Side.Buy, 100, 1)
        with self.assertRaises(ValueError):
            book.add_market_order(0, Side.Buy, 1)
        with self.assertRaises(ValueError):
            book.add_market_order(2, Side.Buy, 0)

    def test_replay_text_matches_cli_format(self):
        log = "\n".join(
            [
                "# comments and blank lines are ignored",
                "limit 1 sell 10100 10",
                "limit 2 sell 10000 5",
                "limit 3 buy 9900 8",
                "",
                "limit 4 buy 10100 16",
                "market 5 sell 3",
                "cancel 2",
            ]
        )

        output = microexchange.replay_text(log)

        self.assertEqual(
            output.splitlines(),
            [
                "result filled=0 resting=10 cancelled=0",
                "result filled=0 resting=5 cancelled=0",
                "result filled=0 resting=8 cancelled=0",
                "trade resting=2 incoming=4 price=10000 qty=5",
                "trade resting=1 incoming=4 price=10100 qty=10",
                "result filled=15 resting=1 cancelled=0",
                "trade resting=4 incoming=5 price=10100 qty=1",
                "trade resting=3 incoming=5 price=9900 qty=2",
                "result filled=3 resting=0 cancelled=0",
                "cancel id=2 ok=0",
            ],
        )

    def test_replay_text_reports_line_number(self):
        with self.assertRaisesRegex(RuntimeError, "line 2"):
            microexchange.replay_text("limit 1 buy 100 1\nlimit 2 hold 100 1\n")


if __name__ == "__main__":
    unittest.main()
