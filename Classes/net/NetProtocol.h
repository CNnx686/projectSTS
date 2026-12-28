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
    Room,
    Ticket,
    Resume,
    Restore,
    Chapter,
    Choose,
    Leave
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
#ifdef _WIN32
    std::uintptr_t handle_;
#else
    int handle_;
#endif
    Link state_ = Link::Closed;

private:
#ifdef _WIN32
    bool winsockReady_;
#endif
    std::string input_;
    std::deque<std::string> output_;
    std::size_t writeOffset_ = 0;
    std::size_t queuedBytes_ = 0;
};
} // namespace detail
} // namespace sts::net
