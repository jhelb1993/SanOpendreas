#pragma once
#include "platform/pc/scm.h"

#include "game/scm_camera.h"
#include "mem/mem.h"
#include <platform/files.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace pc_scm {
// CCutsceneMgr and CCamera::LoadPathSplines. Only one archive member is
// decoded at a time. Keep frame times in seconds until sampling the tracks.
struct Cutscene {
    enum Phase { Idle, Directory, Description, Camera, Cast, Ready, Playing, Finished, Missing };
    Phase phase=Idle;
    struct Member { unsigned offset,bytes; } cut{},dat{};
    FILE* file{};
    char label[16]{};
    unsigned remaining{},entries{},section{},row{},elapsed{},duration{};
    bool offsetFound{},text{},queued{},skipped{};
    float offset[3]{};
    struct Caption { unsigned from,to; char key[16]; } captions[64]{};
    unsigned captionCount{};

    struct Key { float time,point[3],incoming[3],outgoing[3]; };
    struct Track {
        Key* keys{};
        unsigned count{},cursor{};
        void sample(float time,int dimensions,float* out) {
            while (cursor+1<count && time>keys[cursor+1].time) ++cursor;
            const auto& a=keys[cursor];
            const auto& b=keys[cursor+1<count ? cursor+1 : cursor];
            float t=b.time>a.time ? fminf(1,fmaxf(0,(time-a.time)/(b.time-a.time))) : 0;
            float u=1-t;
            for (int i=0;i<dimensions;i++) {
                float p=a.point[i],q=b.point[i],v=a.outgoing[i],w=b.incoming[i];
                out[i]=isfinite(v) && isfinite(w) && fabsf(v)<10000 && fabsf(w)<10000 ?
                    u*u*u*p+3*u*u*t*v+3*u*t*t*w+t*t*t*q : p+(q-p)*t;
            }
        }
    } tracks[4]{};
    void closeFile() {
        if (file) fclose(file);
        file=nullptr;
    }
    struct Actor { char model[24],clip[24]; } cast[16]{};
    unsigned count{},loaded{};
    bool inModels{};
    bool hasCast() const {
        return !strcasecmp(label,"prolog1") || !strcasecmp(label,"prolog3") ||
               !strcasecmp(label,"intro1a") || !strcasecmp(label,"intro1b");
    }
    void clear() {
        if (hasCast()) closeCast();
        closeFile();
        for (auto& track:tracks) mem::free(track.keys);
        *this={};
    }
    void request(const char* name) {
        clear();
        phase=Missing;
        if (!name || !*name || strlen(name)>=sizeof label) return;
        strcpy(label,name);
        phase=Directory;
    }
    static unsigned word(const unsigned char* p) { return p[0]+256u*p[1]; }
    static unsigned dword(const unsigned char* p) { return word(p)+(word(p+2)<<16); }
    bool seek(Member m) {
        remaining=m.bytes;
        return remaining && !fseek(file,long(m.offset),SEEK_SET);
    }
    bool directory() {
        if (!file) {
            file=files::open("game:/anim/cuts.img","rb");
            unsigned char h[8];
            if (!file || fread(h,1,8,file)!=8 || memcmp(h,"VER2",4)) return false;
            entries=dword(h+4);
            if (entries>8192) return false;
        }
        for (int i=0;i<128 && entries;i++) {
            unsigned char b[33]{};
            if (fread(b,1,32,file)!=32) return false;
            --entries;
            const char* name=reinterpret_cast<const char*>(b+8);
            size_t n=strlen(label);
            if (strncasecmp(name,label,n)) continue;
            Member* m=!strcasecmp(name+n,".cut") ? &cut : !strcasecmp(name+n,".dat") ? &dat : nullptr;
            if (!m) continue;
            unsigned size=word(b+6) ? word(b+6) : word(b+4);
            if (dword(b)>0xfffff || !size || size>512) return false;
            *m={dword(b)*2048,size*2048};
            if (cut.bytes && dat.bytes) {
                phase=Description;
                return seek(cut);
            }
        }
        return entries!=0;
    }
    bool line(char (&buf)[512]) {
        unsigned i=0;
        while (remaining && i+1<sizeof buf) {
            --remaining;
            int c=fgetc(file);
            if (c==EOF || !c || c=='\n') { buf[i]=0; return c=='\n' || i; }
            if (c!='\r') buf[i++]=char(c);
        }
        buf[i]=0;
        return !remaining && i;
    }
    bool description() {
        char buf[512];
        for (int i=0;i<64;i++) {
            if (!line(buf)) {
                phase=Camera;
                return offsetFound && seek(dat);
            }
            if (sscanf(buf,"offset %f %f %f",offset,offset+1,offset+2)==3)
                offsetFound=isfinite(offset[0]+offset[1]+offset[2]);
            if (!strcmp(buf,"model")) inModels=hasCast();
            else if (!strcmp(buf,"end")) inModels=false;
            else if (inModels && count<16 && sscanf(buf,"1, %23[A-Za-z0-9_-], %23[A-Za-z0-9_-]",
                                                     cast[count].model,cast[count].clip)==2) ++count;
            if (!strcmp(buf,"text")) text=true;
            else if (!strcmp(buf,"end")) text=false;
            else if (text && captionCount<64) {
                auto& c=captions[captionCount];
                unsigned ms;
                if (sscanf(buf,"%u,%u,%15[A-Za-z0-9@_]",&c.from,&ms,c.key)==3 &&
                    c.from<600000 && ms<=600000) {
                    c.to=c.from+ms;
                    ++captionCount;
                }
            }
        }
        return true;
    }
    bool camera() {
        char buf[512];
        for (int i=0;i<64;i++) {
            if (!line(buf)) return false;
            auto& track=tracks[section];
            if (!track.keys) {
                long count=strtol(buf,nullptr,10);
                if (count<1 || count>4096) return false;
                track.count=unsigned(count);
                track.keys=static_cast<Key*>(mem::alloc(sizeof(Key)*count,mem::TAG_ANIM));
                if (!track.keys) return false;
                row=0;
            } else if (row==track.count) {
                if (buf[0]!=';') return false;
                if (++section==4) {
                    auto& eye=tracks[2];
                    duration=unsigned(eye.keys[eye.count-1].time*1000+.5f);
                    if (!duration) return false;
                    closeFile();
                    phase=count ? Cast : (queued ? Playing : Ready);
                    return true;
                }
            } else {
                int dim=section<2 ? 1 : 3;
                char* p=buf;
                auto& key=track.keys[row];
                for (int j=0;j<=dim*3;j++) {
                    char* end;
                    float v=strtof(p,&end);
                    if (p==end) return false;
                    if (*end=='f') ++end;
                    if (*end!=',') return false;
                    p=end+1;
                    if (!j) {
                        if (!isfinite(v) || v<0 || v>600 || (row && v<track.keys[row-1].time)) return false;
                        key.time=v;
                    } else {
                        if (j<=dim && (!isfinite(v) || fabsf(v)>10000)) return false;
                        float* dst=j<=dim ? key.point : j<=2*dim ? key.incoming : key.outgoing;
                        dst[(j-1)%dim]=v;
                    }
                }
                ++row;
            }
        }
        return true;
    }
    bool loading() const { return phase>=Directory && phase<=Cast; }
    void start() {
        if (loading()) queued=true;
        else if (phase==Ready) phase=Playing;
    }
    void step(unsigned ms,bool skip) {
        if (phase==Cast) {
            const auto& member=cast[loaded++];
            loadCastMember(label,member.model,member.clip);
            if (loaded==count) phase=queued ? Playing : Ready;
        } else if (loading()) {
            if (!(phase==Directory ? directory() : phase==Description ? description() : camera())) {
                clear();
                phase=Missing; // let scripts leave their wait loop on incomplete installations
            }
        } else if (phase==Playing) {
            elapsed+=ms<duration-elapsed ? ms : duration-elapsed;
            skipped=skip && elapsed>200 && elapsed<duration;
            if (skipped || elapsed==duration) phase=Finished;
        }
    }
    bool view(scm::CameraView& out) {
        if (phase!=Playing) return false;
        float t=elapsed*.001f;
        tracks[0].sample(t,1,&out.fov);
        tracks[1].sample(t,1,&out.roll);
        out.fov=fminf(110,fmaxf(20,out.fov));
        if (fabsf(out.roll)>90) out.roll=0;
        tracks[2].sample(t,3,out.eye);
        tracks[3].sample(t,3,out.target);
        for (int i=0;i<3;i++) { out.eye[i]+=offset[i]; out.target[i]+=offset[i]; }
        return true;
    }
    const char* caption() const {
        if (phase==Playing) for (unsigned i=0;i<captionCount;i++)
            if (elapsed>=captions[i].from && elapsed<captions[i].to) return captions[i].key;
        return nullptr;
    }
};
}
