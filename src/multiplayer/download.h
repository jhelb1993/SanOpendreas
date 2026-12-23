#pragma once
#include "client.h"
#include "tls.h"
#include <cstdio>

namespace mp {
struct Downloads {
    struct Model {
        int32_t world,base,id;
        uint32_t crc[2],size[2];
        uint8_t type,on,off,ready;
    };
    // open.mp SDK values.hpp. addCustomModel rejects duplicate IDs.
    static constexpr unsigned SkinCount=30000-20001+1;
    static constexpr unsigned Capacity=SkinCount+(30000-1000+1);
    static_assert(Capacity<=65535, "manifest links use one-based 16-bit indices");
private:
    // Small lists need no heap storage. Larger ones are indexed separately
    // by model ID, DFF checksum and TXD checksum, preserving RPC wire slots.
    Model small[4]{};
    struct Links { uint16_t head[3],next[3]; };
    Links* links{};
    unsigned allocated=4;
    bool reserve(unsigned count);
    void linkModel(unsigned index,bool remove);
    unsigned first(unsigned column,uint32_t value) const;
    unsigned next(unsigned column,unsigned index) const;
public:
    Model* models=small;
    unsigned total{},received{},cursor{};
    int32_t world{};
    enum Stage { Idle, Scan, Cache, Url, Resolve, Connect, Header, Body, Confirm } stage{};
    uint32_t since{},bytes{},crc{},budget{};
    bool pending{},removedFirst{};
    int fd=-1;
    FILE* file{};
    char path[512]{},temp[528]{},request[1408]{},header[4096]{};
    char host[254]{},resource[1024]{};
    unsigned port{},redirects{};
    bool resolving{},secure{};
    DownloadTLS* tls{};
    static bool publicAddress(uint32_t address);
    const char* openURL(const Config&,const char*,uint32_t);
    const char* connectHTTP(uint32_t,bool);
    const char* response(const Config&,uint32_t);
    unsigned used{},sent{};
    Downloads()=default;
    Downloads(const Downloads&)=delete;
    Downloads& operator=(const Downloads&)=delete;
    ~Downloads() { reset(); }
    void closeTransfer();
    void reset();
    void refresh(uint32_t);
    const char* receive(unsigned,const uint8_t*,unsigned,const Config&,uint32_t);
    const char* tick(const Config&,uint32_t,unsigned& action,uint32_t& checksum);
    unsigned revision{};
    int index(int id,bool includeInactive=false) const;
    int base(int id) const;
    bool read(const Config&,const Model&,unsigned kind,uint8_t* out) const;
};
}
