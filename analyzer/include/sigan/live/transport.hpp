#pragma once
// Byte transports for live sources: TCP (client / one-shot server) and plain file descriptors
// (named pipes, growing files, /dev/usbtmc*). POSIX only (Rocky 9).
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

namespace sigan::live {

class Transport {
public:
    virtual ~Transport() = default;
    virtual bool write(const std::string& s, std::string& err) = 0;
    // > 0 bytes read, 0 = timeout, < 0 = closed / error (err filled)
    virtual long read(void* buf, std::size_t n, int timeout_ms, std::string& err) = 0;
    virtual void close() = 0;
};

class FdTransport : public Transport {
public:
    FdTransport(int fd, bool is_socket, bool is_regular_file = false) : fd_(fd), sock_(is_socket), reg_(is_regular_file) {}
    ~FdTransport() override { close(); }
    bool write(const std::string& s, std::string& err) override {
        std::size_t off = 0;
        while (off < s.size()) {
            const ssize_t k = sock_ ? ::send(fd_, s.data() + off, s.size() - off, MSG_NOSIGNAL) : ::write(fd_, s.data() + off, s.size() - off);
            if (k < 0) {
                if (errno == EINTR) continue;
                if (errno == EAGAIN) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); continue; }
                err = std::string("write failed: ") + std::strerror(errno);
                return false;
            }
            off += static_cast<std::size_t>(k);
        }
        return true;
    }
    long read(void* buf, std::size_t n, int timeout_ms, std::string& err) override {
        if (fd_ < 0) { err = "closed"; return -1; }
        if (!reg_) {
            pollfd p{fd_, POLLIN, 0};
            const int r = ::poll(&p, 1, timeout_ms);
            if (r < 0) { if (errno == EINTR) return 0; err = std::string("poll failed: ") + std::strerror(errno); return -1; }
            if (r == 0) return 0;
        }
        const ssize_t k = ::read(fd_, buf, n);
        if (k > 0) return k;
        if (k == 0) {
            if (reg_) { std::this_thread::sleep_for(std::chrono::milliseconds(std::min(timeout_ms, 20))); return 0; }   // growing file: wait for more
            err = "stream closed by the other end";
            return -1;
        }
        if (errno == EAGAIN || errno == EINTR) return 0;
        err = std::string("read failed: ") + std::strerror(errno);
        return -1;
    }
    void close() override { if (fd_ >= 0) { ::close(fd_); fd_ = -1; } }
private:
    int fd_;
    bool sock_, reg_;
};

inline std::unique_ptr<Transport> tcp_connect(const std::string& host, int port, int timeout_ms, std::string& err) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    const int g = ::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res);
    if (g != 0) { err = "cannot resolve '" + host + "': " + gai_strerror(g); return nullptr; }
    int fd = -1;
    std::string last = "connect failed";
    for (addrinfo* a = res; a; a = a->ai_next) {
        fd = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0) continue;
        const int fl = ::fcntl(fd, F_GETFL, 0);
        ::fcntl(fd, F_SETFL, fl | O_NONBLOCK);
        int r = ::connect(fd, a->ai_addr, a->ai_addrlen);
        if (r < 0 && errno == EINPROGRESS) {
            pollfd p{fd, POLLOUT, 0};
            if (::poll(&p, 1, timeout_ms) == 1) {
                int e = 0;
                socklen_t l = sizeof e;
                ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &l);
                r = e == 0 ? 0 : -1;
                if (e) last = std::string("connect: ") + std::strerror(e);
            } else {
                last = "connect timed out (check the address, the port and that the instrument's LAN/SCPI server is enabled)";
                r = -1;
            }
        } else if (r < 0) {
            last = std::string("connect: ") + std::strerror(errno);
        }
        if (r == 0) { ::fcntl(fd, F_SETFL, fl); break; }
        ::close(fd);
        fd = -1;
    }
    ::freeaddrinfo(res);
    if (fd < 0) { err = last; return nullptr; }
    int one = 1;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    return std::make_unique<FdTransport>(fd, true);
}

// Listens on 0.0.0.0:port and accepts ONE connection (for SDR tools that push samples to us).
inline std::unique_ptr<Transport> tcp_accept_one(int port, int timeout_ms, std::string& err, int* bound_port = nullptr) {
    const int ls = ::socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) { err = "socket failed"; return nullptr; }
    int one = 1;
    ::setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(static_cast<uint16_t>(port));
    if (::bind(ls, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0 || ::listen(ls, 1) < 0) {
        err = std::string("cannot listen on port ") + std::to_string(port) + ": " + std::strerror(errno);
        ::close(ls);
        return nullptr;
    }
    if (bound_port) {
        socklen_t l = sizeof a;
        ::getsockname(ls, reinterpret_cast<sockaddr*>(&a), &l);
        *bound_port = ntohs(a.sin_port);
    }
    pollfd p{ls, POLLIN, 0};
    if (::poll(&p, 1, timeout_ms) != 1) { err = "nobody connected within the timeout"; ::close(ls); return nullptr; }
    const int fd = ::accept(ls, nullptr, nullptr);
    ::close(ls);
    if (fd < 0) { err = "accept failed"; return nullptr; }
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    return std::make_unique<FdTransport>(fd, true);
}

// Named pipe, growing file, "-" for stdin, or a device node such as /dev/usbtmc0.
inline std::unique_ptr<Transport> open_path(const std::string& path, bool writable, std::string& err) {
    if (path == "-") return std::make_unique<FdTransport>(::dup(0), false, false);
    const int fd = ::open(path.c_str(), writable ? O_RDWR : O_RDONLY | O_NONBLOCK);
    if (fd < 0) { err = "cannot open " + path + ": " + std::strerror(errno); return nullptr; }
    struct stat st{};
    ::fstat(fd, &st);
    return std::make_unique<FdTransport>(fd, false, S_ISREG(st.st_mode));
}

}  // namespace sigan::live
