#pragma once
#include <cstdint>

namespace mp {
struct Config {
    char ip[16] = "127.0.0.1", port[6] = "7777", nick[21] = "Player";
    bool dl=false,publicDL=false,ompEncryption=false;
    bool valid() const;
};
struct Info {
    char name[33]{}, mode[25]{}, language[13]{};
    unsigned players = 0, capacity = 0;
    bool password = false;
    unsigned replyMs=0;
};
enum class State { Offline, Invalid, Waiting, Online, Timeout, Error };

// A backend owns one UDP socket, restricted to its configured peer.
// receive returns 0 when idle and -1 for a transport failure.
struct Transport {
    virtual bool open(const char *ip, uint16_t port) = 0;
    virtual bool send(const uint8_t *bytes, unsigned length) = 0;
    virtual int receive(uint8_t *bytes, unsigned capacity) = 0;
    virtual void close() = 0;

  protected:
    ~Transport() = default;
};
Transport &udp();

enum class AllowedClients : uint8_t { Unknown, Classic, DL, Both };
enum class Artwork : uint8_t { Unknown, Off, On };

class Client {
    Transport &io;
    State state = State::Offline;
    uint32_t last = 0;
    unsigned tries = 0;
    uint8_t packet[11]{};
    Info server;
    char version[32]{};
    AllowedClients allowed{};
    Artwork artwork{};
    bool rulesRequested{},rulesPending{};
    uint32_t rulesSent{};
    bool decodeRules(const uint8_t*,unsigned);
    State listState=State::Offline;
    uint32_t listSent=0;
    unsigned listTries=0;
    bool decodePlayers(const uint8_t*, unsigned);
    void sendPlayers(uint32_t);
    void transmit(uint32_t now);
    void stop(State reason);

  public:
    struct Player { char name[25]{}; int32_t score{}; };
    Player players[100]{};
    unsigned count=0;
    AllowedClients allowedClients() const { return allowed; }
    Artwork serverArtwork() const { return artwork; }
    void requestVersion(uint32_t now);
    const char* serverVersion() const { return version; }
    void requestPlayers(uint32_t now);
    State playerStatus() const { return listState; }
    static bool decodeInfo(const uint8_t* data,unsigned size,Info& result);
    explicit Client(Transport &backend) : io(backend) {}
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;
    const Info &info() const { return server; }
    State status() const { return state; }
    bool active() const { return state == State::Waiting || state == State::Online; }
    void connect(const Config &config, uint32_t now);
    void update(uint32_t now);
    void disconnect() { stop(State::Offline); }
};
} // namespace mp
