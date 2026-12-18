#include "src/multiplayer/client.h"
#include <psp2/net/net.h>
#include <psp2/sysmodule.h>

namespace mp {
namespace {
alignas(64) unsigned char pool[256 * 1024];
class Socket final : public Transport {
    int fd = -1;
    bool module = false, initialized = false;

  public:
    bool open(const char *ip, uint16_t port) override {
        close();
        if (sceSysmoduleIsLoaded(SCE_SYSMODULE_NET) != 0) {
            if (sceSysmoduleLoadModule(SCE_SYSMODULE_NET) < 0)
                return false;
            module = true;
        }
        SceNetInitParam init{pool, sizeof pool, 0};
        int result = sceNetInit(&init);
        initialized = result == 0;
        if (result < 0 && unsigned(result) != SCE_NET_ERROR_EBUSY) {
            close();
            return false;
        }
        SceNetSockaddrIn peer{};
        peer.sin_len = sizeof peer;
        peer.sin_family = SCE_NET_AF_INET;
        peer.sin_port = sceNetHtons(port);
        int yes = 1;
        fd = sceNetSocket("sanopendreas", SCE_NET_AF_INET, SCE_NET_SOCK_DGRAM, SCE_NET_IPPROTO_UDP);
        if (fd < 0 || sceNetInetPton(SCE_NET_AF_INET, ip, &peer.sin_addr) != 1 ||
            sceNetSetsockopt(fd, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &yes, sizeof yes) < 0 ||
            sceNetConnect(fd, reinterpret_cast<SceNetSockaddr *>(&peer), sizeof peer) < 0) {
            close();
            return false;
        }
        return true;
    }
    bool send(const uint8_t *bytes, unsigned length) override {
        return sceNetSend(fd, bytes, length, 0) == int(length);
    }
    int receive(uint8_t *bytes, unsigned capacity) override {
        int n = sceNetRecv(fd, bytes, capacity, 0);
        if (unsigned(n) == SCE_NET_ERROR_EWOULDBLOCK || unsigned(n) == SCE_NET_ERROR_EINTR)
            return 0;
        return n;
    }
    void close() override {
        if (fd >= 0)
            sceNetSocketClose(fd);
        if (initialized)
            sceNetTerm();
        if (module)
            sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
        fd = -1;
        module = initialized = false;
    }
};
} // namespace
Transport &udp() {
    static Socket backend;
    return backend;
}
} // namespace mp
