#include <iostream>

#include "edgepilot/protocol_version.hpp"

int main() {
    std::cout << "EdgePilot RT AI worker v0.1\n"
              << "Protocol version: " << edgepilot::kProtocolVersion << "\n";
    return 0;
}
