#include "microexchange/array_order_book.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <stdexcept>

#include "order_validation.hpp"

namespace microexchange {

bool ArrayOrderBook::better_price(Side side, Price a, Price b) noexcept {
    return side == Side::Buy ? a > b : a < b;
}

std::size_t ArrayOrderBook::find_level(const Levels& levels, Side side, Price price) noexcept {
    std::size_t low = 0;
    std::size_t high = levels.size();
    while (low < high) {
        const std::size_t mid = low + (high - low) / 2;
        if (better_price(side, levels[mid].price, price)) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return low;
}

Quantity ArrayOrderBook::match_incoming(Levels& opposite, Side resting_side, OrderId incoming_id,
                                        Quantity quantity, std::optional<Price> limit,
                                        std::vector<Trade>& trades) {
    std::size_t used_levels = 0;
    while (quantity != 0 && used_levels < opposite.size()) {
        PriceLevel& level = opposite[used_levels];
        if (limit.has_value()) {
            const bool crosses = resting_side == Side::Sell ? level.price <= *limit
                                                            : level.price >= *limit;
            if (!crosses) {
                break;
            }
        }
        while (quantity != 0 && !level.orders.empty()) {
            RestingOrder& order = level.orders.front();
            const Quantity traded = std::min(quantity, order.quantity);
            trades.push_back(Trade{order.id, incoming_id, level.price, traded});
            quantity -= traded;
            order.quantity -= traded;
            if (order.quantity == 0) {
                locations_.erase(order.id);
                level.orders.pop_front();
            }
        }
        if (level.orders.empty()) {
            ++used_levels;
        } else {
            break;
        }
    }
    if (used_levels != 0) {
        opposite.erase(opposite.begin(),
                       opposite.begin() + static_cast<std::ptrdiff_t>(used_levels));
    }
    return quantity;
}

MatchResult ArrayOrderBook::add_limit_order(OrderId id, Side side, Price price,
                                            Quantity quantity) {
    detail::validate_order_id(id);
    detail::validate_limit_price(price);
    detail::validate_quantity(quantity);
    detail::validate_id_not_active(locations_, id);

    MatchResult result;
    Quantity remaining = quantity;
    if (side == Side::Buy) {
        remaining = match_incoming(asks_, Side::Sell, id, remaining, price, result.trades);
        if (remaining != 0) {
            rest_order(id, Side::Buy, price, remaining);
            result.resting = remaining;
        }
    } else {
        remaining = match_incoming(bids_, Side::Buy, id, remaining, price, result.trades);
        if (remaining != 0) {
            rest_order(id, Side::Sell, price, remaining);
            result.resting = remaining;
        }
    }
    result.filled = quantity - remaining;
    return result;
}

MatchResult ArrayOrderBook::add_market_order(OrderId id, Side side, Quantity quantity) {
    detail::validate_order_id(id);
    detail::validate_quantity(quantity);
    detail::validate_id_not_active(locations_, id);

    MatchResult result;
    Quantity remaining = quantity;
    if (side == Side::Buy) {
        remaining = match_incoming(asks_, Side::Sell, id, remaining, std::nullopt, result.trades);
    } else {
        remaining = match_incoming(bids_, Side::Buy, id, remaining, std::nullopt, result.trades);
    }
    result.filled = quantity - remaining;
    result.cancelled = remaining;
    return result;
}

bool ArrayOrderBook::cancel_order(OrderId id) {
    const auto location_it = locations_.find(id);
    if (location_it == locations_.end()) {
        return false;
    }
    const OrderLocation location = location_it->second;
    locations_.erase(location_it);
    Levels& levels = location.side == Side::Buy ? bids_ : asks_;
    const std::size_t index = find_level(levels, location.side, location.price);
    PriceLevel& level = levels[index];
    for (auto order_it = level.orders.begin(); order_it != level.orders.end(); ++order_it) {
        if (order_it->id == id) {
            level.orders.erase(order_it);
            break;
        }
    }
    if (level.orders.empty()) {
        levels.erase(levels.begin() + static_cast<std::ptrdiff_t>(index));
    }
    return true;
}

std::optional<Price> ArrayOrderBook::best_bid() const noexcept {
    if (bids_.empty()) {
        return std::nullopt;
    }
    return bids_.front().price;
}

std::optional<Price> ArrayOrderBook::best_ask() const noexcept {
    if (asks_.empty()) {
        return std::nullopt;
    }
    return asks_.front().price;
}

std::vector<Level> ArrayOrderBook::levels(Side side) const {
    const Levels& levels = side == Side::Buy ? bids_ : asks_;
    std::vector<Level> result;
    result.reserve(levels.size());
    for (const PriceLevel& level : levels) {
        Quantity total = 0;
        for (const RestingOrder& order : level.orders) {
            total += order.quantity;
        }
        result.push_back(Level{level.price, total});
    }
    return result;
}

std::size_t ArrayOrderBook::active_order_count() const noexcept {
    return locations_.size();
}

void ArrayOrderBook::rest_order(OrderId id, Side side, Price price, Quantity quantity) {
    Levels& levels = side == Side::Buy ? bids_ : asks_;
    const std::size_t index = find_level(levels, side, price);
    if (index == levels.size() || levels[index].price != price) {
        levels.insert(levels.begin() + static_cast<std::ptrdiff_t>(index),
                      PriceLevel{price, {}});
    }
    levels[index].orders.push_back(RestingOrder{id, quantity});
    locations_.emplace(id, OrderLocation{side, price});
}

}  // namespace microexchange
