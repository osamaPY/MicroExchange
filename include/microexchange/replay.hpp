#pragma once

#include <iosfwd>

namespace microexchange {

// Runs a text event log through a fresh order book and writes the result of
// each event to the output stream. Blank lines and lines starting with '#'
// are ignored. Throws std::runtime_error on the first malformed line, with
// the line number in the message.
void replay_events(std::istream& input, std::ostream& output);

}  // namespace microexchange
