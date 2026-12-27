#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace sts::net {

enum class Msg {
    Hello,
    Ready,
    SelectCharacter,
    StartBattle,
    PlayCard,
    EndTurn,
    ActionRejected,
    Snapshot,
    EventList,
    BattleEnd,
    Ping,
    Pong,
    Room
};

struct Message {
    Msg type;
    std::vector<std::string> fields;
};

enum class Link { Waiting, Connected, Closed, Error };

// Implementation shared by the two single-threaded endpoints. The native handle
// is private to the transport; including a public endpoint never includes windows.h.
namespace detail {
class Stream {
public:
    Stream();
    ~Stream();
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

protected:
    bool openSocket();
    void reset(Link state);
    bool queue(const Message&);
    Link pump();

    Link receive(std::vector<Message>&);
    std::uintptr_t handle_;
    Link state_ = Link::Closed;

private:
    bool winsockReady_;
    std::string input_;
    std::deque<std::string> output_;
    std::size_t writeOffset_ = 0;
    std::size_t queuedBytes_ = 0;
};
} // namespace detail
} // namespace sts::net
