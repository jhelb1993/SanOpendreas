#include "client.h"
#include "nickname.h"
#include <cstring>

namespace mp {
namespace {
bool number(const char *&s, unsigned limit, unsigned &value) {
    value = 0;
    const char *start = s;
    while (*s >= '0' && *s <= '9') {
        value = value * 10 + (*s++ - '0');
        if (value > limit)
            return false;
    }
    return s != start && (s - start == 1 || *start != '0');
}
} // namespace

bool Config::valid() const {
    if (!std::memchr(ip, 0, sizeof ip) || !std::memchr(port, 0, sizeof port) ||
        !std::memchr(nick, 0, sizeof nick))
        return false;
    const char *p = ip;
    unsigned v;
    for (int i = 0; i < 4; i++) {
        if (!number(p, 255, v) || (i == 0 && (!v || v >= 224)))
            return false;
        if (i < 3 && *p++ != '.')
            return false;
    }
    if (*p)
        return false;
    p = port;
    if (!number(p, 65535, v) || !v || *p || std::strlen(nick) < 3)
        return false;
    for (p = nick; *p; p++)
        if (!std::strchr(NicknameChars, *p))
            return false;
    return true;
}

void Client::stop(State reason) {
    if (active())
        io.close();
    state = reason;
    server = {};
    version[0]=0;
    allowed=AllowedClients::Unknown;
    artwork=Artwork::Unknown;
    rulesRequested=rulesPending=false;
    listState=State::Offline;
    count=listTries=0;
}

void Client::connect(const Config &config, uint32_t now) {
    disconnect();
    if (!config.valid()) {
        state = State::Invalid;
        return;
    }
    unsigned port = 0;
    const char *s = config.port;
    number(s, 65535, port);
    if (!io.open(config.ip, uint16_t(port))) {
        state = State::Error;
        return;
    }
    // Public info query: https://open.mp/docs/tutorials/QueryMechanism
    std::memcpy(packet, "SAMP", 4);
    s = config.ip;
    for (unsigned i = 0; i < 4; i++) {
        unsigned octet;
        number(s, 255, octet);
        packet[4 + i] = uint8_t(octet);
        if (i < 3)
            ++s;
    }
    packet[8] = uint8_t(port);
    packet[9] = uint8_t(port >> 8);
    packet[10] = 'i';
    tries = 0;
    state = State::Waiting;
    transmit(now);
}

void Client::transmit(uint32_t now) {
    if (!io.send(packet, sizeof packet)) {
        stop(State::Error);
        return;
    }
    last = now;
    ++tries;
}

bool Client::decodeInfo(const uint8_t *data, unsigned size,Info& server) {
    if (size < 28 || size > 1400 || std::memcmp(data,"SAMP",4) || data[10]!='i' || data[11] > 1)
        return false;
    Info parsed{};
    parsed.password = data[11] != 0;
    parsed.players = data[12] + 256u * data[13];
    parsed.capacity = data[14] + 256u * data[15];
    if (parsed.players > parsed.capacity)
        return false;
    unsigned pos = 16;
    auto read = [&](auto &dest) {
        if (size - pos < 4)
            return false;
        uint32_t length = 0;
        for (unsigned i = 0; i < 4; i++)
            length |= uint32_t(data[pos++]) << (8 * i);
        if (length > size - pos)
            return false;
        for (unsigned i = 0; i < length && i + 1 < sizeof dest; i++) {
            auto ch = data[pos + i];
            dest[i] = (ch >= 32 && ch != 127) ? char(ch) : ' ';
        }
        pos += length;
        return true;
    };
    if (!read(parsed.name) || !read(parsed.mode) || !read(parsed.language) || pos != size)
        return false;
    server = parsed;
    return true;
}

// Optional public rules query for the selected server only. Servers can
// disable this independently of the info query. Never gate a join on it.
void Client::requestVersion(uint32_t now) {
    if (state!=State::Online || rulesRequested) return;
    rulesRequested=true;
    uint8_t query[11];
    std::memcpy(query,packet,sizeof query);
    query[10]='r';
    rulesSent=now;
    rulesPending=io.send(query,sizeof query);
}

bool Client::decodeRules(const uint8_t* p,unsigned size) {
    if (size<13 || std::memcmp(p,packet,10) || p[10]!='r') return false;
    unsigned pairs=p[11]+256u*p[12],pos=13;
    char result[sizeof version]{};
    AllowedClients clients{};
    Artwork art{};
    bool seenClients=false,seenArt=false;
    while (pairs--) {
        if (pos>=size) return false;
        unsigned key=p[pos++];
        if (key>=size-pos) return false;
        const auto* name=p+pos;
        pos+=key;
        unsigned len=p[pos++];
        if (len>size-pos) return false;
        auto valueIs=[&](const char* text) {
            return len==std::strlen(text) && !std::memcmp(p+pos,text,len);
        };
        // Only interpret known open.mp rule values. Duplicate hints are ambiguous.
        if (key==15 && !std::memcmp(name,"allowed_clients",15)) {
            clients=seenClients ? AllowedClients::Unknown :
                    valueIs("0.3.DL") ? AllowedClients::DL :
                    valueIs("0.3.7") ? AllowedClients::Classic :
                    valueIs("0.3.7, 0.3.DL") ? AllowedClients::Both : AllowedClients::Unknown;
            seenClients=true;
        } else if (key==7 && !std::memcmp(name,"artwork",7)) {
            art=seenArt ? Artwork::Unknown : valueIs("Yes") ? Artwork::On :
                valueIs("No") ? Artwork::Off : Artwork::Unknown;
            seenArt=true;
        } else if (key==7 && !std::memcmp(name,"version",7)) {
            unsigned i=0;
            for (;i<len && i+1<sizeof result;i++) {
                unsigned c=p[pos+i];
                result[i]=c>=32 && c<127 ? char(c) : ' ';
            }
            result[i]=0;
        }
        pos+=len;
    }
    if (pos!=size) return false;
    allowed=clients;
    artwork=art;
    std::memcpy(version,result,sizeof version);
    return true;
}

void Client::requestPlayers(uint32_t now) {
    if (!active()) return;
    count=listTries=0;
    listState=State::Waiting;
    sendPlayers(now);
}
void Client::sendPlayers(uint32_t now) {
    uint8_t query[11];
    std::memcpy(query,packet,sizeof query);
    query[10]='c';
    if (!io.send(query,sizeof query)) listState=State::Error;
    listSent=now;
    ++listTries;
}
bool Client::decodePlayers(const uint8_t* p,unsigned size) {
    if (size<13 || std::memcmp(p,packet,10) || p[10]!='c') return false;
    unsigned entries=p[11]+256u*p[12],pos=13;
    if (entries>100) return false;
    for (unsigned i=0;i<entries;i++) {
        if (pos>=size) return false;
        unsigned len=p[pos++];
        if (!len || len>24 || size-pos<len+4) return false;
        auto& entry=players[i];
        for (unsigned j=0;j<len;j++,pos++) entry.name[j]=p[pos]>=32 && p[pos]<127 ? char(p[pos]) : '?';
        entry.name[len]=0;
        uint32_t score=0;
        for (int j=0;j<4;j++) score|=uint32_t(p[pos++])<<(8*j);
        entry.score=int32_t(score);
    }
    if (pos!=size) return false;
    count=entries;
    return true;
}

void Client::update(uint32_t now) {
    if (!active())
        return;
    if (rulesPending && now-rulesSent>=1500) rulesPending=false;
    // Bound per-frame work, even when unrelated datagrams keep arriving.
    for (int i=0;i<4 && (tries || rulesPending || listState==State::Waiting);i++) {
        uint8_t reply[2914]; // 13 header bytes + 100 names and scores + truncation guard
        int n = io.receive(reply, sizeof reply);
        if (n < 0) {
            stop(State::Error);
            return;
        }
        if (!n)
            break;
        if (rulesPending && decodeRules(reply,unsigned(n))) {
            rulesPending=false;
            continue;
        }
        if (listState==State::Waiting && decodePlayers(reply,unsigned(n))) {
            listState=State::Online;
            continue;
        }
        if (!tries || n<11 || std::memcmp(reply,packet,11) || !decodeInfo(reply,unsigned(n),server))
            continue;
        server.replyMs=now-last;
        state = State::Online;
        tries = 0;
        last = now;
    }
    if (listState==State::Waiting && now-listSent>=1000) {
        if (listTries>=3) listState=State::Timeout;
        else sendPlayers(now);
    }
    if (now - last < (tries ? 1000u : 5000u))
        return;
    if (tries >= 3)
        stop(State::Timeout);
    else
        transmit(now);
}
} // namespace mp
