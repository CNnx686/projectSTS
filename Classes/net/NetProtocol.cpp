#include "NetProtocol.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif

namespace sts::net::detail {
namespace {
// TCP 可能分段或合并多帧，解码时只消费已收齐的完整帧。
// Network byte order. u32 payload size, u8 Msg, u16 field count, followed
// by (u32 size, raw string bytes) per field. Empty and binary fields are valid.
constexpr std::size_t maxPayload = 1024 * 1024;
constexpr std::size_t maxFields = 4096;
constexpr std::size_t maxQueued = 4 * 1024 * 1024;
constexpr std::size_t maxQueuedFrames = 2048;
constexpr std::size_t sendBudget = 64 * 1024;

void putUint(std::string& frame, std::uint32_t value, unsigned bytes) {
    while (bytes > 0) {
        --bytes;
        frame.push_back(static_cast<char>((value >> (bytes * 8)) & 0xffu));
    }
}

std::uint32_t getUint(const char* at, unsigned bytes) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < bytes; ++i) {
        value = (value << 8) | static_cast<unsigned char>(at[i]);
    }
    return value;
}

bool decode(std::string_view payload, Message& msg) {
    const auto type = static_cast<unsigned char>(payload[0]);
    if (type > static_cast<unsigned>(Msg::Room))
        return false;
    msg.type = static_cast<Msg>(type);
    const auto count = getUint(payload.data() + 1, 2);
    payload.remove_prefix(3);
    if (count > maxFields || count > payload.size() / 4)
        return false;
    msg.fields.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (payload.size() < 4)
            return false;
        const auto length = getUint(payload.data(), 4);
        payload.remove_prefix(4);
        if (length > payload.size())
            return false;
        msg.fields.emplace_back(payload.substr(0, length));
        payload.remove_prefix(length);
    }
    return payload.empty();
}
} // namespace

Stream::Stream() : handle_(INVALID_SOCKET) {
    WSADATA data{};
    winsockReady_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
}

Stream::~Stream() {
    reset(Link::Closed);
    if (winsockReady_)
        WSACleanup();
}

void Stream::reset(Link state) {
    if (handle_ != INVALID_SOCKET)
        closesocket(handle_);
    handle_ = INVALID_SOCKET;
    state_ = state;
    input_.clear();
    output_.clear();
    writeOffset_ = 0;
    queuedBytes_ = 0;
}

bool Stream::openSocket() {
    reset(Link::Error);
    if (!winsockReady_)
        return false;
    handle_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (handle_ == INVALID_SOCKET)
        return false;
    u_long nonblocking = 1;
    if (ioctlsocket(handle_, FIONBIO, &nonblocking) != 0) {
        reset(Link::Error);
        return false;
    }
    state_ = Link::Waiting;
    return true;
}

bool Stream::queue(const Message& msg) {
    if (state_ != Link::Connected || output_.size() >= maxQueuedFrames ||
        static_cast<unsigned>(msg.type) > static_cast<unsigned>(Msg::Room) || msg.fields.size() > maxFields)
        return false;
    std::size_t size = 3;
    for (const auto& field : msg.fields) {
        if (size > maxPayload - 4 || field.size() > maxPayload - size - 4)
            return false;
        size += 4 + field.size();
    }
    if (size + 4 > maxQueued - queuedBytes_)
        return false;
    std::string frame;
    frame.reserve(size + 4);
    putUint(frame, static_cast<std::uint32_t>(size), 4);
    putUint(frame, static_cast<unsigned>(msg.type), 1);
    putUint(frame, static_cast<std::uint32_t>(msg.fields.size()), 2);
    for (const auto& field : msg.fields) {
        putUint(frame, static_cast<std::uint32_t>(field.size()), 4);
        frame.append(field);
    }
    output_.push_back(std::move(frame));
    queuedBytes_ += size + 4;
    return true;
}

Link Stream::pump() {
    std::size_t budget = sendBudget;
    for (unsigned calls = 0; calls < 32 && budget && !output_.empty(); ++calls) {
        const auto& frame = output_.front();
        const auto count = std::min(budget, frame.size() - writeOffset_);
        const int sent = ::send(handle_, frame.data() + writeOffset_, static_cast<int>(count), 0);
        if (sent <= 0) {
            if (sent == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
                break;
            reset(Link::Error);
            break;
        }
        const auto bytes = static_cast<std::size_t>(sent);
        budget -= bytes;
        queuedBytes_ -= bytes;
        writeOffset_ += bytes;
        if (writeOffset_ == frame.size()) {
            output_.pop_front();
            writeOffset_ = 0;
        }
    }
    return state_;
}

Link Stream::receive(std::vector<Message>& incoming) {
    if (state_ != Link::Connected || pump() != Link::Connected)
        return state_;
    // One bounded read per tick. Keep an incomplete suffix for the next poll.
    std::array<char, 16 * 1024> chunk;
    const int count = recv(handle_, chunk.data(), static_cast<int>(chunk.size()), 0);
    if (count == SOCKET_ERROR) {
        if (WSAGetLastError() != WSAEWOULDBLOCK)
            reset(Link::Error);
        return state_;
    }
    if (count == 0) {
        reset(input_.empty() ? Link::Closed : Link::Error);
        return state_;
    }
    input_.append(chunk.data(), static_cast<std::size_t>(count));
    std::size_t offset = 0;
    while (input_.size() - offset >= 4) {
        const auto length = getUint(input_.data() + offset, 4);
        if (length < 3 || length > maxPayload) {
            reset(Link::Error);
            return state_;
        }
        if (length > input_.size() - offset - 4)
            break;
        Message msg{};
        if (!decode(std::string_view(input_.data() + offset + 4, length), msg)) {
            reset(Link::Error);
            return state_;
        }
        incoming.push_back(std::move(msg));
        offset += 4 + length;
    }
    if (offset)
        input_.erase(0, offset);
    return state_;
}
} // namespace sts::net::detail
