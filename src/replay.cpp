#include "microexchange/replay.hpp"

#include <charconv>
#include <cstddef>
#include <istream>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "microexchange/order_book.hpp"

namespace microexchange {
namespace {

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

std::vector<std::string_view> split_tokens(std::string_view text) {
    std::vector<std::string_view> tokens;
    std::size_t pos = 0;
    while (pos < text.size()) {
        const auto start = text.find_first_not_of(" \t", pos);
        if (start == std::string_view::npos) {
            break;
        }
        const auto end = text.find_first_of(" \t", start);
        if (end == std::string_view::npos) {
            tokens.push_back(text.substr(start));
            break;
        }
        tokens.push_back(text.substr(start, end - start));
        pos = end + 1;
    }
    return tokens;
}

template <typename Integer>
Integer parse_integer(std::string_view token, const char* what) {
    Integer value{};
    const char* begin = token.data();
    const char* end = token.data() + token.size();
    const auto [ptr, error] = std::from_chars(begin, end, value);
    if (token.empty() || error != std::errc{} || ptr != end) {
        throw std::invalid_argument("invalid " + std::string(what) + " '" +
                                    std::string(token) + "'");
    }
    return value;
}

Side parse_side(std::string_view token) {
    if (token == "buy") {
        return Side::Buy;
    }
    if (token == "sell") {
        return Side::Sell;
    }
    throw std::invalid_argument("invalid side '" + std::string(token) +
                                "', expected buy or sell");
}

void write_result(std::ostream& output, const MatchResult& result) {
    for (const Trade& trade : result.trades) {
        output << "trade resting=" << trade.resting_order_id
               << " incoming=" << trade.incoming_order_id
               << " price=" << trade.price << " qty=" << trade.quantity
               << '\n';
    }
    output << "result filled=" << result.filled << " resting=" << result.resting
           << " cancelled=" << result.cancelled << '\n';
}

}  // namespace

void replay_events(std::istream& input, std::ostream& output) {
    OrderBook book;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        const std::string_view trimmed = trim(line);
        if (trimmed.empty() || trimmed.front() == '#') {
            continue;
        }
        const std::vector<std::string_view> tokens = split_tokens(trimmed);
        try {
            if (tokens[0] == "limit") {
                if (tokens.size() != 5) {
                    throw std::invalid_argument(
                        "limit expects: limit <id> <buy|sell> <price> <qty>");
                }
                const OrderId id = parse_integer<OrderId>(tokens[1], "order id");
                const Side side = parse_side(tokens[2]);
                const Price price = parse_integer<Price>(tokens[3], "price");
                const Quantity quantity =
                    parse_integer<Quantity>(tokens[4], "quantity");
                write_result(output, book.add_limit_order(id, side, price, quantity));
            } else if (tokens[0] == "market") {
                if (tokens.size() != 4) {
                    throw std::invalid_argument(
                        "market expects: market <id> <buy|sell> <qty>");
                }
                const OrderId id = parse_integer<OrderId>(tokens[1], "order id");
                const Side side = parse_side(tokens[2]);
                const Quantity quantity =
                    parse_integer<Quantity>(tokens[3], "quantity");
                write_result(output, book.add_market_order(id, side, quantity));
            } else if (tokens[0] == "cancel") {
                if (tokens.size() != 2) {
                    throw std::invalid_argument("cancel expects: cancel <id>");
                }
                const OrderId id = parse_integer<OrderId>(tokens[1], "order id");
                output << "cancel id=" << id
                       << " ok=" << (book.cancel_order(id) ? 1 : 0) << '\n';
            } else {
                throw std::invalid_argument("unknown command '" +
                                            std::string(tokens[0]) + "'");
            }
        } catch (const std::invalid_argument& error) {
            throw std::runtime_error("line " + std::to_string(line_number) + ": " +
                                     error.what());
        }
    }
}

}  // namespace microexchange
