#pragma once

// Thin RAII wrapper around a POSIX UDP socket (IPv4).
// Works on QNX, Linux and macOS.

#include <netinet/in.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace edgepilot::net {

struct Endpoint {
    sockaddr_in addr{};
    bool valid = false;
    std::string to_string() const;  // "1.2.3.4:5600" (for logs only)
};

// Builds an endpoint from a dotted IPv4 address such as "192.168.122.143".
bool make_endpoint(const std::string& ipv4, std::uint16_t port, Endpoint& out);

class UdpSocket {
public:
    UdpSocket() = default;
    ~UdpSocket();                                // closes the socket automatically (RAII)
    UdpSocket(const UdpSocket&) = delete;        // a socket has exactly one owner
    UdpSocket& operator=(const UdpSocket&) = delete;

    bool open();
    bool bind_any(std::uint16_t port);           // listen on all interfaces
    bool bind_to(const std::string& ipv4, std::uint16_t port);  // listen on one address
    bool set_receive_timeout_ms(int ms);         // receive() waits at most this long
    bool set_nonblocking();                      // receive() never waits at all

    // Returns bytes received, 0 on timeout / nothing waiting, -1 on error.
    long receive(std::uint8_t* buffer, std::size_t capacity, Endpoint& from);

    // Non-blocking send. Returns true if the whole datagram was handed to the OS.
    bool send_to(const std::uint8_t* data, std::size_t length, const Endpoint& to);

private:
    int fd_ = -1;
};

}  // namespace edgepilot::net
