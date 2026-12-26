#include "TcpClient.h"

#include <winsock2.h>
#include <ws2tcpip.h>

namespace sts::net {
bool TcpClient::connect(const std::string& ipv4, std::uint16_t port) {
    close();
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (!port || ipv4.find('\0') != std::string::npos ||
        InetPtonA(AF_INET, ipv4.c_str(), &address.sin_addr) != 1) {
        reset(Link::Error);
        return false;
    }
    if (!openSocket()) return false;
    if (::connect(handle_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0) {
        state_ = Link::Connected;
    } else {
        const int error = WSAGetLastError();
        // Winsock reports an in-progress nonblocking connect with
        // WSAEWOULDBLOCK on the usual path; accept WSAEINPROGRESS as well
        // so providers that use the POSIX-compatible status remain pending.
        if (error != WSAEWOULDBLOCK && error != WSAEINPROGRESS) {
            reset(Link::Error);
            return false;
        }
    }
    return true;
}

Link TcpClient::poll(std::vector<Message>& incoming) {
    if (state_ == Link::Waiting) {
        fd_set writable, failed;
        FD_ZERO(&writable);
        FD_ZERO(&failed);
        FD_SET(handle_, &writable);
        FD_SET(handle_, &failed);
        timeval now{};
        const int ready = select(0, nullptr, &writable, &failed, &now);
        if (ready == 0) return state_;
        int error = 0;
        int size = sizeof(error);
        if (ready == SOCKET_ERROR || FD_ISSET(handle_, &failed) ||
            getsockopt(handle_, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) != 0 ||
            error != 0) {
            reset(Link::Error);
            return state_;
        }
        state_ = Link::Connected;
    }
    return receive(incoming);
}

bool TcpClient::send(const Message& msg) { return queue(msg); }
void TcpClient::close() { reset(Link::Closed); }
} // namespace sts::net
