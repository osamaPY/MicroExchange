"""Turn a replay event log into a self-contained HTML order-book viewer.

Usage:
    python view_book.py examples/replay_demo.txt -o book.html

Replaying a log needs the compiled Python bindings (see README). Rendering an
existing trace only needs the standard library.
"""
import argparse
import html
import json
import re
from pathlib import Path

_LIMIT_USAGE = "limit expects: limit <id> <buy|sell> <price> <qty>"
_MARKET_USAGE = "market expects: market <id> <buy|sell> <qty>"
_CANCEL_USAGE = "cancel expects: cancel <id>"


def _parse_integer(token, what):
    if not (token.isascii() and token.isdigit()):
        raise ValueError(f"invalid {what} '{token}'")
    return int(token)


def _parse_side(token):
    if token == "buy":
        return "buy"
    if token == "sell":
        return "sell"
    raise ValueError(f"invalid side '{token}', expected buy or sell")


def _snapshot(book, side_enum):
    return {
        "bids": [[level.price, level.quantity] for level in book.levels(side_enum.Buy)],
        "asks": [[level.price, level.quantity] for level in book.levels(side_enum.Sell)],
    }


def replay_trace(text):
    """Replay an event log step by step and return one dict per event.

    The syntax and book updates match microexchange.replay_text. Each step
    stores the source line and command, the trades, the result or cancel
    outcome, and the book snapshot after the event. Raises ValueError with the
    line number on the first bad line or rejected order.
    """
    import microexchange

    book = microexchange.OrderBook()
    trace = []
    for line_number, raw_line in enumerate(text.split("\n"), start=1):
        stripped = raw_line.strip(" \t\r")
        if not stripped or stripped.startswith("#"):
            continue
        tokens = re.split(r"[ \t]+", stripped)
        try:
            step = {"line": line_number, "command": stripped}
            if tokens[0] == "limit":
                if len(tokens) != 5:
                    raise ValueError(_LIMIT_USAGE)
                order_id = _parse_integer(tokens[1], "order id")
                side = _parse_side(tokens[2])
                price = _parse_integer(tokens[3], "price")
                quantity = _parse_integer(tokens[4], "quantity")
                side_enum = microexchange.Side.Buy if side == "buy" else microexchange.Side.Sell
                result = book.add_limit_order(order_id, side_enum, price, quantity)
                step.update(_order_fields(result))
            elif tokens[0] == "market":
                if len(tokens) != 4:
                    raise ValueError(_MARKET_USAGE)
                order_id = _parse_integer(tokens[1], "order id")
                side = _parse_side(tokens[2])
                quantity = _parse_integer(tokens[3], "quantity")
                side_enum = microexchange.Side.Buy if side == "buy" else microexchange.Side.Sell
                result = book.add_market_order(order_id, side_enum, quantity)
                step.update(_order_fields(result))
            elif tokens[0] == "cancel":
                if len(tokens) != 2:
                    raise ValueError(_CANCEL_USAGE)
                order_id = _parse_integer(tokens[1], "order id")
                step["cancel"] = {"id": order_id, "ok": bool(book.cancel_order(order_id))}
            else:
                raise ValueError(f"unknown command '{tokens[0]}'")
            step.update(_snapshot(book, microexchange.Side))
        except (ValueError, RuntimeError, TypeError, OverflowError) as error:
            raise ValueError(f"line {line_number}: {error}") from error
        trace.append(step)
    return trace


def _order_fields(result):
    return {
        "trades": [
            {
                "resting": trade.resting_order_id,
                "incoming": trade.incoming_order_id,
                "price": trade.price,
                "quantity": trade.quantity,
            }
            for trade in result.trades
        ],
        "result": {
            "filled": result.filled,
            "resting": result.resting,
            "cancelled": result.cancelled,
        },
    }


def render_html(trace, title="MicroExchange order book"):
    """Return a standalone HTML page that steps through a replay trace."""
    trace_json = json.dumps(trace, ensure_ascii=True).replace("<", "\\u003c")
    values = {"TITLE": html.escape(title), "TRACE": trace_json}
    return re.sub(
        r"__(TITLE|TRACE)__",
        lambda match: values[match.group(1)],
        _HTML_TEMPLATE,
    )


