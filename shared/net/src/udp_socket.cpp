#include "edgepilot/udp_socket.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>

namespace edgepilot::net {

std::string Endpoint::to_string() const {
    char ip[INET_ADDRSTRLEN] = "?";
    inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof ip);
    return std::string(ip) + ":" + std::to_string(ntohs(addr.sin_port));
}

bool make_endpoint(const std::string& ipv4, std::uint16_t port, Endpoint& out) {
    Endpoint e;
    e.addr.sin_family = AF_INET;
    e.addr.sin_port = htons(port);  // htons: host-to-network (big-endian) byte order
    if (inet_pton(AF_INET, ipv4.c_str(), &e.addr.sin_addr) != 1) return false;
    e.valid = true;
    out = e;
    return true;
}

UdpSocket::~UdpSocket() {
    if (fd_ >= 0) ::close(fd_);
}

bool UdpSocket::open() {
    fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    return fd_ >= 0;
}

bool UdpSocket::bind_any(std::uint16_t port) {
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_port = htons(port);
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    return ::bind(fd_, reinterpret_cast<sockaddr*>(&local), sizeof local) == 0;
}

bool UdpSocket::bind_to(const std::string& ipv4, std::uint16_t port) {
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_port = htons(port);
    if (inet_pton(AF_INET, ipv4.c_str(), &local.sin_addr) != 1) return false;
    return ::bind(fd_, reinterpret_cast<sockaddr*>(&local), sizeof local) == 0;
}

bool UdpSocket::set_receive_timeout_ms(int ms) {
    timeval tv{};
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    return ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv) == 0;
}

bool UdpSocket::set_nonblocking() {
    const int flags = ::fcntl(fd_, F_GETFL, 0);
    return flags >= 0 && ::fcntl(fd_, F_SETFL, flags | O_NONBLOCK) == 0;
}

long UdpSocket::receive(std::uint8_t* buffer, std::size_t capacity, Endpoint& from) {
    sockaddr_in src{};
    socklen_t src_len = sizeof src;
    const ssize_t n = ::recvfrom(fd_, buffer, capacity, 0, reinterpret_cast<sockaddr*>(&src), &src_len);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return 0;  // nothing / timeout
        return -1;
    }
    from.addr = src;
    from.valid = true;
    return static_cast<long>(n);
}

bool UdpSocket::send_to(const std::uint8_t* data, std::size_t length, const Endpoint& to) {
    if (!to.valid) return false;
    const ssize_t n = ::sendto(fd_, data, length, MSG_DONTWAIT,
                               reinterpret_cast<const sockaddr*>(&to.addr), sizeof to.addr);
    return n == static_cast<ssize_t>(length);
}

}  // namespace edgepilot::net
