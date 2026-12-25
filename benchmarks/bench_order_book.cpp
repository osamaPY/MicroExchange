#include "microexchange/order_book.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

using microexchange::OrderBook;
using microexchange::Price;
using microexchange::Quantity;
using microexchange::Side;

constexpr Price kBasePrice = 10000;
constexpr Quantity kOrderQuantity = 10;
constexpr std::size_t kBookLevels = 100;
constexpr Quantity kSweepQuantity = 10 * kOrderQuantity;
constexpr std::size_t kLatencySamples = 5000;

void fill_levels(OrderBook& book, Side side, std::size_t levels) {
    for (std::size_t i = 0; i < levels; ++i) {
        const Price price = side == Side::Buy
                                ? kBasePrice - static_cast<Price>(i)
                                : kBasePrice + static_cast<Price>(i);
        book.add_limit_order(i + 1, side, price, kOrderQuantity);
    }
}

void prepare_add_limit(OrderBook& book) {
    fill_levels(book, Side::Buy, kBookLevels - 1);
}

void run_add_limit(OrderBook& book) {
    book.add_limit_order(kBookLevels, Side::Buy,
                         kBasePrice - static_cast<Price>(kBookLevels), kOrderQuantity);
}

void prepare_cancel(OrderBook& book) {
    fill_levels(book, Side::Buy, kBookLevels);
}

void run_cancel(OrderBook& book) {
    book.cancel_order(kBookLevels / 2);
}

void prepare_asks(OrderBook& book) {
    fill_levels(book, Side::Sell, kBookLevels);
}

void run_match_limit(OrderBook& book) {
    book.add_limit_order(kBookLevels + 1, Side::Buy,
                         kBasePrice + static_cast<Price>(kBookLevels - 1), kSweepQuantity);
}

void run_market_sweep(OrderBook& book) {
    book.add_market_order(kBookLevels + 1, Side::Buy, kSweepQuantity);
}

std::vector<std::uint64_t> sample_latencies(void (*prepare)(OrderBook&), void (*run)(OrderBook&)) {
    OrderBook book;
    std::vector<std::uint64_t> samples;
    samples.reserve(kLatencySamples);
    for (std::size_t i = 0; i < kLatencySamples; ++i) {
        book = OrderBook{};
        prepare(book);
        const auto start = std::chrono::steady_clock::now();
        run(book);
        const auto stop = std::chrono::steady_clock::now();
        samples.push_back(static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start).count()));
    }
    return samples;
}

std::uint64_t percentile(const std::vector<std::uint64_t>& sorted, unsigned percent) {
    // Nearest-rank percentile: ceil(percent / 100 * count), converted to an index.
    const std::size_t rank = (percent * sorted.size() + 99) / 100;
    return sorted[rank - 1];
}

void report_latency(const char* name, std::vector<std::uint64_t> samples) {
    std::sort(samples.begin(), samples.end());
    std::printf("%-22s p50=%5llu ns  p95=%5llu ns  p99=%5llu ns\n", name,
                static_cast<unsigned long long>(percentile(samples, 50)),
                static_cast<unsigned long long>(percentile(samples, 95)),
                static_cast<unsigned long long>(percentile(samples, 99)));
}

}  // namespace

int main() {
    std::printf("single-op latency (%zu samples):\n", kLatencySamples);
    report_latency("add_limit_resting", sample_latencies(prepare_add_limit, run_add_limit));
    report_latency("cancel_order", sample_latencies(prepare_cancel, run_cancel));
    report_latency("match_limit_order", sample_latencies(prepare_asks, run_match_limit));
    report_latency("market_order_sweep", sample_latencies(prepare_asks, run_market_sweep));
    return 0;
}