_HTML_TEMPLATE = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>__TITLE__</title>
<style>
  :root {
    color-scheme: light;
    --ink: #1f2328;
    --muted: #656d76;
    --line: #d0d7de;
    --panel: #f6f8fa;
    --bid: #1a7f37;
    --bid-bar: #b9e6c5;
    --ask: #b23a3a;
    --ask-bar: #f3c6c6;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0;
    font-family: system-ui, -apple-system, "Segoe UI", sans-serif;
    color: var(--ink);
    background: #ffffff;
    line-height: 1.45;
  }
  main { max-width: 860px; margin: 0 auto; padding: 28px 20px 48px; }
  h1 { font-size: 1.5rem; margin: 0 0 4px; }
  h2 { font-size: 0.8rem; text-transform: uppercase; letter-spacing: 0.04em;
       color: var(--muted); margin: 0 0 8px; font-weight: 600; }
  .sub { margin: 0 0 20px; color: var(--muted); }
  .mono { font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
          font-size: 0.9rem; }
  .controls { display: flex; flex-wrap: wrap; align-items: center; gap: 8px;
              margin-bottom: 14px; }
  button {
    font: inherit;
    padding: 5px 12px;
    border: 1px solid var(--line);
    border-radius: 6px;
    background: var(--panel);
    color: var(--ink);
    cursor: pointer;
  }
  button:hover:not(:disabled) { background: #eaeef2; }
  button:disabled { opacity: 0.5; cursor: default; }
  input[type="range"] { flex: 1 1 180px; min-width: 120px; }
  #counter { min-width: 92px; color: var(--muted); }
  .event {
    border: 1px solid var(--line);
    border-radius: 8px;
    padding: 10px 12px;
    margin-bottom: 16px;
    background: var(--panel);
  }
  #outcome { color: var(--muted); margin-top: 2px; }
  .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 16px; }
  @media (max-width: 680px) { .grid { grid-template-columns: 1fr; } }
  .panel { border: 1px solid var(--line); border-radius: 8px; padding: 12px; }
  .row {
    display: grid;
    grid-template-columns: 76px 1fr 64px;
    align-items: center;
    gap: 8px;
    padding: 1px 0;
  }
  .row .price, .row .qty { font-variant-numeric: tabular-nums; }
  .row .qty { text-align: right; }
  .bar-track { height: 14px; background: var(--panel); border-radius: 3px; }
  .bar { height: 100%; border-radius: 3px; }
  .ask .price { color: var(--ask); }
  .ask .bar { background: var(--ask-bar); }
  .bid .price { color: var(--bid); }
  .bid .bar { background: var(--bid-bar); }
  .spread {
    border-top: 1px solid var(--line);
    border-bottom: 1px solid var(--line);
    margin: 4px 0;
    padding: 4px 0;
    color: var(--muted);
    display: grid;
    grid-template-columns: 76px 1fr 64px;
    gap: 8px;
  }
  .note { color: var(--muted); font-size: 0.85rem; padding: 4px 0; }
  #trades { list-style: none; padding: 0; margin: 0 0 16px; }
  #trades li { padding: 2px 0; border-bottom: 1px solid var(--panel); }
  #trades .empty { color: var(--muted); }
  #bookmeta { color: var(--muted); }
</style>
</head>
<body>
<main>
  <h1>__TITLE__</h1>
  <p class="sub">Step through a recorded replay event log. Prices are integer ticks.</p>

  <section class="controls">
    <button id="prev" type="button">prev</button>
    <button id="play" type="button">play</button>
    <button id="next" type="button">next</button>
    <input id="slider" type="range" min="0" max="0" value="0" step="1" aria-label="event step">
    <span id="counter" class="mono"></span>
  </section>

  <section class="event">
    <div id="command" class="mono"></div>
    <div id="outcome" class="mono"></div>
  </section>

  <section class="grid">
    <div class="panel">
      <h2>order book</h2>
      <div id="ladder" class="mono"></div>
    </div>
    <div class="panel">
      <h2>trades this step</h2>
      <ul id="trades" class="mono"></ul>
      <h2>book state</h2>
      <div id="bookmeta" class="mono"></div>
    </div>
  </section>
