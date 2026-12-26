#include "microexchange/array_order_book.hpp"
#include "microexchange/order_book.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

using microexchange::ArrayOrderBook;
using microexchange::OrderBook;
using microexchange::Price;
using microexchange::Quantity;
using microexchange::Side;

constexpr Price kBasePrice = 10000;
constexpr Quantity kOrderQuantity = 10;
constexpr std::size_t kBookLevels = 100;
constexpr Quantity kSweepQuantity = 10 * kOrderQuantity;
constexpr std::size_t kLatencySamples = 5000;

template <typename Book>
void fill_levels(Book& book, Side side, std::size_t levels) {
    for (std::size_t i = 0; i < levels; ++i) {
        const Price price = side == Side::Buy
                                ? kBasePrice - static_cast<Price>(i)
                                : kBasePrice + static_cast<Price>(i);
        book.add_limit_order(i + 1, side, price, kOrderQuantity);
    }
}

template <typename Book>
void prepare_add_limit(Book& book) {
    fill_levels(book, Side::Buy, kBookLevels - 1);
}

template <typename Book>
void run_add_limit(Book& book) {
    book.add_limit_order(kBookLevels, Side::Buy,
                         kBasePrice - static_cast<Price>(kBookLevels), kOrderQuantity);
}

template <typename Book>
void prepare_cancel(Book& book) {
    fill_levels(book, Side::Buy, kBookLevels);
}

template <typename Book>
void run_cancel(Book& book) {
    book.cancel_order(kBookLevels / 2);
}

template <typename Book>
void prepare_deep_cancel(Book& book) {
    for (std::size_t i = 0; i < kBookLevels; ++i) {
        book.add_limit_order(i + 1, Side::Buy, kBasePrice, kOrderQuantity);
    }
}

template <typename Book>
void run_deep_cancel(Book& book) {
    book.cancel_order(kBookLevels / 2);
}

template <typename Book>
void prepare_asks(Book& book) {
    fill_levels(book, Side::Sell, kBookLevels);
}

template <typename Book>
void run_match_limit(Book& book) {
    book.add_limit_order(kBookLevels + 1, Side::Buy,
                         kBasePrice + static_cast<Price>(kBookLevels - 1), kSweepQuantity);
}

template <typename Book>
void run_market_sweep(Book& book) {
    book.add_market_order(kBookLevels + 1, Side::Buy, kSweepQuantity);
}

template <typename Book>
std::vector<std::uint64_t> sample_latencies(void (*prepare)(Book&), void (*run)(Book&)) {
    Book book;
    std::vector<std::uint64_t> samples;
    samples.reserve(kLatencySamples);
    for (std::size_t i = 0; i < kLatencySamples; ++i) {
        book = Book{};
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
    std::printf("  %-22s p50=%5llu ns  p95=%5llu ns  p99=%5llu ns\n", name,
                static_cast<unsigned long long>(percentile(samples, 50)),
                static_cast<unsigned long long>(percentile(samples, 95)),
                static_cast<unsigned long long>(percentile(samples, 99)));
}

template <typename Book>
void report_book(const char* label) {
    std::printf("%s:\n", label);
    report_latency("add_limit_resting",
                   sample_latencies<Book>(prepare_add_limit<Book>, run_add_limit<Book>));
    report_latency("cancel_order",
                   sample_latencies<Book>(prepare_cancel<Book>, run_cancel<Book>));
    report_latency("cancel_deep_level",
                   sample_latencies<Book>(prepare_deep_cancel<Book>, run_deep_cancel<Book>));
    report_latency("match_limit_order",
                   sample_latencies<Book>(prepare_asks<Book>, run_match_limit<Book>));
    report_latency("market_order_sweep",
                   sample_latencies<Book>(prepare_asks<Book>, run_market_sweep<Book>));
}

}  // namespace

int main() {
    std::printf("single-op latency (%zu samples):\n", kLatencySamples);
    report_book<OrderBook>("OrderBook (std::map levels + std::list orders)");
    report_book<ArrayOrderBook>("ArrayOrderBook (sorted vector levels + std::deque orders)");
    return 0;
}
