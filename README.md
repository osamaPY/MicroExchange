# MicroExchange

A small C++20 limit order book and matching engine with price-time priority.
Prices are integer ticks and quantities are unsigned integers, so matching
stays exact with no floating point.

## What is in this version

- `OrderBook::add_limit_order`: matches a limit order against the opposite
  side and rests any unfilled quantity.
- `OrderBook::add_market_order`: matches at any price and cancels whatever
  stays unfilled.
- `OrderBook::cancel_order`: removes an active order by id.
- `OrderBook::best_bid`, `best_ask`, and `levels`: read a snapshot of the book.
- `replay_events` and the `microexchange_replay` tool: run a text event log
  through a fresh book and print each trade, result, and cancel.
- A GoogleTest suite covering price priority, time priority, partial fills,
  cancels, validation, replay parsing, and a mixed-flow invariant check.
- A latency benchmark for resting adds, cancels, crossing limits, and market
  sweeps.
- Optional pybind11 Python bindings for the order book and replay parser.

## Matching rules

- A buy limit crosses resting asks priced at or below its limit; a sell limit
  crosses resting bids priced at or above its limit.
- Best price matches first. Orders at the same price match in arrival order.
- Trades print at the resting order's price.
- Unfilled limit quantity rests at the limit price, behind orders already at
  that price.
- Market orders never rest; unfilled quantity is reported as cancelled.
- Order ids must be non-zero and unique among active orders. An id can be
  reused once the order is filled or cancelled.
- Zero quantity, a non-positive limit price, a zero id, or a duplicate active
  id throws `std::invalid_argument`.

## Build and test

Needs CMake 3.20+ and a C++20 compiler. The tests fetch GoogleTest v1.14.0
through CMake `FetchContent`, and the optional Python bindings fetch pybind11
v2.13.6 the same way, so the first configure needs network access.

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/microexchange_demo
./build/microexchange_replay < examples/replay_demo.txt
./build/microexchange_bench
```

Pass `-DMICROEXCHANGE_BUILD_TESTS=OFF` to skip the test suite and the
GoogleTest download, and `-DMICROEXCHANGE_BUILD_BENCHMARKS=OFF` to skip the
benchmark executable. The Python bindings are off by default; build them with
`-DMICROEXCHANGE_BUILD_PYTHON=ON` (needs Python 3 headers and a development
install, and downloads pybind11 through `FetchContent`).

## Benchmarks

`microexchange_bench` prints p50/p95/p99 single-operation latency for four
scenarios:

- `add_limit_resting`: add a non-crossing buy limit to a book with 99 bid levels
- `cancel_order`: cancel an order resting behind 100 bid levels
- `match_limit_order`: a buy limit that sweeps 10 ask levels
- `market_order_sweep`: a market buy that sweeps 10 ask levels

Every operation runs on a freshly built book. Latency is sampled 5000 times
with `std::chrono::steady_clock`; book setup happens outside the timed region.
Numbers depend on the machine and build type, so always build with
`-DCMAKE_BUILD_TYPE=Release` before comparing.

Sample output from a GitHub Actions Ubuntu runner:

```text
single-op latency (5000 samples):
add_limit_resting      p50=   50 ns  p95=   60 ns  p99=   81 ns
cancel_order           p50=   30 ns  p95=   40 ns  p99=   41 ns
match_limit_order      p50=  300 ns  p95=  340 ns  p99=  371 ns
market_order_sweep     p50=  291 ns  p95=  340 ns  p99=  381 ns
```

## Example

The demo puts a few resting orders on the book, then sends a buy limit order
that sweeps two ask levels and rests the remainder:

```text
trade qty=5 price=10000 resting=2 incoming=4
trade qty=10 price=10100 resting=1 incoming=4
filled=15 resting=1
best bid=10100 best ask=-
bid 10100 x 1
bid 9900 x 8
```

## Replay format

`microexchange_replay` reads newline-separated events from stdin and runs them
through a fresh order book:

```text
limit <id> <buy|sell> <price> <qty>
market <id> <buy|sell> <qty>
cancel <id>
```

Blank lines and lines starting with `#` are ignored. Each event prints its
trades and result line, or `cancel id=<id> ok=<0|1>`. A malformed line or an
invalid order stops the replay with a `std::runtime_error` naming the line
number. Running the same input again produces the same output.

`examples/replay_demo.txt` prints:

```text
trade resting=2 incoming=4 price=10000 qty=5
trade resting=1 incoming=4 price=10100 qty=10
result filled=15 resting=1 cancelled=0
trade resting=4 incoming=5 price=10100 qty=1
trade resting=3 incoming=5 price=9900 qty=2
result filled=3 resting=0 cancelled=0
cancel id=2 ok=0
```

## Python bindings

Build with `-DMICROEXCHANGE_BUILD_PYTHON=ON` to get the `microexchange` module
in `build/python`. Run the Python tests and a quick example:

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DMICROEXCHANGE_BUILD_PYTHON=ON
cmake --build build --parallel
python -m unittest discover -s python/tests -v
```

`python/tests` imports the module, so set `PYTHONPATH=build/python` on Linux or
`set PYTHONPATH=build\python` on Windows first. The bindings are a thin wrapper
around the C++ API: `OrderBook`, `Side`, `Trade`, `Level`, and `MatchResult`
mirror the types above, invalid orders raise `ValueError`, and `replay_text`
runs an event log and returns its output (or raises `RuntimeError` with the
line number).

```python
from microexchange import OrderBook, Side

book = OrderBook()
book.add_limit_order(1, Side.Sell, 100, 5)
result = book.add_limit_order(2, Side.Buy, 100, 8)
print(result.filled, result.resting, book.best_bid())
# 5 3 100
```

## Limits

- Single-threaded; the book is not thread-safe.
- Only limit and market orders are supported. There are no IOC/FOK, stop, or
  hidden orders yet.
- The Python bindings cover the order book and text replay only.
