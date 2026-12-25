#include <gtest/gtest.h>

#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

#include "microexchange/replay.hpp"

namespace microexchange {
namespace {

std::string run_replay(std::string_view input) {
    std::istringstream in{std::string(input)};
    std::ostringstream out;
    replay_events(in, out);
    return out.str();
}

void expect_replay_error(std::string_view input, const std::string& expected) {
    try {
        run_replay(input);
        ADD_FAILURE() << "expected error: " << expected;
    } catch (const std::runtime_error& error) {
        EXPECT_EQ(std::string(error.what()), expected);
    }
}

TEST(Replay, AppliesEventsInOrder) {
    const std::string output = run_replay(
        "# header comment\n"
        "\n"
        "  limit\t1   sell 100 5  \n"
        "limit 2 buy 105 7\n"
        "market 3 sell 3\n"
        "cancel 4\n");

    EXPECT_EQ(output,
              "result filled=0 resting=5 cancelled=0\n"
              "trade resting=1 incoming=2 price=100 qty=5\n"
              "result filled=5 resting=2 cancelled=0\n"
              "trade resting=2 incoming=3 price=105 qty=2\n"
              "result filled=2 resting=0 cancelled=1\n"
              "cancel id=4 ok=0\n");
}

TEST(Replay, SameInputGivesSameOutput) {
    const std::string input =
        "limit 1 buy 99 2\r\n"
        "limit 2 sell 101 3\n"
        "limit 3 buy 101 4\n"
        "market 4 sell 1\n"
        "cancel 2\n";

    const std::string first = run_replay(input);
    const std::string second = run_replay(input);

    EXPECT_EQ(first, second);
    EXPECT_EQ(first,
              "result filled=0 resting=2 cancelled=0\n"
              "result filled=0 resting=3 cancelled=0\n"
              "trade resting=2 incoming=3 price=101 qty=3\n"
              "result filled=3 resting=1 cancelled=0\n"
              "trade resting=3 incoming=4 price=101 qty=1\n"
              "result filled=1 resting=0 cancelled=0\n"
              "cancel id=2 ok=0\n");
}

TEST(Replay, MalformedLineReportsLineNumber) {
    expect_replay_error(
        "\n"
        "# comment\n"
        "limit 1 buy 100\n",
        "line 3: limit expects: limit <id> <buy|sell> <price> <qty>");
}

TEST(Replay, RejectsBadCommandsAndArguments) {
    expect_replay_error("foo 1\n", "line 1: unknown command 'foo'");
    expect_replay_error("market 1 hold 5\n",
                        "line 1: invalid side 'hold', expected buy or sell");
    expect_replay_error("cancel abc\n", "line 1: invalid order id 'abc'");
    expect_replay_error("limit 1 buy 100 1x\n", "line 1: invalid quantity '1x'");
    expect_replay_error("limit 1 buy 0 1\n", "line 1: limit price must be positive");
    expect_replay_error("limit 1 sell 100 2\nlimit 1 sell 100 2\n",
                        "line 2: order id is already active");
}

}  // namespace
}  // namespace microexchange
