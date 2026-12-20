#pragma once
#include <cassert>
#include "src/multiplayer/session.h"

static auto shortRpc(mp::Session& g) {
    // Short legacy RPC with a 12-bit compressed size prefix.
    return [&g](uint8_t rpc,const void* data,unsigned n,uint16_t serial=0) {
        assert(n<=28);
        uint8_t frame[36]={0,0,50,uint8_t(28+n*8),20,rpc,uint8_t(0xe0|(n>>1)),uint8_t(n<<7)};
        frame[0]=uint8_t(serial)>>1;
        frame[1]=uint8_t(serial<<7)|uint8_t(serial>>9);
        frame[2]|=uint8_t((serial>>1)&128);
        auto* src=static_cast<const uint8_t*>(data);
        for (unsigned i=0;i<n;i++) {
            frame[7+i]|=src[i]>>4;
            frame[8+i]=src[i]<<4;
        }
        g.datagram(frame,n+8);
    };
}
