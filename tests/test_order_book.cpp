#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <random>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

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

TEST(OrderBook, LimitOrderRestsWhenBookIsEmpty) {
    OrderBook book;

    const MatchResult result = book.add_limit_order(1, Side::Buy, 100, 7);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.filled, 0u);
    EXPECT_EQ(result.resting, 7u);
    EXPECT_EQ(result.cancelled, 0u);
    ASSERT_TRUE(book.best_bid().has_value());
    EXPECT_EQ(*book.best_bid(), 100);
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_EQ(book.active_order_count(), 1u);
    expect_levels(book.levels(Side::Buy), {{100, 7}});
    EXPECT_TRUE(book.levels(Side::Sell).empty());
}

TEST(OrderBook, BuyLimitMatchesAskAtRestingPrice) {
    OrderBook book;
    book.add_limit_order(1, Side::Sell, 100, 5);

    const MatchResult result = book.add_limit_order(2, Side::Buy, 105, 5);

    ASSERT_EQ(result.trades.size(), 1u);
    EXPECT_EQ(result.trades[0].resting_order_id, 1u);
    EXPECT_EQ(result.trades[0].incoming_order_id, 2u);
    EXPECT_EQ(result.trades[0].price, 100);
    EXPECT_EQ(result.trades[0].quantity, 5u);
    EXPECT_EQ(result.filled, 5u);
    EXPECT_EQ(result.resting, 0u);
    EXPECT_EQ(result.cancelled, 0u);
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_EQ(book.active_order_count(), 0u);
}

TEST(OrderBook, MarketBuyTakesLowestAsksFirst) {
    OrderBook book;
    book.add_limit_order(1, Side::Sell, 102, 3);
    book.add_limit_order(2, Side::Sell, 100, 1);
    book.add_limit_order(3, Side::Sell, 101, 2);

    const MatchResult result = book.add_market_order(4, Side::Buy, 4);

    ASSERT_EQ(result.trades.size(), 3u);
    EXPECT_EQ(result.trades[0].resting_order_id, 2u);
    EXPECT_EQ(result.trades[0].price, 100);
    EXPECT_EQ(result.trades[0].quantity, 1u);
    EXPECT_EQ(result.trades[1].resting_order_id, 3u);
    EXPECT_EQ(result.trades[1].price, 101);
    EXPECT_EQ(result.trades[1].quantity, 2u);
    EXPECT_EQ(result.trades[2].resting_order_id, 1u);
    EXPECT_EQ(result.trades[2].price, 102);
    EXPECT_EQ(result.trades[2].quantity, 1u);
    EXPECT_EQ(result.filled, 4u);
    EXPECT_EQ(result.cancelled, 0u);
    ASSERT_TRUE(book.best_ask().has_value());
    EXPECT_EQ(*book.best_ask(), 102);
    expect_levels(book.levels(Side::Sell), {{102, 2}});
    EXPECT_EQ(book.active_order_count(), 1u);
}

TEST(OrderBook, SamePriceLevelIsFifo) {
    OrderBook book;
    book.add_limit_order(1, Side::Sell, 100, 2);
    book.add_limit_order(2, Side::Sell, 100, 3);

    const MatchResult first = book.add_limit_order(3, Side::Buy, 100, 4);
    ASSERT_EQ(first.trades.size(), 2u);
    EXPECT_EQ(first.trades[0].resting_order_id, 1u);
    EXPECT_EQ(first.trades[0].quantity, 2u);
    EXPECT_EQ(first.trades[1].resting_order_id, 2u);
    EXPECT_EQ(first.trades[1].quantity, 2u);
    EXPECT_EQ(first.resting, 0u);
    expect_levels(book.levels(Side::Sell), {{100, 1}});

    book.add_limit_order(4, Side::Sell, 100, 1);
    const MatchResult second = book.add_market_order(5, Side::Buy, 2);
    ASSERT_EQ(second.trades.size(), 2u);
    EXPECT_EQ(second.trades[0].resting_order_id, 2u);
    EXPECT_EQ(second.trades[0].quantity, 1u);
    EXPECT_EQ(second.trades[1].resting_order_id, 4u);
    EXPECT_EQ(second.trades[1].quantity, 1u);
    EXPECT_EQ(book.active_order_count(), 0u);
}

