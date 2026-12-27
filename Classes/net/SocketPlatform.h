#pragma once

// 只有传输实现依赖系统头。上层同步逻辑继续使用原有的 Link 状态和分帧协议。
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace sts::net::detail {
#ifdef _WIN32
using AddressLength = int;
constexpr auto invalidSocket = INVALID_SOCKET;
constexpr int sendFlags = 0;
inline bool wouldBlock() {
    return WSAGetLastError() == WSAEWOULDBLOCK;
}
inline bool connecting() {
    return wouldBlock();
}
inline void closeSocket(SOCKET fd) {
    closesocket(fd);
}
inline bool nonblocking(SOCKET fd) {
    u_long enabled = 1;
    return ioctlsocket(fd, FIONBIO, &enabled) == 0;
}
inline bool parseAddress(const char* text, in_addr* out) {
    return InetPtonA(AF_INET, text, out) == 1;
}
inline int connectReady(SOCKET fd) {
    fd_set writable, failed;
    FD_ZERO(&writable);
    FD_ZERO(&failed);
    FD_SET(fd, &writable);
    FD_SET(fd, &failed);
    timeval now{};
    const int ready = select(0, nullptr, &writable, &failed, &now);
    return ready < 0 || FD_ISSET(fd, &failed) ? -1 : ready;
}
#else
using AddressLength = socklen_t;
constexpr int invalidSocket = -1;
constexpr int sendFlags = MSG_NOSIGNAL;
inline bool wouldBlock() {
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}
inline bool connecting() {
    return errno == EINPROGRESS || errno == EINTR;
}
inline void closeSocket(int fd) {
    ::close(fd);
}
inline bool nonblocking(int fd) {
    const int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}
inline bool parseAddress(const char* text, in_addr* out) {
    return inet_pton(AF_INET, text, out) == 1;
}
inline int connectReady(int fd) {
    // poll 不受 FD_SETSIZE 限制。可写或出错后，还要由调用方核实 SO_ERROR。
    pollfd pending{fd, POLLOUT, 0};
    const int ready = ::poll(&pending, 1, 0);
    return ready < 0 && errno == EINTR ? 0 : ready;
}
#endif
} // namespace sts::net::detail
