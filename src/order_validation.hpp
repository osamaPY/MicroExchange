#pragma once

#include <stdexcept>

#include "microexchange/order_book.hpp"

namespace microexchange::detail {

inline void validate_order_id(OrderId id) {
    if (id == 0) {
        throw std::invalid_argument("order id must be non-zero");
    }
}

inline void validate_limit_price(Price price) {
    if (price <= 0) {
        throw std::invalid_argument("limit price must be positive");
    }
}

inline void validate_quantity(Quantity quantity) {
    if (quantity == 0) {
        throw std::invalid_argument("quantity must be positive");
    }
}

template <typename Locations>
void validate_id_not_active(const Locations& locations, OrderId id) {
    if (locations.find(id) != locations.end()) {
        throw std::invalid_argument("order id is already active");
    }
}

}  // namespace microexchange::detail
