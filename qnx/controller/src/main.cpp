#include <iostream>
#include <sys/utsname.h>

#include "edgepilot/protocol_version.hpp"

int main() {
    utsname info{};
    uname(&info);

    std::cout << "EdgePilot RT controller v0.1\n"
              << "Protocol version: " << edgepilot::kProtocolVersion << "\n"
              << "Running on: " << info.sysname << " " << info.release
              << " (" << info.machine << ")\n";
    return 0;
}
