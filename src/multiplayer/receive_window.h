#pragma once
#include "../mem/mem.h"
#include <stdint.h>
#include <new>
#include <string.h>

namespace mp {
// RakNet ReliabilityLayer::InsertIntoSplitPacketList / BuildPacketFromSplitPacketList.
// No payload allocation for an in-order, unsplit datagram. Keep capacities
// independent of the number of active players or streamed entities.
class ReceiveWindow {
public:
#if defined(__3DS__) || defined(__vita__)
    static constexpr unsigned Slots=128, Groups=4, MessageBytes=16384;
#elif defined(PC_DEFAULT_LOWEND) || defined(__ANDROID__) || defined(__SWITCH__)
    static constexpr unsigned Slots=256, Groups=8, MessageBytes=32768;
#else
    static constexpr unsigned Slots=512, Groups=16, MessageBytes=65536;
#endif
    static constexpr unsigned QueueBytes=MessageBytes*4, Parts=64;
    struct Delivery {
        uint16_t serial{},index{};
        uint8_t reliability{},channel{};
    };
    struct Message {
        Delivery packet{};
        uint32_t since{};
        unsigned size{};
        uint8_t* data{};
        Message()=default;
        Message(const Message&)=delete;
        Message& operator=(const Message&)=delete;
        ~Message() { mem::free(data); }
    };
    enum Result { Retry, Stored, Ready };
private:
    struct Entry : Message { Entry* next{}; };
    struct Channel { Entry* head{}; uint32_t progress{}; } channels[32]{};
    struct Group {
        Delivery packet{};
        unsigned id{},parts{},used{},count{};
        uint32_t progress{};
        uint16_t lengths[Parts]{};
        uint8_t* pieces[Parts]{};
        void clear() {
            for (unsigned i=0;i<parts;++i) if (pieces[i]) {
                mem::free(pieces[i]);
                pieces[i]=nullptr;
                lengths[i]=0;
            }
            parts=used=count=0;
        }
    } groups[Groups]{};
    unsigned entries{},bytes{};
    static uint8_t* allocate(unsigned n) {
        return static_cast<uint8_t*>(mem::alloc(n,mem::TAG_WORLD));
    }
    static void destroy(Entry* item) {
        item->~Entry();
        mem::free(item);
    }
public:
    ReceiveWindow()=default;
    ReceiveWindow(const ReceiveWindow&)=delete;
    ReceiveWindow& operator=(const ReceiveWindow&)=delete;
    ~ReceiveWindow() { reset(); }
    void reset() {
        for (auto& channel:channels) while (channel.head) {
            Entry* old=channel.head;
            channel.head=old->next;
            destroy(old);
        }
        for (auto& group:groups) group.clear();
        entries=bytes=0;
    }

