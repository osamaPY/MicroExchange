#include <iostream>
#include <string>

#include "microexchange/order_book.hpp"

int main() {
    using namespace microexchange;

    OrderBook book;
    book.add_limit_order(1, Side::Sell, 10100, 10);
    book.add_limit_order(2, Side::Sell, 10000, 5);
    book.add_limit_order(3, Side::Buy, 9900, 8);

    const MatchResult result = book.add_limit_order(4, Side::Buy, 10100, 16);
    for (const Trade& trade : result.trades) {
        std::cout << "trade qty=" << trade.quantity << " price=" << trade.price
                  << " resting=" << trade.resting_order_id
                  << " incoming=" << trade.incoming_order_id << '\n';
    }
    std::cout << "filled=" << result.filled << " resting=" << result.resting << '\n';

    const auto bid = book.best_bid();
    const auto ask = book.best_ask();
    std::cout << "best bid=" << (bid ? std::to_string(*bid) : "-")
              << " best ask=" << (ask ? std::to_string(*ask) : "-") << '\n';
    for (const Level& level : book.levels(Side::Buy)) {
        std::cout << "bid " << level.price << " x " << level.quantity << '\n';
    }
    for (const Level& level : book.levels(Side::Sell)) {
        std::cout << "ask " << level.price << " x " << level.quantity << '\n';
    }
    return 0;
}
