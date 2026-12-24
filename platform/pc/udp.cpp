#include "src/multiplayer/client.h"
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#ifdef __OpenBSD__
#include <netinet/in.h>
#include <arpa/inet.h>
#endif

namespace mp {
namespace {
class Socket final : public Transport {
    int fd = -1;

  public:
    bool open(const char *ip, uint16_t port) override {
        close();
        sockaddr_in peer{};
        peer.sin_family = AF_INET;
        peer.sin_port = htons(port);
        if (inet_pton(AF_INET, ip, &peer.sin_addr) != 1)
            return false;
        fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd < 0)
            return false;
#if defined(__linux__)
        // open.mp can send an entire artwork manifest during client init.
        // Let the kernel clamp the request to its configured receive limit.
        int receiveBytes=4*1024*1024;
        setsockopt(fd,SOL_SOCKET,SO_RCVBUF,&receiveBytes,sizeof receiveBytes);
#endif
        if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 ||
            ::connect(fd, reinterpret_cast<sockaddr *>(&peer), sizeof peer) < 0) {
            close();
            return false;
        }
        return true;
    }
    bool send(const uint8_t *bytes, unsigned length) override {
        return ::send(fd, bytes, length, 0) == ssize_t(length);
    }
    int receive(uint8_t *bytes, unsigned capacity) override {
        int n = ::recv(fd, bytes, capacity, 0);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
            return 0;
        return n;
    }
    void close() override {
        if (fd >= 0)
            ::close(fd);
        fd = -1;
    }
};
} // namespace
Transport &udp() {
    static Socket backend;
    return backend;
}
} // namespace mp