TEST(OrderBook, PartialFillLeavesRemainderOnBook) {
    OrderBook book;
    book.add_limit_order(1, Side::Buy, 100, 10);

    const MatchResult seller = book.add_limit_order(2, Side::Sell, 100, 4);

    ASSERT_EQ(seller.trades.size(), 1u);
    EXPECT_EQ(seller.trades[0].price, 100);
    EXPECT_EQ(seller.trades[0].quantity, 4u);
    EXPECT_EQ(seller.filled, 4u);
    EXPECT_EQ(seller.resting, 0u);
    expect_levels(book.levels(Side::Buy), {{100, 6}});
    EXPECT_EQ(book.active_order_count(), 1u);

    const MatchResult rest = book.add_market_order(3, Side::Sell, 6);
    ASSERT_EQ(rest.trades.size(), 1u);
    EXPECT_EQ(rest.trades[0].resting_order_id, 1u);
    EXPECT_EQ(rest.trades[0].quantity, 6u);
    EXPECT_EQ(rest.filled, 6u);
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_EQ(book.active_order_count(), 0u);
}

TEST(OrderBook, SellLimitMatchesBidsFromHighestPrice) {
    OrderBook book;
    book.add_limit_order(1, Side::Buy, 99, 2);
    book.add_limit_order(2, Side::Buy, 101, 2);
    book.add_limit_order(3, Side::Buy, 100, 2);

    const MatchResult result = book.add_limit_order(4, Side::Sell, 99, 5);

    ASSERT_EQ(result.trades.size(), 3u);
    EXPECT_EQ(result.trades[0].resting_order_id, 2u);
    EXPECT_EQ(result.trades[0].price, 101);
    EXPECT_EQ(result.trades[0].quantity, 2u);
    EXPECT_EQ(result.trades[1].resting_order_id, 3u);
    EXPECT_EQ(result.trades[1].price, 100);
    EXPECT_EQ(result.trades[1].quantity, 2u);
    EXPECT_EQ(result.trades[2].resting_order_id, 1u);
    EXPECT_EQ(result.trades[2].price, 99);
    EXPECT_EQ(result.trades[2].quantity, 1u);
    EXPECT_EQ(result.filled, 5u);
    EXPECT_EQ(result.resting, 0u);
    expect_levels(book.levels(Side::Buy), {{99, 1}});
}

TEST(OrderBook, NonCrossingSellLimitRests) {
    OrderBook book;
    book.add_limit_order(1, Side::Buy, 100, 5);

    const MatchResult result = book.add_limit_order(2, Side::Sell, 101, 3);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.filled, 0u);
    EXPECT_EQ(result.resting, 3u);
    ASSERT_TRUE(book.best_bid().has_value());
    ASSERT_TRUE(book.best_ask().has_value());
    EXPECT_EQ(*book.best_bid(), 100);
    EXPECT_EQ(*book.best_ask(), 101);
}

TEST(OrderBook, MarketBuyCancelsUnfilledRemainder) {
    OrderBook book;
    book.add_limit_order(1, Side::Sell, 100, 3);

    const MatchResult result = book.add_market_order(2, Side::Buy, 5);

    EXPECT_EQ(result.filled, 3u);
    EXPECT_EQ(result.resting, 0u);
    EXPECT_EQ(result.cancelled, 2u);
    ASSERT_EQ(result.trades.size(), 1u);
    EXPECT_EQ(result.trades[0].quantity, 3u);
    EXPECT_EQ(book.active_order_count(), 0u);
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_FALSE(book.best_bid().has_value());
}

TEST(OrderBook, MarketSellCancelsUnfilledRemainder) {
    OrderBook book;
    book.add_limit_order(1, Side::Buy, 99, 2);
    book.add_limit_order(2, Side::Buy, 98, 1);

    const MatchResult result = book.add_market_order(3, Side::Sell, 5);

    ASSERT_EQ(result.trades.size(), 2u);
    EXPECT_EQ(result.trades[0].price, 99);
    EXPECT_EQ(result.trades[1].price, 98);
    EXPECT_EQ(result.filled, 3u);
    EXPECT_EQ(result.cancelled, 2u);
    EXPECT_EQ(result.resting, 0u);
    EXPECT_EQ(book.active_order_count(), 0u);
}

