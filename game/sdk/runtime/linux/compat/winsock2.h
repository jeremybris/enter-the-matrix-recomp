#pragma once
// Winsock's names over the system's sockets. The game knows Winsock's error, option and command numbers, so those are
// Winsock's here and are translated on the way.
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <windows.h>

using SOCKET = int;
constexpr SOCKET INVALID_SOCKET = -1;

constexpr int WSAEINVAL = 10022, WSAEWOULDBLOCK = 10035, WSAEINPROGRESS = 10036, WSAENOTSOCK = 10038,
              WSAEMSGSIZE = 10040, WSAENOPROTOOPT = 10042, WSAESOCKTNOSUPPORT = 10044, WSAEOPNOTSUPP = 10045,
              WSAEAFNOSUPPORT = 10047, WSAEADDRINUSE = 10048, WSAEADDRNOTAVAIL = 10049, WSAENETDOWN = 10050,
              WSAENETUNREACH = 10051, WSAECONNABORTED = 10053, WSAECONNRESET = 10054, WSAENOBUFS = 10055,
              WSAEISCONN = 10056, WSAENOTCONN = 10057, WSAETIMEDOUT = 10060, WSAECONNREFUSED = 10061,
              WSAEHOSTUNREACH = 10065, WSAEACCES = 10013, WSAEFAULT = 10014, WSAEMFILE = 10024, WSAEBADF = 10009,
              WSAEINTR = 10004, WSAEALREADY = 10037;
constexpr int WSAHOST_NOT_FOUND = 11001;
constexpr int WSA_IO_INCOMPLETE = 996, WSA_IO_PENDING = 997, WSA_OPERATION_ABORTED = 995;

inline int WsaError(int e) {
    if (e == EAGAIN || e == EINPROGRESS) return WSAEWOULDBLOCK;  // a connect under way says so on Windows
    switch (e) {
        case 0: return 0;
        case EINTR: return WSAEINTR;
        case EBADF: return WSAENOTSOCK;
        case EACCES: case EPERM: return WSAEACCES;
        case EFAULT: return WSAEFAULT;
        case EINVAL: return WSAEINVAL;
        case EMFILE: return WSAEMFILE;
        case EALREADY: return WSAEALREADY;
        case ENOTSOCK: return WSAENOTSOCK;
        case EMSGSIZE: return WSAEMSGSIZE;
        case ENOPROTOOPT: return WSAENOPROTOOPT;
        case EOPNOTSUPP: return WSAEOPNOTSUPP;
        case EAFNOSUPPORT: return WSAEAFNOSUPPORT;
        case EADDRINUSE: return WSAEADDRINUSE;
        case EADDRNOTAVAIL: return WSAEADDRNOTAVAIL;
        case ENETDOWN: return WSAENETDOWN;
        case ENETUNREACH: return WSAENETUNREACH;
        case ECONNABORTED: return WSAECONNABORTED;
        case ECONNRESET: case EPIPE: return WSAECONNRESET;
        case ENOBUFS: case ENOMEM: return WSAENOBUFS;
        case EISCONN: return WSAEISCONN;
        case ENOTCONN: return WSAENOTCONN;
        case ETIMEDOUT: return WSAETIMEDOUT;
        case ECONNREFUSED: return WSAECONNREFUSED;
        case EHOSTUNREACH: return WSAEHOSTUNREACH;
        default: return WSAEINVAL;
    }
}

struct WSADATA {};
#define MAKEWORD(a, b) (uint16_t((a) | (b) << 8))
inline int WSAStartup(uint16_t, WSADATA*) { return 0; }
inline int WSAGetLastError() { return WsaError(errno); }
inline int closesocket(SOCKET s) { return ::close(s); }

#undef FIONBIO
#undef FIONREAD
constexpr uint32_t FIONBIO = 0x8004667E, FIONREAD = 0x4004667F;
inline int ioctlsocket(SOCKET s, long command, u_long* value) {
    int v = int(*value), r = -1;
    if (uint32_t(command) == FIONBIO) r = ::ioctl(s, 0x5421, &v);
    else if (uint32_t(command) == FIONREAD) r = ::ioctl(s, 0x541B, &v);
    else errno = EINVAL;
    *value = u_long(v);
    return r;
}
// SIO_UDP_CONNRESET, the one the game's sockets ask for, is how Linux behaves anyway
inline int WSAIoctl(SOCKET, DWORD, void*, DWORD, void*, DWORD, DWORD*, void*, void*) { return 0; }

inline int getsockname(SOCKET s, sockaddr* a, int* len) { return ::getsockname(s, a, reinterpret_cast<socklen_t*>(len)); }
inline int getpeername(SOCKET s, sockaddr* a, int* len) { return ::getpeername(s, a, reinterpret_cast<socklen_t*>(len)); }
inline SOCKET accept(SOCKET s, sockaddr* a, int* len) {
    const int c = ::accept(s, a, reinterpret_cast<socklen_t*>(len));
    // Winsock's has the listener's mode
    if (c >= 0) fcntl(c, F_SETFL, fcntl(c, F_GETFL) | (fcntl(s, F_GETFL) & O_NONBLOCK));
    return c;
}
inline int recvfrom(SOCKET s, char* data, int size, int flags, sockaddr* a, int* len) {
    return int(::recvfrom(s, static_cast<void*>(data), size_t(size), flags, a, reinterpret_cast<socklen_t*>(len)));
}

// Winsock's SOL_SOCKET options; the system's own numbers (level SOL_SOCKET) go through as they are
constexpr int kWinsockLevel = 0xFFFF;
inline bool SocketOption(int& level, int& option) {
    if (level != kWinsockLevel) return true;
    level = SOL_SOCKET;
    switch (option) {
        case 0x0004: option = SO_REUSEADDR; return true;
        case 0x0008: option = SO_KEEPALIVE; return true;
        case 0x0020: option = SO_BROADCAST; return true;
        case 0x1001: option = SO_SNDBUF; return true;
        case 0x1002: option = SO_RCVBUF; return true;
        case 0x1007: option = SO_ERROR; return true;
        case 0x1008: option = SO_TYPE; return true;
        default: errno = ENOPROTOOPT; return false;
    }
}
inline int setsockopt(SOCKET s, int level, int option, const char* value, int size) {
    if (!SocketOption(level, option)) return -1;
    return ::setsockopt(s, level, option, static_cast<const void*>(value), socklen_t(size));
}
inline int getsockopt(SOCKET s, int level, int option, char* value, int* size) {
    if (!SocketOption(level, option)) return -1;
    const int r = ::getsockopt(s, level, option, static_cast<void*>(value), reinterpret_cast<socklen_t*>(size));
    if (!r && level == SOL_SOCKET && option == SO_ERROR && *size >= 4) {
        int e;
        std::memcpy(&e, value, 4);
        e = WsaError(e);
        std::memcpy(value, &e, 4);
    }
    return r;
}
