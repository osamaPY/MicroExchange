#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <sstream>
#include <string>

#include "microexchange/order_book.hpp"
#include "microexchange/replay.hpp"

namespace py = pybind11;

namespace {

std::string replay_text(const std::string& text) {
    std::istringstream input(text);
    std::ostringstream output;
    microexchange::replay_events(input, output);
    return output.str();
}

}  // namespace

PYBIND11_MODULE(microexchange, m) {
    using namespace microexchange;

    m.doc() = "Python bindings for the MicroExchange limit order book";

    py::enum_<Side>(m, "Side")
        .value("Buy", Side::Buy)
        .value("Sell", Side::Sell);

    py::class_<Trade>(m, "Trade")
        .def_readonly("resting_order_id", &Trade::resting_order_id)
        .def_readonly("incoming_order_id", &Trade::incoming_order_id)
        .def_readonly("price", &Trade::price)
        .def_readonly("quantity", &Trade::quantity);

    py::class_<Level>(m, "Level")
        .def_readonly("price", &Level::price)
        .def_readonly("quantity", &Level::quantity);

    py::class_<MatchResult>(m, "MatchResult")
        .def_readonly("trades", &MatchResult::trades)
        .def_readonly("filled", &MatchResult::filled)
        .def_readonly("resting", &MatchResult::resting)
        .def_readonly("cancelled", &MatchResult::cancelled);

    py::class_<OrderBook>(m, "OrderBook")
        .def(py::init<>())
        .def("add_limit_order", &OrderBook::add_limit_order, py::arg("id"),
             py::arg("side"), py::arg("price"), py::arg("quantity"))
        .def("add_market_order", &OrderBook::add_market_order, py::arg("id"),
             py::arg("side"), py::arg("quantity"))
        .def("cancel_order", &OrderBook::cancel_order, py::arg("id"))
        .def("best_bid", &OrderBook::best_bid)
        .def("best_ask", &OrderBook::best_ask)
        .def("levels", &OrderBook::levels, py::arg("side"))
        .def("active_order_count", &OrderBook::active_order_count);

    m.def("replay_text", &replay_text, py::arg("text"),
          "Run an event log through a fresh order book and return the output text.");
}
