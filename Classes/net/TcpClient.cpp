#include "TcpClient.h"

#include "SocketPlatform.h"

namespace sts::net {
bool TcpClient::connect(const std::string& ipv4, std::uint16_t port) {
    close();
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (!port || ipv4.find('\0') != std::string::npos ||
        !detail::parseAddress(ipv4.c_str(), &address.sin_addr)) {
        reset(Link::Error);
        return false;
    }
    if (!openSocket())
        return false;
    if (::connect(handle_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0) {
        state_ = Link::Connected;
    } else if (!detail::connecting()) {
        reset(Link::Error);
        return false;
    }
    return true;
}

Link TcpClient::poll(std::vector<Message>& incoming) {
    if (state_ == Link::Waiting) {
        const int ready = detail::connectReady(handle_);
        if (ready == 0)
            return state_;
        int error = 0;
        detail::AddressLength size = sizeof(error);
        if (ready < 0 ||
            getsockopt(handle_, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) != 0 ||
            error != 0) {
            reset(Link::Error);
            return state_;
        }
        state_ = Link::Connected;
    }
    return receive(incoming);
}

bool TcpClient::send(const Message& msg) {
    return queue(msg);
}
void TcpClient::close() {
    reset(Link::Closed);
}
} // namespace sts::net
