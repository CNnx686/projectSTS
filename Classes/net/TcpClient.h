#pragma once

#include "NetProtocol.h"

namespace sts::net {
class TcpClient : private detail::Stream {
public:
    // true means the nonblocking connection attempt has started.
    bool connect(const std::string& ipv4, std::uint16_t port);
    Link poll(std::vector<Message>& incoming);
    // Accepted messages are flushed by poll(). false means nothing was queued.
    bool send(const Message&);
    void close();
};
} // namespace sts::net
