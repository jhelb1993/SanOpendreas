#pragma once
#include <platform/files.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#ifdef __3DS__
#include <3ds.h>
#endif

namespace pc_audio {
// Mission tracks use the portable converter's mono 11.025 or 16 kHz DSST pack.
// Only service() reads files. SDL consumes a ring, NDSP owns queued buffers.
class MissionStream {
    FILE* file=nullptr;
    unsigned rate=16000;
    unsigned offset=0,length=0,position=0;
    int wanted=0,current=0,predictor=0,index=0;
    uint8_t data[1024]{};
    unsigned readAt=0,available=0;
    static constexpr unsigned Block=1024;
#ifdef __3DS__
    static constexpr unsigned Channel=15;
    ndspWaveBuf waves[4]{};
    int16_t* samples=nullptr;
    unsigned next=0;
#else
    static constexpr unsigned Capacity=8192;
    int16_t samples[Capacity]{};
    std::atomic<unsigned> head{},tail{};
    unsigned fraction=0;
#endif
    float gain=.4f;
    bool paused=false,once=false;
    const char* pack="game:/audio/streams/ambience.dsst";
    bool rewindTrack() {
        uint8_t h[4];
        if (fseek(file,offset,SEEK_SET) || fread(h,1,4,file)!=4 || h[2]>88) return false;
        predictor=int16_t(h[0]|(h[1]<<8)); index=h[2]; position=readAt=available=0;
        return true;
    }
    bool openTrack() {
        file=files::open(pack,"rb");
        uint16_t header[4];
        if (!file || fread(header,1,8,file)!=8 || memcmp(header,"DSST",4) ||
            header[2]!=1 || header[3]>256) return false;
        for (unsigned i=0;i<header[3];i++) {
            uint32_t entry[3],sound[6];
            if (fread(entry,1,12,file)!=12) return false;
            if (entry[0]!=unsigned(wanted)) continue;
            if (entry[1]>0x7fffffe0 || entry[2]<28 || fseek(file,entry[1],SEEK_SET) ||
                fread(sound,1,24,file)!=24 || memcmp(sound,"DSND",4) ||
                (sound[1]!=(16000u<<16|2u) && sound[1]!=(11025u<<16|2u)) || sound[5]<4 || sound[5]>entry[2]-24 ||
                !sound[2] || (sound[2]+1ull)/2>sound[5]-4) return false;
            rate=sound[1]>>16; length=sound[2]; offset=entry[1]+24;
            return rewindTrack();
        }
        return false;
    }
    bool decode(int16_t* out,unsigned size) {
        static const uint16_t steps[89] = {
            7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37,
            41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173,
            190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
            724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
            2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
            6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289,
            16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
        };
        static const int index_delta[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
        for (unsigned i=0;i<size;i++) {
            if (position==length && !rewindTrack()) return false;
            if (readAt==available) {
                available=(length-position+1)/2;
                if (available>sizeof data) available=sizeof data;
                if (fread(data,1,available,file)!=available) return false;
                readAt=0;
            }
            unsigned code=(position++&1) ? data[readAt++]>>4 : data[readAt]&15;
            int step=steps[index],delta=step>>3;
            if (code&1) delta+=step>>2;
            if (code&2) delta+=step>>1;
            if (code&4) delta+=step;
            predictor+=code&8 ? -delta : delta;
            index+=index_delta[code&7];
            if (index<0) index=0;
            if (index>88) index=88;
            if (predictor<-32767) predictor=-32767;
            if (predictor>32767) predictor=32767;
            out[i]=int16_t(predictor);
        }
        return true;
    }
public:
    // Commands and volume changes run with the output device locked.
    void pause(bool value) {
        paused=value;
#ifdef __3DS__
        ndspChnSetPaused(Channel,value);
#endif
    }
    bool isPaused() const { return paused; }
    unsigned elapsedMs() const {
        if (!current) return 0;
#ifdef __3DS__
        unsigned queued=0;
        for (const auto& w:waves)
            if (w.status==NDSP_WBUF_QUEUED || w.status==NDSP_WBUF_PLAYING) queued+=w.nsamples;
        return unsigned(uint64_t(position-queued+ndspChnGetSamplePos(Channel))*1000/rate);
#else
        return unsigned(uint64_t(tail.load(std::memory_order_acquire))*1000/rate);
#endif
    }
    bool finished() const {
        if (!once || !wanted) return !wanted;
        if (!current || position<length) return false;
#ifdef __3DS__
        for (const auto& w:waves)
            if (w.status!=NDSP_WBUF_FREE && w.status!=NDSP_WBUF_DONE) return false;
        return true;
#else
        return head.load()-tail.load()<=1;
#endif
    }
    void command(int id,const char* source=nullptr) {
        if (id<0 && -id!=wanted) return;
        if (!source && !once && id>0 && id==wanted) return;
        if (paused) pause(false);
        once=source!=nullptr;
        pack=source ? source : "game:/audio/streams/ambience.dsst";
        wanted=id>0 ? id : 0;
        current=0;
#ifdef __3DS__
        if (samples) ndspChnWaveBufClear(Channel);
        memset(waves,0,sizeof waves);
        next=0;
#else
        head=tail=0;
        fraction=0;
#endif
    }
    void volume(int level) {
        gain=level/128.f;
#ifdef __3DS__
        float mix[12]={gain,gain};
        ndspChnSetMix(Channel,mix);
#endif
    }
    void close() {
        command(0);
        if (file) fclose(file);
        file=nullptr;
#ifdef __3DS__
        if (samples) linearFree(samples);
        samples=nullptr;
#endif
    }
    int track() const { return current; }
    void service() {
        if (!current) {
            if (file) fclose(file);
            file=nullptr;
            if (!wanted) return;
            if (!openTrack()) { wanted=0; return; }
            current=wanted;
#ifdef __3DS__
            if (!samples) samples=static_cast<int16_t*>(linearAlloc(4*Block*sizeof(int16_t)));
            if (!samples) { current=wanted=0; return; }
            ndspChnSetRate(Channel,rate);
            ndspChnSetFormat(Channel,NDSP_FORMAT_MONO_PCM16);
            volume(int(gain*128));
#endif
        }
        for (unsigned i=0;i<4;i++) {
#ifdef __3DS__
            auto& w=waves[next];
            if (w.status!=NDSP_WBUF_FREE && w.status!=NDSP_WBUF_DONE) break;
            auto* dst=samples+next*Block;
#else
            unsigned at=head.load(std::memory_order_relaxed);
            if (at-tail.load(std::memory_order_acquire)>Capacity-Block) break;
            auto* dst=samples+at%Capacity;
#endif
            unsigned size=once && length-position<Block ? length-position : Block;
            if (!size) break;
            if (!decode(dst,size)) { current=wanted=0; break; }
#ifdef __3DS__
            DSP_FlushDataCache(dst,Block*sizeof(int16_t));
            w={}; w.data_vaddr=dst; w.nsamples=size;
            ndspChnWaveBufAdd(Channel,&w);
            next=(next+1)%4;
#else
            head.store(at+size,std::memory_order_release);
#endif
        }
    }
#ifndef __3DS__
    void mix(float* stereo,int frames) {
        if (paused) return;
        unsigned at=tail.load(std::memory_order_relaxed),end=head.load(std::memory_order_acquire);
        for (int i=0;i<frames && end-at>1;i++) {
            float a=samples[at%Capacity],b=samples[(at+1)%Capacity];
            float v=(a+(b-a)*(fraction/48000.f))*(gain/32768.f);
            stereo[2*i]+=v; stereo[2*i+1]+=v;
            fraction+=rate;
            if (fraction>=48000) { fraction-=48000; ++at; }
        }
        tail.store(at,std::memory_order_release);
    }
#endif
};
}
