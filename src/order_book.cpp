#include "microexchange/order_book.hpp"

#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace microexchange {
namespace {

template <typename OppositeBook, typename Locations, typename Crosses>
Quantity match_incoming(OppositeBook& opposite, OrderId incoming_id, Quantity quantity,
                        Crosses crosses, std::vector<Trade>& trades, Locations& locations) {
    auto level_it = opposite.begin();
    while (quantity != 0 && level_it != opposite.end()) {
        const Price level_price = level_it->first;
        if (!crosses(level_price)) {
            break;
        }
        auto& queue = level_it->second;
        while (quantity != 0 && !queue.empty()) {
            auto order_it = queue.begin();
            const Quantity traded = std::min(quantity, order_it->quantity);
            trades.push_back(Trade{order_it->id, incoming_id, level_price, traded});
            quantity -= traded;
            order_it->quantity -= traded;
            if (order_it->quantity == 0) {
                locations.erase(order_it->id);
                queue.erase(order_it);
            }
        }
        if (queue.empty()) {
            level_it = opposite.erase(level_it);
        } else {
            ++level_it;
        }
    }
    return quantity;
}

}  // namespace

MatchResult OrderBook::add_limit_order(OrderId id, Side side, Price price, Quantity quantity) {
    if (id == 0) {
        throw std::invalid_argument("order id must be non-zero");
    }
    if (price <= 0) {
        throw std::invalid_argument("limit price must be positive");
    }
    if (quantity == 0) {
        throw std::invalid_argument("quantity must be positive");
    }
    if (locations_.find(id) != locations_.end()) {
        throw std::invalid_argument("order id is already active");
    }

    MatchResult result;
    Quantity remaining = quantity;
    if (side == Side::Buy) {
        remaining = match_incoming(asks_, id, remaining,
                                   [price](Price resting) { return resting <= price; },
                                   result.trades, locations_);
        if (remaining != 0) {
            rest_order(id, Side::Buy, price, remaining);
            result.resting = remaining;
        }
    } else {
        remaining = match_incoming(bids_, id, remaining,
                                   [price](Price resting) { return resting >= price; },
                                   result.trades, locations_);
        if (remaining != 0) {
            rest_order(id, Side::Sell, price, remaining);
            result.resting = remaining;
        }
    }
    result.filled = quantity - remaining;
    return result;
}

MatchResult OrderBook::add_market_order(OrderId id, Side side, Quantity quantity) {
    if (id == 0) {
        throw std::invalid_argument("order id must be non-zero");
    }
    if (quantity == 0) {
        throw std::invalid_argument("quantity must be positive");
    }
    if (locations_.find(id) != locations_.end()) {
        throw std::invalid_argument("order id is already active");
    }

    MatchResult result;
    Quantity remaining = quantity;
    const auto crosses_any = [](Price) { return true; };
    if (side == Side::Buy) {
        remaining = match_incoming(asks_, id, remaining, crosses_any, result.trades, locations_);
    } else {
        remaining = match_incoming(bids_, id, remaining, crosses_any, result.trades, locations_);
    }
    result.filled = quantity - remaining;
    result.cancelled = remaining;
    return result;
}

bool OrderBook::cancel_order(OrderId id) {
    auto location_it = locations_.find(id);
    if (location_it == locations_.end()) {
        return false;
    }
    const OrderLocation location = location_it->second;
    locations_.erase(location_it);
    if (location.side == Side::Buy) {
        auto book_it = bids_.find(location.price);
        book_it->second.erase(location.it);
        if (book_it->second.empty()) {
            bids_.erase(book_it);
        }
    } else {
        auto book_it = asks_.find(location.price);
        book_it->second.erase(location.it);
        if (book_it->second.empty()) {
            asks_.erase(book_it);
        }
    }
    return true;
}

std::optional<Price> OrderBook::best_bid() const noexcept {
    if (bids_.empty()) {
        return std::nullopt;
    }
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::best_ask() const noexcept {
    if (asks_.empty()) {
        return std::nullopt;
    }
    return asks_.begin()->first;
}

std::vector<Level> OrderBook::levels(Side side) const {
    std::vector<Level> result;
    const auto append = [&result](const auto& book) {
        result.reserve(book.size());
        for (const auto& [price, queue] : book) {
            Quantity total = 0;
            for (const auto& order : queue) {
                total += order.quantity;
            }
            result.push_back(Level{price, total});
        }
    };
    if (side == Side::Buy) {
        append(bids_);
    } else {
        append(asks_);
    }
    return result;
}

std::size_t OrderBook::active_order_count() const noexcept {
    return locations_.size();
}

void OrderBook::rest_order(OrderId id, Side side, Price price, Quantity quantity) {
    if (side == Side::Buy) {
        auto& queue = bids_[price];
        queue.push_back(RestingOrder{id, quantity});
        locations_.emplace(id, OrderLocation{side, price, std::prev(queue.end())});
    } else {
        auto& queue = asks_[price];
        queue.push_back(RestingOrder{id, quantity});
        locations_.emplace(id, OrderLocation{side, price, std::prev(queue.end())});
    }
}

}  // namespace microexchange