TEST(OrderBook, MarketOrderOnEmptyBookCancelsEverything) {
    OrderBook book;

    const MatchResult result = book.add_market_order(1, Side::Buy, 4);

    EXPECT_TRUE(result.trades.empty());
    EXPECT_EQ(result.filled, 0u);
    EXPECT_EQ(result.resting, 0u);
    EXPECT_EQ(result.cancelled, 4u);
    EXPECT_EQ(book.active_order_count(), 0u);
}

TEST(OrderBook, CancelRemovesOrderAndFreesId) {
    OrderBook book;
    book.add_limit_order(1, Side::Buy, 100, 5);

    EXPECT_TRUE(book.cancel_order(1));
    EXPECT_FALSE(book.cancel_order(1));
    EXPECT_FALSE(book.cancel_order(99));
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_TRUE(book.levels(Side::Buy).empty());
    EXPECT_EQ(book.active_order_count(), 0u);

    const MatchResult reused = book.add_limit_order(1, Side::Sell, 105, 2);
    EXPECT_EQ(reused.resting, 2u);
    EXPECT_EQ(book.active_order_count(), 1u);
}

TEST(OrderBook, CancelKeepsFifoOrderOfRemainingOrders) {
    OrderBook book;
    book.add_limit_order(1, Side::Sell, 100, 1);
    book.add_limit_order(2, Side::Sell, 100, 2);
    book.add_limit_order(3, Side::Sell, 100, 2);

    EXPECT_TRUE(book.cancel_order(2));
    expect_levels(book.levels(Side::Sell), {{100, 3}});

    const MatchResult result = book.add_market_order(4, Side::Buy, 3);
    ASSERT_EQ(result.trades.size(), 2u);
    EXPECT_EQ(result.trades[0].resting_order_id, 1u);
    EXPECT_EQ(result.trades[0].quantity, 1u);
    EXPECT_EQ(result.trades[1].resting_order_id, 3u);
    EXPECT_EQ(result.trades[1].quantity, 2u);
}

TEST(OrderBook, CancelBestLevelFallsBackToNextPrice) {
    OrderBook book;
    book.add_limit_order(1, Side::Buy, 100, 2);
    book.add_limit_order(2, Side::Buy, 99, 3);

    EXPECT_TRUE(book.cancel_order(1));

    ASSERT_TRUE(book.best_bid().has_value());
    EXPECT_EQ(*book.best_bid(), 99);
    expect_levels(book.levels(Side::Buy), {{99, 3}});
}

