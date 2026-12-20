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
    static constexpr unsigned Capacity=512;
    Model models[Capacity]{};
    unsigned total{},received{},cursor{};
    int32_t world{};
    enum Stage { Idle, Scan, Cache, Url, Resolve, Connect, Header, Body, Confirm } stage{};
    uint32_t since{},bytes{},crc{},budget{};
    bool pending{};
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
    ~Downloads() { closeTransfer(); }
    void closeTransfer();
    void reset();
    void refresh(uint32_t);
    const char* receive(unsigned,const uint8_t*,unsigned,const Config&,uint32_t);
    const char* tick(const Config&,uint32_t,unsigned& action,uint32_t& checksum);
    unsigned revision{};
    int index(int id) const;
    int base(int id) const;
    bool read(const Config&,const Model&,unsigned kind,uint8_t* out) const;
};
}
