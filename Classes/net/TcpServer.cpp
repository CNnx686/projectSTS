#include "TcpServer.h"

#include "SocketPlatform.h"

namespace sts::net {
bool TcpServer::listen(std::uint16_t requestedPort) {
    close();
    if (!openSocket())
        return false;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(requestedPort);
    detail::AddressLength size = sizeof(address);
#ifdef _WIN32
    const BOOL exclusive = TRUE;
    if (setsockopt(handle_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive),
                   sizeof(exclusive)) != 0) {
        reset(Link::Error);
        return false;
    }
#endif
    if (bind(handle_, reinterpret_cast<const sockaddr*>(&address), size) != 0 || ::listen(handle_, 1) != 0 ||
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
        const auto peer = accept(handle_, nullptr, nullptr);
        if (peer == detail::invalidSocket) {
            if (!detail::wouldBlock())
                reset(Link::Error);
            return state_;
        }
        // Keep the same bound port for an authenticated replacement stream.
        listener_ = handle_;
        handle_ = peer;
        if (!detail::nonblocking(handle_)) {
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
void TcpServer::resetPeer() {
    if (listener_ != detail::invalidSocket) {
        reset(Link::Waiting);
        handle_ = listener_;
        listener_ = detail::invalidSocket;
    }
}
void TcpServer::stopListening() {
    if (listener_ != detail::invalidSocket)
        detail::closeSocket(listener_);
    listener_ = detail::invalidSocket;
}
void TcpServer::close() {
    stopListening();
    reset(Link::Closed);
}
} // namespace sts::net
