import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "python"))

import view_book

try:
    import microexchange
except ImportError:
    microexchange = None


def extract_trace(page):
    match = re.search(
        r'<script id="trace" type="application/json">(.*?)</script>',
        page,
        re.DOTALL,
    )
    if match is None:
        raise AssertionError("trace script tag not found")
    return json.loads(match.group(1))


def format_step(step):
    lines = []
    for trade in step.get("trades", []):
        lines.append(
            "trade resting={resting} incoming={incoming} price={price} qty={quantity}".format(
                **trade
            )
        )
    if "result" in step:
        result = step["result"]
        lines.append(
            "result filled={filled} resting={resting} cancelled={cancelled}".format(
                **result
            )
        )
    if "cancel" in step:
        cancel = step["cancel"]
        lines.append(
            "cancel id={id} ok={ok}".format(
                id=cancel["id"], ok=1 if cancel["ok"] else 0
            )
        )
    return "\n".join(lines)


class RenderHtmlTest(unittest.TestCase):
    def test_embeds_trace_and_escapes_title(self):
        trace = [
            {
                "line": 1,
                "command": "limit 1 buy 100 2 __TITLE__",
                "trades": [],
                "result": {"filled": 0, "resting": 2, "cancelled": 0},
                "bids": [[100, 2]],
                "asks": [],
            }
        ]

        page = view_book.render_html(trace, title='book __TRACE__ <x> & "y"')

        self.assertEqual(extract_trace(page), trace)
        self.assertIn(
            "<title>book __TRACE__ &lt;x&gt; &amp; &quot;y&quot;</title>", page
        )
        self.assertNotIn("cdn", page.lower())

    def test_escapes_closing_script_in_trace(self):
        trace = [
            {
                "line": 1,
                "command": "# </script><script>alert(1)</script>",
                "cancel": {"id": 1, "ok": False},
                "bids": [],
                "asks": [],
            }
        ]

        page = view_book.render_html(trace)

        self.assertNotIn("</script><script>", page)
        self.assertEqual(extract_trace(page), trace)

    def test_empty_trace_still_renders_controls(self):
        page = view_book.render_html([])

        self.assertEqual(extract_trace(page), [])
        self.assertIn('id="ladder"', page)
        self.assertIn('id="slider"', page)

    def test_committed_docs_page_contains_demo_trace(self):
        trace = extract_trace((ROOT / "docs" / "index.html").read_text(encoding="utf-8"))

        self.assertEqual(
            [step["command"] for step in trace],
            [
                "limit 1 sell 10100 10",
                "limit 2 sell 10000 5",
                "limit 3 buy 9900 8",
                "limit 4 buy 10100 16",
                "market 5 sell 3",
                "cancel 2",
            ],
        )
        self.assertEqual(trace[3]["bids"], [[10100, 1], [9900, 8]])
        self.assertEqual(trace[-1]["bids"], [[9900, 6]])


@unittest.skipIf(microexchange is None, "python bindings not built")
class ReplayTraceTest(unittest.TestCase):
    def test_demo_trace_matches_replay_text(self):
        text = (ROOT / "examples" / "replay_demo.txt").read_text(encoding="utf-8")

        trace = view_book.replay_trace(text)

        expected = "\n".join(format_step(step) for step in trace) + "\n"
        self.assertEqual(expected, microexchange.replay_text(text))
        self.assertEqual(trace[3]["trades"][0]["resting"], 2)
        self.assertEqual(trace[3]["result"]["filled"], 15)
        self.assertEqual(trace[3]["asks"], [])
        self.assertEqual(trace[4]["bids"], [[9900, 6]])
        self.assertEqual(trace[5]["cancel"], {"id": 2, "ok": False})

    def test_docs_page_matches_demo_replay(self):
        text = (ROOT / "examples" / "replay_demo.txt").read_text(encoding="utf-8")
        page = (ROOT / "docs" / "index.html").read_text(encoding="utf-8")

        trace = view_book.replay_trace(text)

        self.assertEqual(extract_trace(page), trace)
        self.assertEqual(page, view_book.render_html(trace))

    def test_ignores_comments_and_handles_crlf(self):
        trace = view_book.replay_trace(
            "# header\r\n\r\n  limit 1 buy 100 2  \r\nmarket 2 sell 1\n"
        )

        self.assertEqual([step["line"] for step in trace], [3, 4])
        self.assertEqual(trace[1]["trades"][0]["price"], 100)
        self.assertEqual(trace[1]["bids"], [[100, 1]])

    def test_reports_line_number_for_bad_input(self):
        cases = [
            ("limit 1 buy 100\n", "line 1: limit expects"),
            ("\nlimit 1 buy 100 1\nlimit 2 hold 100 1\n", "line 3: invalid side"),
            ("cancel abc\n", "line 1: invalid order id"),
            ("limit 1 buy 100 0\n", "line 1: quantity must be positive"),
            ("limit 1 sell 100 2\nlimit 1 sell 100 2\n", "line 2: order id is already active"),
            ("foo 1\n", "line 1: unknown command 'foo'"),
        ]
        for text, message in cases:
            with self.subTest(text=text):
                with self.assertRaisesRegex(ValueError, re.escape(message)):
                    view_book.replay_trace(text)


if __name__ == "__main__":
    unittest.main()
