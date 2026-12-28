#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sts::net {
// A passive LAN directory. Endpoints are derived from UDP sources, never
// addresses supplied in datagrams. Discovery cannot connect or claim seats.
class RoomDiscovery {
public:
    // Zero requests an ephemeral receiver port for isolated integration tests.
    explicit RoomDiscovery(std::uint16_t port = 17854);
    std::uint16_t listeningPort() const;
    ~RoomDiscovery();
    void update(float elapsed, bool advertise, bool browse);
    std::vector<std::string> rooms() const;
    // Preferred LAN address for the manual join hint while advertising.
    const std::string& hostAddress() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace sts::net
