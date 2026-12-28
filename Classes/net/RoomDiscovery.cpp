#include "RoomDiscovery.h"
#include "SocketPlatform.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#ifdef _WIN32
#include <iphlpapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "iphlpapi.lib")
#endif
#endif

namespace sts::net {
namespace discovery {
constexpr char beacon[] = "projectSTS/1 open TCP 17853";

bool publish(decltype(::socket(AF_INET, SOCK_DGRAM, 0)) fd, std::uint32_t destination, std::uint16_t port) {
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(port);
    dest.sin_addr.s_addr = htonl(destination);
    return ::sendto(fd, beacon, sizeof(beacon) - 1, 0, reinterpret_cast<const sockaddr*>(&dest),
                    sizeof(dest)) == sizeof(beacon) - 1;
}

#ifdef _WIN32
// A wildcard limited broadcast may leave only through a VPN. Bind the
// announcement to its LAN address, independently of the default route.
struct Lan {
    std::uint32_t address, broadcast, gateway;
    bool wireless;
};
bool privateLan(std::uint32_t ip) {
    return (ip >> 24) == 10 || (ip >> 20) == 0xac1 || (ip >> 16) == 0xc0a8;
}
std::vector<Lan> activeLans() {
    ULONG bytes = 15000;
    std::vector<unsigned char> buffer(bytes);
    const ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                        GAA_FLAG_SKIP_DNS_SERVER;
    auto query = [&] {
        return GetAdaptersAddresses(AF_INET, flags, nullptr,
                                    reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &bytes);
    };
    auto status = query();
    if (status == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(bytes);
        status = query();
    }
    if (status != NO_ERROR)
        return {};
    std::vector<Lan> result;
    for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); a; a = a->Next) {
        const bool wifi = a->IfType == IF_TYPE_IEEE80211;
        if (a->OperStatus != IfOperStatusUp || (!wifi && a->IfType != IF_TYPE_ETHERNET_CSMACD))
            continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const auto bits = u->OnLinkPrefixLength;
            if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET || !bits || bits > 30 ||
                u->DadState != IpDadStatePreferred)
                continue;
            const auto ip =
                ntohl(reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr)->sin_addr.s_addr);
            if (!privateLan(ip))
                continue;
            const std::uint32_t mask = 0xffffffffu << (32 - bits);
            const std::uint32_t end = ip | ~mask;
            if (!privateLan(end) || ip == end || ip == (ip & mask))
                continue;
            Lan lan{ip, end, 0, wifi};
            for (auto* g = a->FirstGatewayAddress; g; g = g->Next) {
                if (!g->Address.lpSockaddr || g->Address.lpSockaddr->sa_family != AF_INET)
                    continue;
                const auto gateway =
                    ntohl(reinterpret_cast<const sockaddr_in*>(g->Address.lpSockaddr)->sin_addr.s_addr);
                if ((gateway & mask) == (ip & mask) && gateway != (ip & mask) && gateway != ip &&
                    gateway != end) {
                    lan.gateway = gateway;
                    break;
                }
            }
            result.push_back(lan);
        }
    }
    // Prefer routed adapters to host-only virtual Ethernet adapters.
    if (std::any_of(result.begin(), result.end(), [](const Lan& l) { return l.gateway != 0; }))
        result.erase(std::remove_if(result.begin(), result.end(),
                                    [](const Lan& l) { return !l.wireless && !l.gateway; }),
                     result.end());
    std::stable_sort(result.begin(), result.end(),
                     [](const Lan& a, const Lan& b) { return a.wireless && !b.wireless; });
    return result;
}
bool announceLan(const Lan& lan, std::uint16_t port) {
    const auto socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket == detail::invalidSocket)
        return false;
    sockaddr_in source{};
    source.sin_family = AF_INET;
    source.sin_addr.s_addr = htonl(lan.address);
    const int on = 1;
    bool sent = false;
    if (detail::nonblocking(socket) &&
        ::bind(socket, reinterpret_cast<const sockaddr*>(&source), sizeof(source)) == 0) {
        if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof(on)) == 0)
            sent = publish(socket, lan.broadcast, port);
        // A tethering phone is the on-link Wi-Fi gateway. Some hotspots
        // filter broadcast delivery to their own applications.
        if (lan.wireless && lan.gateway)
            sent = publish(socket, lan.gateway, port) || sent;
    }
    detail::closeSocket(socket);
    return sent;
}
#endif
} // namespace discovery
struct RoomDiscovery::Impl {
    explicit Impl(std::uint16_t value) : port(value) {}
    const std::uint16_t port;
    decltype(::socket(AF_INET, SOCK_DGRAM, 0)) fd = detail::invalidSocket;
    std::map<std::string, float> seen;
    std::string local;
    bool sending = false;
    float wait = 0;
#ifdef _WIN32
    std::vector<discovery::Lan> lans;
    int refresh = 0;
    WSADATA data{};
    bool started = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#endif
    void stop() {
        if (fd != detail::invalidSocket)
            detail::closeSocket(fd);
        fd = detail::invalidSocket;
        seen.clear();
        local.clear();
#ifdef _WIN32
        lans.clear();
        refresh = 0;
#endif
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
        local.sin_port = htons(port);
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        return ::bind(fd, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) == 0;
    }
    void announce() {
#ifdef _WIN32
        if (refresh == 0) {
            lans = discovery::activeLans();
            refresh = 5;
        }
        --refresh;
        local.clear();
        for (const auto& lan : lans) {
            if (!discovery::announceLan(lan, port) || !local.empty())
                continue;
            in_addr ip{};
            ip.s_addr = htonl(lan.address);
            char value[INET_ADDRSTRLEN]{};
            if (InetNtopA(AF_INET, &ip, value, sizeof(value)))
                local = value;
        }
        if (!local.empty())
            return;
        refresh = 0;
#endif
        discovery::publish(fd, INADDR_BROADCAST, port);
    }
    void receive() {
        using discovery::beacon;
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

RoomDiscovery::RoomDiscovery(std::uint16_t port) : impl_(std::make_unique<Impl>(port)) {}
std::uint16_t RoomDiscovery::listeningPort() const {
    if (impl_->sending || impl_->fd == detail::invalidSocket)
        return 0;
    sockaddr_in address{};
    detail::AddressLength size = sizeof(address);
    return ::getsockname(impl_->fd, reinterpret_cast<sockaddr*>(&address), &size) == 0
               ? ntohs(address.sin_port)
               : 0;
}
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
const std::string& RoomDiscovery::hostAddress() const {
    return impl_->local;
}
std::vector<std::string> RoomDiscovery::rooms() const {
    std::vector<std::string> result;
    for (const auto& entry : impl_->seen)
        result.push_back(entry.first);
    return result;
}
} // namespace sts::net
