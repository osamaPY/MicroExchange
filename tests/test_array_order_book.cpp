#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

#include "microexchange/array_order_book.hpp"
#include "microexchange/order_book.hpp"

namespace microexchange {
namespace {

void expect_levels(const std::vector<Level>& actual,
                   const std::vector<std::pair<Price, Quantity>>& expected) {
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(actual[i].price, expected[i].first) << "level " << i;
        EXPECT_EQ(actual[i].quantity, expected[i].second) << "level " << i;
    }
}

void expect_same_levels(const std::vector<Level>& expected, const std::vector<Level>& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(expected[i].price, actual[i].price) << "level " << i;
        EXPECT_EQ(expected[i].quantity, actual[i].quantity) << "level " << i;
    }
}

void expect_same_result(const MatchResult& expected, const MatchResult& actual) {
    ASSERT_EQ(expected.trades.size(), actual.trades.size());
    for (std::size_t i = 0; i < expected.trades.size(); ++i) {
        EXPECT_EQ(expected.trades[i].resting_order_id, actual.trades[i].resting_order_id);
        EXPECT_EQ(expected.trades[i].incoming_order_id, actual.trades[i].incoming_order_id);
        EXPECT_EQ(expected.trades[i].price, actual.trades[i].price);
        EXPECT_EQ(expected.trades[i].quantity, actual.trades[i].quantity);
    }
    EXPECT_EQ(expected.filled, actual.filled);
    EXPECT_EQ(expected.resting, actual.resting);
    EXPECT_EQ(expected.cancelled, actual.cancelled);
}

void expect_same_book(const OrderBook& expected, const ArrayOrderBook& actual) {
    EXPECT_EQ(expected.best_bid().has_value(), actual.best_bid().has_value());
    if (expected.best_bid().has_value() && actual.best_bid().has_value()) {
        EXPECT_EQ(*expected.best_bid(), *actual.best_bid());
    }
    EXPECT_EQ(expected.best_ask().has_value(), actual.best_ask().has_value());
    if (expected.best_ask().has_value() && actual.best_ask().has_value()) {
        EXPECT_EQ(*expected.best_ask(), *actual.best_ask());
    }
    EXPECT_EQ(expected.active_order_count(), actual.active_order_count());
    expect_same_levels(expected.levels(Side::Buy), actual.levels(Side::Buy));
    expect_same_levels(expected.levels(Side::Sell), actual.levels(Side::Sell));
}

TEST(ArrayOrderBook, MatchesOrderBookOnRandomMixedFlow) {
    OrderBook map_book;
    ArrayOrderBook array_book;
    std::mt19937 rng(11);
    std::uniform_int_distribution<int> price_dist(90, 110);
    std::uniform_int_distribution<int> qty_dist(1, 10);
    std::uniform_int_distribution<int> side_dist(0, 1);
    std::uniform_int_distribution<int> kind_dist(0, 9);
    std::uniform_int_distribution<int> cancel_dist(0, 4);

    OrderId next_id = 1;
    Quantity traded_volume = 0;
    std::size_t cancelled_orders = 0;

    for (int step = 0; step < 2000; ++step) {
        if (next_id > 1 && cancel_dist(rng) == 0) {
            std::uniform_int_distribution<OrderId> id_dist(1, next_id - 1);
            const OrderId id = id_dist(rng);
            const bool map_cancelled = map_book.cancel_order(id);
            const bool array_cancelled = array_book.cancel_order(id);
            EXPECT_EQ(map_cancelled, array_cancelled);
            if (map_cancelled) {
                ++cancelled_orders;
            }
            expect_same_book(map_book, array_book);
            continue;
        }

        const OrderId id = next_id++;
        const Side side = side_dist(rng) == 0 ? Side::Buy : Side::Sell;
        const Quantity quantity = static_cast<Quantity>(qty_dist(rng));
        const Price price = static_cast<Price>(price_dist(rng));
        MatchResult map_result;
        MatchResult array_result;
        if (kind_dist(rng) == 0) {
            map_result = map_book.add_market_order(id, side, quantity);
            array_result = array_book.add_market_order(id, side, quantity);
        } else {
            map_result = map_book.add_limit_order(id, side, price, quantity);
            array_result = array_book.add_limit_order(id, side, price, quantity);
        }
        expect_same_result(map_result, array_result);
        expect_same_book(map_book, array_book);
        traded_volume += map_result.filled;
    }

    EXPECT_GT(traded_volume, 0u);
    EXPECT_GT(cancelled_orders, 0u);
}

TEST(ArrayOrderBook, InvalidOrdersAreRejected) {
    ArrayOrderBook book;

    EXPECT_THROW(book.add_limit_order(0, Side::Buy, 100, 1), std::invalid_argument);
    EXPECT_THROW(book.add_limit_order(1, Side::Buy, 0, 1), std::invalid_argument);
    EXPECT_THROW(book.add_limit_order(1, Side::Buy, -1, 1), std::invalid_argument);
    EXPECT_THROW(book.add_limit_order(1, Side::Buy, 100, 0), std::invalid_argument);
    EXPECT_THROW(book.add_market_order(0, Side::Sell, 1), std::invalid_argument);
    EXPECT_THROW(book.add_market_order(1, Side::Sell, 0), std::invalid_argument);

    book.add_limit_order(1, Side::Buy, 100, 1);
    EXPECT_THROW(book.add_limit_order(1, Side::Sell, 101, 1), std::invalid_argument);
    EXPECT_THROW(book.add_market_order(1, Side::Sell, 1), std::invalid_argument);
    EXPECT_EQ(book.active_order_count(), 1u);
    expect_levels(book.levels(Side::Buy), {{100, 1}});
}

TEST(ArrayOrderBook, CancelRemovesLevelAndKeepsFifoOrder) {
    ArrayOrderBook book;
    book.add_limit_order(1, Side::Sell, 102, 1);
    book.add_limit_order(2, Side::Sell, 100, 1);
    book.add_limit_order(3, Side::Sell, 100, 2);
    book.add_limit_order(4, Side::Sell, 100, 2);
    book.add_limit_order(5, Side::Sell, 101, 1);

    EXPECT_TRUE(book.cancel_order(3));
    EXPECT_FALSE(book.cancel_order(3));
    EXPECT_FALSE(book.cancel_order(99));
    expect_levels(book.levels(Side::Sell), {{100, 3}, {101, 1}, {102, 1}});

    const MatchResult result = book.add_market_order(6, Side::Buy, 4);
    ASSERT_EQ(result.trades.size(), 3u);
    EXPECT_EQ(result.trades[0].resting_order_id, 2u);
    EXPECT_EQ(result.trades[0].quantity, 1u);
    EXPECT_EQ(result.trades[1].resting_order_id, 4u);
    EXPECT_EQ(result.trades[1].quantity, 2u);
    EXPECT_EQ(result.trades[2].resting_order_id, 5u);
    EXPECT_EQ(result.trades[2].quantity, 1u);
    EXPECT_EQ(result.filled, 4u);
    expect_levels(book.levels(Side::Sell), {{102, 1}});
    EXPECT_EQ(book.active_order_count(), 1u);
}

}  // namespace
}  // namespace microexchange
