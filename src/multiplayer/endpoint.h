#pragma once
#include "client.h"
#include <cstring>
#include <strings.h>

namespace mp {
// Keep names in the browser. Only numeric Configs reach UDP, the handshake
// and the model cache, which all need the same four IPv4 octets.
struct Endpoint {
    char ip[254]="127.0.0.1",port[6]="7777",nick[21]="Player";
    bool dl=false,publicDL=false,ompEncryption=false;
    Endpoint()=default;
    Endpoint(const Config& c) {
        strcpy(ip,c.ip); strcpy(port,c.port); strcpy(nick,c.nick);
        dl=c.dl; publicDL=c.publicDL; ompEncryption=c.ompEncryption;
    }
    Config numeric(const char* address) const {
        Config c;
        if (strlen(address)>=sizeof c.ip) c.ip[0]=0;
        else strcpy(c.ip,address);
        strcpy(c.port,port); strcpy(c.nick,nick);
        c.dl=dl; c.publicDL=publicDL; c.ompEncryption=ompEncryption;
        return c;
    }
    bool valid() const {
        if (!memchr(ip,0,sizeof ip) || !memchr(port,0,sizeof port) || !memchr(nick,0,sizeof nick)) return false;
        if (numeric(ip).valid()) return true;
        if (!numeric("127.0.0.1").valid()) return false;
        if (!strcasecmp(ip,"localhost")) return true;
        unsigned label=0;
        bool letter=false,dotted=false;
        for (const char* p=ip;*p;++p) {
            if (*p=='.') {
                if (!label || p[-1]=='-') return false;
                dotted=true; label=0; letter=false;
                continue;
            }
            if ((*p>='a' && *p<='z') || (*p>='A' && *p<='Z')) letter=true;
            else if (!(*p>='0' && *p<='9') && !(*p=='-' && label)) return false;
            if (++label>63) return false;
        }
        return dotted && letter && ip[strlen(ip)-1]!='-';
    }
    bool splitPort() {
        auto* colon=strchr(ip,':');
        if (!colon) return valid();
        if (strlen(colon+1)>=sizeof port) return false;
        Endpoint parsed=*this;
        parsed.ip[colon-ip]=0;
        strcpy(parsed.port,colon+1);
        if (!parsed.valid()) return false;
        *this=parsed;
        return true;
    }
};

struct ServerLookup {
    Endpoint endpoint;
    uint32_t started{};
    bool issued{};
    // 1 ready, 0 pending, -1 invalid or timed out. No worker owns this object.
    int poll(uint32_t now,Config& result);
};
}