    // Only Stored and Ready may be ACKed. Withhold the ACK on pressure
    // so the sender retains ownership and retries the same serial.
    Result accept(Delivery packet,uint16_t expected,uint32_t now,bool split,
                  unsigned id,unsigned part,unsigned parts,const uint8_t* data,
                  unsigned size,Message& ready) {
        if (!size || size>MessageBytes || packet.channel>=32) return Retry;
        const unsigned ahead=packet.reliability==9 ? uint16_t(packet.index-expected) : 0;
        if (ahead>=0x8000) return Stored; // Already delivered before wrap.
        Channel& channel=channels[packet.channel];
        Entry** link=&channel.head;
        if (ahead) {
            while (*link && uint16_t((*link)->packet.index-expected)<ahead)
                link=&(*link)->next;
            if (*link && (*link)->packet.index==packet.index) return Stored;
        }
        if (split) {
            if (!parts || parts>Parts || part>=parts || size>65535) return Retry;
            Group* match=nullptr;
            Group* empty=nullptr;
            unsigned free=0;
            for (auto& g:groups) {
                if (!g.parts) { ++free; empty=&g; continue; }
                if (g.id==id && g.packet.channel==packet.channel &&
                    g.packet.index==packet.index && g.packet.reliability==packet.reliability) {
                    match=&g;
                    break;
                }
            }
            // Preserve a reassembly slot for a missing ordered predecessor.
            if (!match && (!empty || (ahead && free==1))) return Retry;
            auto& g=match ? *match : *empty;
            if (match && g.parts!=parts) return Retry;
            if (g.pieces[part]) return g.lengths[part]==size &&
                !memcmp(g.pieces[part],data,size) ? Stored : Retry;
            if (size>MessageBytes-g.used) return Retry;
            if (g.count+1<parts) {
                auto* piece=allocate(size);
                if (!piece) return Retry;
                memcpy(piece,data,size);
                if (!match) { g.packet=packet; g.id=id; g.parts=parts; }
                g.pieces[part]=piece;
                g.lengths[part]=uint16_t(size);
                g.used+=size;
                ++g.count;
                g.progress=now;
                return Stored;
            }
            // Retain every previously ACKed piece until the final fragment
            // can be committed, including when the ordered queue is full.
            if (ahead && (entries==Slots || size+g.used>QueueBytes-bytes)) return Retry;
            ready.data=allocate(g.used+size);
            if (!ready.data) return Retry;
            unsigned offset=0;
            for (unsigned i=0;i<parts;i++) {
                unsigned n=i==part ? size : g.lengths[i];
                memcpy(ready.data+offset,i==part ? data : g.pieces[i],n);
                offset+=n;
            }
            size=offset;
            if (match) packet=g.packet;
            if (ahead && !enqueue(link,channel,packet,now,ready.data,size)) return Retry;
            g.clear();
            if (ahead) return Stored;
        } else if (ahead) {
            if (entries==Slots || size>QueueBytes-bytes) return Retry;
            ready.data=allocate(size);
            if (!ready.data) return Retry;
            memcpy(ready.data,data,size);
            return enqueue(link,channel,packet,now,ready.data,size) ? Stored : Retry;
        }
        ready.packet=packet;
        ready.since=now;
        ready.size=size;
        return Ready;
    }

    bool pop(unsigned channel,uint16_t expected,uint32_t now,Message& ready) {
        auto& c=channels[channel];
        c.progress=now;
        auto* item=c.head;
        if (!item || item->packet.index!=expected) return false;
        c.head=item->next;
        ready.packet=item->packet;
        ready.since=item->since;
        ready.size=item->size;
        ready.data=item->data;
        item->data=nullptr;
        bytes-=item->size;
        --entries;
        destroy(item);
        return true;
    }
    const char* expire(uint32_t now,unsigned retransmitMs) {
        // Allow several measured retransmission intervals after progress.
        unsigned timeout=retransmitMs*5;
        if (timeout<5000) timeout=5000;
        if (timeout>15000) timeout=15000;
        for (auto& g:groups) if (g.parts && now-g.progress>timeout) {
            if (g.packet.reliability>=8) return "SPLIT MESSAGE TIMEOUT";
            g.clear();
        }
        if (timeout<8000) timeout=8000;
        if (entries) for (const auto& c:channels)
            if (c.head && now-c.progress>timeout) return "ORDERED MESSAGE TIMEOUT";
        return nullptr;
    }
private:
    bool enqueue(Entry** link,Channel& channel,Delivery packet,uint32_t now,uint8_t*& data,unsigned size) {
        void* storage=mem::alloc(sizeof(Entry),mem::TAG_WORLD,alignof(Entry));
        if (!storage) return false;
        auto* item=new(storage) Entry{};
        item->packet=packet;
        item->since=now;
        item->size=size;
        item->data=data;
        data=nullptr;
        if (!channel.head) channel.progress=now;
        item->next=*link;
        *link=item;
        ++entries;
        bytes+=size;
        return true;
    }
};
}
