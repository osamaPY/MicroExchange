#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

namespace microexchange {

using OrderId = std::uint64_t;
using Price = std::int64_t;
using Quantity = std::uint64_t;

enum class Side { Buy, Sell };

struct Trade {
    OrderId resting_order_id;
    OrderId incoming_order_id;
    Price price;
    Quantity quantity;
};

struct Level {
    Price price;
    Quantity quantity;
};

struct MatchResult {
    std::vector<Trade> trades;
    Quantity filled = 0;
    Quantity resting = 0;
    Quantity cancelled = 0;
};

class OrderBook {
public:
    // Adds a limit order and matches it against the opposite side at resting
    // prices. Any unfilled quantity rests on the book. Throws
    // std::invalid_argument for a zero id or quantity, a non-positive price,
    // or an id that is already active.
    MatchResult add_limit_order(OrderId id, Side side, Price price, Quantity quantity);

    // Adds a market order and matches it against the opposite side at any
    // price. Unfilled quantity is cancelled instead of resting.
    MatchResult add_market_order(OrderId id, Side side, Quantity quantity);

    // Removes an active order. Returns false when the id is not on the book.
    bool cancel_order(OrderId id);

    std::optional<Price> best_bid() const noexcept;
    std::optional<Price> best_ask() const noexcept;

    // Aggregated quantity at each resting price, best price first.
    std::vector<Level> levels(Side side) const;

    std::size_t active_order_count() const noexcept;

private:
    struct RestingOrder {
        OrderId id;
        Quantity quantity;
    };

    struct OrderLocation {
        Side side;
        Price price;
        std::list<RestingOrder>::iterator it;
    };

    using OrderQueue = std::list<RestingOrder>;
    using BidBook = std::map<Price, OrderQueue, std::greater<Price>>;
    using AskBook = std::map<Price, OrderQueue, std::less<Price>>;

    void rest_order(OrderId id, Side side, Price price, Quantity quantity);

    BidBook bids_;
    AskBook asks_;
    std::unordered_map<OrderId, OrderLocation> locations_;
};

}  // namespace microexchange
