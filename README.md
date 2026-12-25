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
- A GoogleTest suite covering price priority, time priority, partial fills,
  cancels, validation, and a mixed-flow invariant check.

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
through CMake `FetchContent`, so the first configure needs network access.

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/microexchange_demo
```

Pass `-DMICROEXCHANGE_BUILD_TESTS=OFF` to skip the test suite and the
GoogleTest download.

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

## Limits

- Single-threaded; the book is not thread-safe.
- Only limit and market orders are supported. There are no IOC/FOK, stop, or
  hidden orders yet.
- No replay format, Python bindings, or latency benchmarks yet.
