#pragma once

#include "NetProtocol.h"

namespace sts::net {
class TcpServer : private detail::Stream {
public:
    // Zero requests an ephemeral port; port() returns the assigned port.
    bool listen(std::uint16_t port);
    std::uint16_t port() const;
    Link poll(std::vector<Message>& incoming);
    bool send(const Message&);
    ~TcpServer() { close(); }
    void close();
    void resetPeer();
    void stopListening();

private:
    decltype(handle_) listener_ = static_cast<decltype(handle_)>(-1);
    std::uint16_t port_ = 0;
};
} // namespace sts::net
