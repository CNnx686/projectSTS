#include "RoomDiscovery.h"
#include "SocketPlatform.h"
#include <algorithm>
#include <cstring>
#include <map>

namespace sts::net {
namespace {
constexpr char beacon[] = "projectSTS/1 open TCP 17853";
constexpr std::uint16_t discoveryPort = 17854;
}
struct RoomDiscovery::Impl {
    decltype(::socket(AF_INET, SOCK_DGRAM, 0)) fd = detail::invalidSocket;
    std::map<std::string, float> seen;
    bool sending = false;
    float wait = 0;
#ifdef _WIN32
    WSADATA data{};
    bool started = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#endif
    void stop() {
        if (fd != detail::invalidSocket)
            detail::closeSocket(fd);
        fd = detail::invalidSocket;
        seen.clear();
        wait = 0;
    }
    ~Impl() {
        stop();
#ifdef _WIN32
        if (started)
            WSACleanup();
#endif
    }
    bool open(bool host) {
        sending = host;
        fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd == detail::invalidSocket || !detail::nonblocking(fd))
            return false;
        const int enabled = 1;
        if (host)
            return setsockopt(fd, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&enabled),
                              sizeof(enabled)) == 0;
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_port = htons(discoveryPort);
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        return ::bind(fd, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) == 0;
    }
    void announce() {
        sockaddr_in dest{};
        dest.sin_family = AF_INET;
        dest.sin_port = htons(discoveryPort);
        dest.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        ::sendto(fd, beacon, sizeof(beacon) - 1, 0, reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
    }
    void receive() {
        for (int i = 0; i < 12; ++i) {
            sockaddr_in remote{};
            detail::AddressLength n = sizeof(remote);
            char packet[64]{};
            const auto count =
                recvfrom(fd, packet, sizeof(packet), 0, reinterpret_cast<sockaddr*>(&remote), &n);
            if (count < 0)
                break;
            if (count != sizeof(beacon) - 1 || std::memcmp(packet, beacon, sizeof(beacon) - 1) != 0)
                continue;
            const auto ip = ntohl(remote.sin_addr.s_addr);
            if (!ip || ip >= 0xe0000000u)
                continue;
            auto address = std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." +
                           std::to_string((ip >> 8) & 255) + "." + std::to_string(ip & 255);
            if (seen.size() < 8 || seen.count(address))
                seen[address] = 3.5f;
        }
    }
};

RoomDiscovery::RoomDiscovery() : impl_(std::make_unique<Impl>()) {}
RoomDiscovery::~RoomDiscovery() = default;
void RoomDiscovery::update(float elapsed, bool advertise, bool browse) {
    auto& s = *impl_;
    if (!advertise && !browse) {
        s.stop();
        return;
    }
    if (s.sending != advertise && s.fd != detail::invalidSocket)
        s.stop();
    s.wait -= elapsed;
    if (s.fd == detail::invalidSocket) {
        if (s.wait > 0)
            return;
        if (!s.open(advertise)) {
            s.stop();
            s.wait = 2;
            return;
        }
    }
    if (advertise) {
        if (s.wait <= 0) {
            s.announce();
            s.wait = 1;
        }
        return;
    }
    for (auto it = s.seen.begin(); it != s.seen.end();) {
        it->second -= elapsed;
        if (it->second <= 0)
            it = s.seen.erase(it);
        else
            ++it;
    }
    s.receive();
}
std::vector<std::string> RoomDiscovery::rooms() const {
    std::vector<std::string> result;
    for (const auto& entry : impl_->seen)
        result.push_back(entry.first);
    return result;
}
} // namespace sts::net
