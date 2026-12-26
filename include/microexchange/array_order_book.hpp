#pragma once

#include <deque>
#include <optional>
#include <unordered_map>
#include <vector>

#include "microexchange/order_book.hpp"

namespace microexchange {

// Alternative order book that keeps each side as a sorted vector of price
// levels (best price at index 0) instead of an ordered map. It has the same
// matching rules and validation as OrderBook. Adding or removing a price level
// shifts the vector, while cancelling an order scans its price level linearly.
class ArrayOrderBook {
public:
    MatchResult add_limit_order(OrderId id, Side side, Price price, Quantity quantity);
    MatchResult add_market_order(OrderId id, Side side, Quantity quantity);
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

    struct PriceLevel {
        Price price;
        std::deque<RestingOrder> orders;
    };

    struct OrderLocation {
        Side side;
        Price price;
    };

    using Levels = std::vector<PriceLevel>;

    static bool better_price(Side side, Price a, Price b) noexcept;
    static std::size_t find_level(const Levels& levels, Side side, Price price) noexcept;

    Quantity match_incoming(Levels& opposite, Side resting_side, OrderId incoming_id,
                            Quantity quantity, std::optional<Price> limit,
                            std::vector<Trade>& trades);
    void rest_order(OrderId id, Side side, Price price, Quantity quantity);

    Levels bids_;
    Levels asks_;
    std::unordered_map<OrderId, OrderLocation> locations_;
};

}  // namespace microexchange
