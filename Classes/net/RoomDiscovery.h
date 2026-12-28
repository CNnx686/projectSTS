#pragma once
#include <memory>
#include <string>
#include <vector>

namespace sts::net {
// A passive LAN directory. Endpoints are derived from UDP sources, never
// addresses supplied in datagrams. Discovery cannot connect or claim seats.
class RoomDiscovery {
public:
    RoomDiscovery();
    ~RoomDiscovery();
    void update(float elapsed, bool advertise, bool browse);
    std::vector<std::string> rooms() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace sts::net
