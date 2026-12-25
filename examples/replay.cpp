#include <iostream>

#include "microexchange/replay.hpp"

int main() {
    microexchange::replay_events(std::cin, std::cout);
    return 0;
}
