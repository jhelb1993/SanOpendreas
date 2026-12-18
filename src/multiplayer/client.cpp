#include "client.h"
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
        if (!std::strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", *p))
            return false;
    return true;
}

void Client::stop(State reason) {
    if (active())
        io.close();
    state = reason;
    server = {};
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

bool Client::decode(const uint8_t *data, unsigned size) {
    if (size < 28 || size > 1400 || std::memcmp(data, packet, sizeof packet) || data[11] > 1)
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
            dest[i] = (ch >= 32 && ch <= 126) ? char(ch) : ' ';
        }
        pos += length;
        return true;
    };
    if (!read(parsed.name) || !read(parsed.mode) || !read(parsed.language) || pos != size)
        return false;
    server = parsed;
    return true;
}

void Client::update(uint32_t now) {
    if (!active())
        return;
    // Bound per-frame work, even when unrelated datagrams keep arriving.
    for (int i = 0; i < 4 && tries; i++) {
        uint8_t reply[1401];
        int n = io.receive(reply, sizeof reply);
        if (n < 0) {
            stop(State::Error);
            return;
        }
        if (!n)
            break;
        if (!decode(reply, unsigned(n)))
            continue;
        state = State::Online;
        tries = 0;
        last = now;
    }
    if (now - last < (tries ? 1000u : 5000u))
        return;
    if (tries >= 3)
        stop(State::Timeout);
    else
        transmit(now);
}
} // namespace mp