TEST(OrderBook, InvalidOrdersAreRejected) {
    OrderBook book;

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

TEST(OrderBook, LimitSweepsThenRestsRemainder) {
    OrderBook book;
    book.add_limit_order(1, Side::Sell, 100, 2);
    book.add_limit_order(2, Side::Sell, 101, 3);

    const MatchResult result = book.add_limit_order(3, Side::Buy, 101, 10);

    ASSERT_EQ(result.trades.size(), 2u);
    EXPECT_EQ(result.trades[0].price, 100);
    EXPECT_EQ(result.trades[0].quantity, 2u);
    EXPECT_EQ(result.trades[1].price, 101);
    EXPECT_EQ(result.trades[1].quantity, 3u);
    EXPECT_EQ(result.filled, 5u);
    EXPECT_EQ(result.resting, 5u);
    EXPECT_FALSE(book.best_ask().has_value());
    ASSERT_TRUE(book.best_bid().has_value());
    EXPECT_EQ(*book.best_bid(), 101);
    expect_levels(book.levels(Side::Buy), {{101, 5}});

    const MatchResult seller = book.add_market_order(4, Side::Sell, 2);
    ASSERT_EQ(seller.trades.size(), 1u);
    EXPECT_EQ(seller.trades[0].price, 101);
    EXPECT_EQ(seller.trades[0].quantity, 2u);
    expect_levels(book.levels(Side::Buy), {{101, 3}});
}

TEST(OrderBook, ReusedIdWorksAfterFullFill) {
    OrderBook book;
    book.add_limit_order(1, Side::Buy, 100, 2);
    book.add_limit_order(2, Side::Sell, 100, 2);

    const MatchResult result = book.add_limit_order(1, Side::Sell, 105, 1);

    EXPECT_EQ(result.filled, 0u);
    EXPECT_EQ(result.resting, 1u);
    ASSERT_TRUE(book.best_ask().has_value());
    EXPECT_EQ(*book.best_ask(), 105);
}

TEST(OrderBook, LevelsAggregateQuantityBestPriceFirst) {
    OrderBook book;
    book.add_limit_order(1, Side::Buy, 99, 2);
    book.add_limit_order(2, Side::Buy, 100, 1);
    book.add_limit_order(3, Side::Buy, 99, 3);
    book.add_limit_order(4, Side::Sell, 102, 4);
    book.add_limit_order(5, Side::Sell, 101, 1);
    book.add_limit_order(6, Side::Sell, 102, 2);

    expect_levels(book.levels(Side::Buy), {{100, 1}, {99, 5}});
    expect_levels(book.levels(Side::Sell), {{101, 1}, {102, 6}});
}

TEST(OrderBook, MixedFlowKeepsBookUncrossedAndQuantitiesConserved) {
    OrderBook book;
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> price_dist(90, 110);
    std::uniform_int_distribution<int> qty_dist(1, 10);
    std::uniform_int_distribution<int> side_dist(0, 1);
    std::uniform_int_distribution<int> kind_dist(0, 9);
    std::uniform_int_distribution<int> cancel_dist(0, 9);

    std::unordered_map<OrderId, Quantity> resting_remaining;
    OrderId next_id = 1;
    Quantity traded_volume = 0;

    for (int step = 0; step < 2000; ++step) {
        if (!resting_remaining.empty() && cancel_dist(rng) == 0) {
            const std::size_t index =
                static_cast<std::size_t>(rng()) % resting_remaining.size();
            auto it = resting_remaining.begin();
            std::advance(it, static_cast<std::ptrdiff_t>(index));
            const OrderId id = it->first;
            resting_remaining.erase(it);
            EXPECT_TRUE(book.cancel_order(id));
            EXPECT_EQ(book.active_order_count(), resting_remaining.size());
            continue;
        }

        const OrderId id = next_id++;
        const Side side = side_dist(rng) == 0 ? Side::Buy : Side::Sell;
        const Quantity quantity = static_cast<Quantity>(qty_dist(rng));
        const Price price = static_cast<Price>(price_dist(rng));
        const MatchResult result =
            kind_dist(rng) == 0 ? book.add_market_order(id, side, quantity)
                                : book.add_limit_order(id, side, price, quantity);

        Quantity trade_volume = 0;
        for (const Trade& trade : result.trades) {
            EXPECT_GT(trade.quantity, 0u);
            auto resting_it = resting_remaining.find(trade.resting_order_id);
            ASSERT_NE(resting_it, resting_remaining.end());
            ASSERT_GE(resting_it->second, trade.quantity);
            resting_it->second -= trade.quantity;
            if (resting_it->second == 0) {
                resting_remaining.erase(resting_it);
            }
            trade_volume += trade.quantity;
        }
        EXPECT_EQ(trade_volume, result.filled);
        EXPECT_EQ(result.filled + result.resting + result.cancelled, quantity);
        if (result.resting != 0) {
            resting_remaining.emplace(id, result.resting);
        }
        traded_volume += result.filled;
        if (book.best_bid().has_value() && book.best_ask().has_value()) {
            EXPECT_LT(*book.best_bid(), *book.best_ask());
        }
        Quantity book_quantity = 0;
        for (const Level& level : book.levels(Side::Buy)) {
            book_quantity += level.quantity;
        }
        for (const Level& level : book.levels(Side::Sell)) {
            book_quantity += level.quantity;
        }
        Quantity expected_quantity = 0;
        for (const auto& entry : resting_remaining) {
            expected_quantity += entry.second;
        }
        EXPECT_EQ(book_quantity, expected_quantity);
        EXPECT_EQ(book.active_order_count(), resting_remaining.size());
    }

    EXPECT_GT(traded_volume, 0u);
}

}  // namespace
}  // namespace microexchange