</main>
<script id="trace" type="application/json">__TRACE__</script>
<script>
(function () {
  "use strict";

  var trace = JSON.parse(document.getElementById("trace").textContent);
  var maxLevels = 12;
  var index = 0;
  var timer = null;

  var prevButton = document.getElementById("prev");
  var playButton = document.getElementById("play");
  var nextButton = document.getElementById("next");
  var slider = document.getElementById("slider");
  var counter = document.getElementById("counter");

  function el(tag, className, text) {
    var node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  }

  function levelRow(level, side, maxQty) {
    var row = el("div", "row " + side);
    row.appendChild(el("span", "price", String(level[0])));
    var track = el("div", "bar-track");
    var bar = el("div", "bar");
    bar.style.width = ((level[1] / maxQty) * 100).toFixed(1) + "%";
    track.appendChild(bar);
    row.appendChild(track);
    row.appendChild(el("span", "qty", String(level[1])));
    return row;
  }

  function renderLadder(step) {
    var ladder = document.getElementById("ladder");
    ladder.replaceChildren();
    var bids = step ? step.bids : [];
    var asks = step ? step.asks : [];
    var maxQty = 1;
    var i;
    for (i = 0; i < bids.length; i++) maxQty = Math.max(maxQty, bids[i][1]);
    for (i = 0; i < asks.length; i++) maxQty = Math.max(maxQty, asks[i][1]);

    var shownAsks = asks.slice(0, maxLevels).reverse();
    for (i = 0; i < shownAsks.length; i++) {
      ladder.appendChild(levelRow(shownAsks[i], "ask", maxQty));
    }
    if (asks.length > maxLevels) {
      ladder.appendChild(el("div", "note", "+" + (asks.length - maxLevels) + " more ask levels"));
    }

    var spread = el("div", "spread");
    spread.appendChild(el("span", "", "bid " + (bids.length ? bids[0][0] : "-")));
    spread.appendChild(el("span", "", "spread"));
    spread.appendChild(el("span", "qty", "ask " + (asks.length ? asks[0][0] : "-")));
    ladder.appendChild(spread);

    var shownBids = bids.slice(0, maxLevels);
    for (i = 0; i < shownBids.length; i++) {
      ladder.appendChild(levelRow(shownBids[i], "bid", maxQty));
    }
    if (bids.length > maxLevels) {
      ladder.appendChild(el("div", "note", "+" + (bids.length - maxLevels) + " more bid levels"));
    }
  }

  function renderOutcome(step) {
    if (step.result) {
      return "filled=" + step.result.filled + " resting=" + step.result.resting +
        " cancelled=" + step.result.cancelled;
    }
    if (step.cancel) {
      return "cancel id=" + step.cancel.id + " ok=" + (step.cancel.ok ? "1" : "0");
    }
    return "";
  }

  function renderTrades(step) {
    var list = document.getElementById("trades");
    list.replaceChildren();
    var trades = step ? step.trades : [];
    if (!trades.length) {
      list.appendChild(el("li", "empty", "none"));
      return;
    }
    for (var i = 0; i < trades.length; i++) {
      var t = trades[i];
      list.appendChild(el("li", "",
        "resting " + t.resting + " x " + t.quantity + " @ " + t.price +
        " (incoming " + t.incoming + ")"));
    }
  }

  function renderControls() {
    var count = trace.length;
    prevButton.disabled = count === 0 || index === 0;
    nextButton.disabled = count === 0 || index >= count - 1;
    slider.disabled = count === 0;
    slider.max = String(Math.max(0, count - 1));
    slider.value = String(index);
    counter.textContent = count === 0 ? "no events" : "step " + (index + 1) + " / " + count;
  }

  function render() {
    var step = trace.length ? trace[index] : null;
    document.getElementById("command").textContent = step
      ? "line " + step.line + ": " + step.command
      : "no events";
    document.getElementById("outcome").textContent = step ? renderOutcome(step) : "";
    renderLadder(step);
    renderTrades(step);
    document.getElementById("bookmeta").textContent = step
      ? step.bids.length + " bid levels, " + step.asks.length + " ask levels"
      : "";
    renderControls();
  }

  function stopPlay() {
    if (timer !== null) {
      clearInterval(timer);
      timer = null;
    }
    playButton.textContent = "play";
  }

  function startPlay() {
    if (trace.length === 0) return;
    if (index >= trace.length - 1) {
      index = 0;
      render();
    }
    playButton.textContent = "pause";
    timer = setInterval(function () {
      if (index >= trace.length - 1) {
        stopPlay();
        return;
      }
      index += 1;
      render();
    }, 800);
  }

  prevButton.addEventListener("click", function () {
    stopPlay();
    if (index > 0) index -= 1;
    render();
  });
  nextButton.addEventListener("click", function () {
    stopPlay();
    if (index < trace.length - 1) index += 1;
    render();
  });
  playButton.addEventListener("click", function () {
    if (timer === null) startPlay(); else stopPlay();
  });
  slider.addEventListener("input", function () {
    stopPlay();
    index = Number(slider.value);
    render();
  });

  render();
})();
</script>
</body>
</html>
"""


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Replay an event log through the Python bindings and write an HTML viewer."
    )
    parser.add_argument("log", type=Path, help="replay event log file")
    parser.add_argument("-o", "--output", type=Path, default=Path("book.html"),
                        help="output HTML path (default: book.html)")
    parser.add_argument("--title", default="MicroExchange order book",
                        help="page title")
    args = parser.parse_args(argv)

    text = args.log.read_text(encoding="utf-8")
    trace = replay_trace(text)
    args.output.write_text(render_html(trace, args.title),
                          encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
