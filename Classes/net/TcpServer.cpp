#include "TcpServer.h"

#include <winsock2.h>

namespace sts::net {
bool TcpServer::listen(std::uint16_t requestedPort) {
    close();
    if (!openSocket())
        return false;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(requestedPort);
    int size = sizeof(address);
    const BOOL exclusive = TRUE;
    if (setsockopt(handle_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive),
                   sizeof(exclusive)) != 0 ||
        bind(handle_, reinterpret_cast<const sockaddr*>(&address), size) != 0 || ::listen(handle_, 1) != 0 ||
        getsockname(handle_, reinterpret_cast<sockaddr*>(&address), &size) != 0) {
        reset(Link::Error);
        return false;
    }
    port_ = ntohs(address.sin_port);
    return true;
}

std::uint16_t TcpServer::port() const {
    return state_ == Link::Waiting || state_ == Link::Connected ? port_ : 0;
}

Link TcpServer::poll(std::vector<Message>& incoming) {
    if (state_ == Link::Waiting) {
        const SOCKET peer = accept(handle_, nullptr, nullptr);
        if (peer == INVALID_SOCKET) {
            if (WSAGetLastError() != WSAEWOULDBLOCK)
                reset(Link::Error);
            return state_;
        }
        // Exactly one guest per room. Release the listener once paired.
        closesocket(handle_);
        handle_ = peer;
        u_long nonblocking = 1;
        if (ioctlsocket(handle_, FIONBIO, &nonblocking) != 0) {
            reset(Link::Error);
            return state_;
        }
        state_ = Link::Connected;
    }
    return receive(incoming);
}

bool TcpServer::send(const Message& msg) {
    return queue(msg);
}
void TcpServer::close() {
    reset(Link::Closed);
}
} // namespace sts::net
