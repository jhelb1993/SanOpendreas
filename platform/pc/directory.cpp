#include "directory.h"
#include <initializer_list>
#include <atomic>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#ifdef __3DS__
#include <3ds.h>
#else
#include <SDL_thread.h>
#endif
#ifdef __vita__
#include <psp2/net/net.h>
#include <psp2/net/http.h>
#include <psp2/sysmodule.h>
#include <psp2/libssl.h>
namespace mp { bool initNetwork(); }
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace mp::directory {
Entry servers[Max];
unsigned count;
namespace {
// The master endpoint returns a flat array of scalar-valued objects.
struct Reader {
    char* p;
    void space() { while (*p && static_cast<unsigned char>(*p)<=32) ++p; }
    bool take(char c) { space(); if (*p!=c) return false; ++p; return true; }
    bool token(char* out,unsigned cap) {
        bool quoted=take('"');
        unsigned n=0;
        if (!quoted && (!*p || strchr("[{]},:",*p))) return false;
        while (*p) {
            unsigned char c=*p;
            if (quoted ? c=='"' : (c<=32 || c==',' || c=='}')) break;
            ++p;
            if (quoted && c=='\\') {
                if (!*p) return false;
                c=*p++;
                if (c=='u') {
                    for (int i=0;i<4;i++) {
                        if (!*p || !strchr("0123456789abcdefABCDEF",*p)) return false;
                        ++p;
                    }
                    c='?';
                }
            }
            if ((c&192)==128) continue;
            if (n+1<cap) out[n++]=c>=32 && c<127 ? char(c) : '?';
        }
        out[n]=0;
        return !quoted || take('"');
    }
};
template<size_t N> void copy(char (&dst)[N],const char* s) {
    size_t n=strlen(s);
    if (n>=N) n=N-1;
    memcpy(dst,s,n);
    dst[n]=0;
}
constexpr unsigned Limit=512*1024;
char data[Limit+1],cache[4100];
std::atomic<int> result{Idle};
[[maybe_unused]] constexpr char URL[]="https://api.open.mp/servers";
unsigned fetch() {
#ifdef __3DS__
    if (R_FAILED(httpcInit(0))) return 0;
    httpcContext ctx{};
    u32 size=0,status=0;
    if (R_SUCCEEDED(httpcOpenContext(&ctx,HTTPC_METHOD_GET,URL,1))) {
        httpcAddRequestHeaderField(&ctx,"User-Agent","SanOpendreas");
        if (R_FAILED(httpcBeginRequest(&ctx)) ||
            R_FAILED(httpcGetResponseStatusCodeTimeout(&ctx,&status,10000000000ULL)) || status!=200 ||
            R_FAILED(httpcDownloadData(&ctx,reinterpret_cast<u8*>(data),Limit,&size))) {
            httpcCancelConnection(&ctx);
            size=0;
        }
        httpcCloseContext(&ctx);
    }
    httpcExit();
    return size;
#elif defined(__vita__)
    for (auto mod:{SCE_SYSMODULE_SSL,SCE_SYSMODULE_HTTP})
        if (sceSysmoduleIsLoaded(mod)!=0 && sceSysmoduleLoadModule(mod)<0) return 0;
    if (sceSslInit(256*1024)<0) return 0;
    if (sceHttpInit(256*1024)<0) { sceSslTerm(); return 0; }
    int tmpl=sceHttpCreateTemplate("SanOpendreas",SCE_HTTP_VERSION_1_1,1);
    int conn=tmpl<0 ? -1 : sceHttpCreateConnectionWithURL(tmpl,URL,0);
    int req=conn<0 ? -1 : sceHttpCreateRequestWithURL(conn,SCE_HTTP_METHOD_GET,URL,0);
    unsigned size=0;
    if (req>=0) {
        int status=0;
        sceHttpSetConnectTimeOut(req,8000000);
        sceHttpSetRecvTimeOut(req,8000000);
        if (sceHttpSendRequest(req,nullptr,0)>=0 && sceHttpGetStatusCode(req,&status)>=0 && status==200) {
            while (size<Limit) {
                int n=sceHttpReadData(req,data+size,Limit-size);
                if (n<0) size=0;
                if (n<=0) break;
                size+=unsigned(n);
            }
        }
        sceHttpDeleteRequest(req);
    }
    if (conn>=0) sceHttpDeleteConnection(conn);
    if (tmpl>=0) sceHttpDeleteTemplate(tmpl);
    sceHttpTerm();
    sceSslTerm();
    return size;
#else
    // Fixed URL and flags only. No server-provided or user-provided shell arguments.
    FILE* f=popen("curl -q -fsS --max-time 12 --max-filesize 524288 https://api.open.mp/servers","r");
    if (!f) return 0;
    unsigned n=fread(data,1,Limit,f);
    return pclose(f)==0 ? n : 0;
#endif
}
void load() {
    unsigned n=fetch();
    data[n]=0;
    if (n && n<Limit && parse(data)) {
        if (*cache) {
            if (FILE* f=fopen(cache,"wb")) {
                fwrite(data,1,n,f);
                fclose(f);
            }
        }
        result.store(Ready);
        return;
    }
    if (*cache) {
        if (FILE* f=fopen(cache,"rb")) {
            n=fread(data,1,Limit,f);
            fclose(f);
            data[n]=0;
            if (n && n<Limit && parse(data)) { result.store(Cached); return; }
        }
    }
    result.store(Failed);
}
int fd=-1;
}

bool parse(char* text) {
    Reader r{text};
    count=0;
    if (!r.take('[')) return false;
    while (r.take('{')) {
        Entry e;
        bool valid=false;
        do {
            char key[16],value[128];
            if (!r.token(key,sizeof key) || !r.take(':') || !r.token(value,sizeof value)) return false;
            auto& info=e.info;
            if (!strcmp(key,"ip")) {
                char* port=strchr(value,':');
                if (!port) continue;
                *port++=0;
                Config check;
                if (strlen(value)>=sizeof check.ip || strlen(port)>=sizeof check.port) continue;
                strcpy(check.ip,value);
                strcpy(check.port,port);
                if (!check.valid()) continue;
                strcpy(e.ip,value);
                strcpy(e.port,port);
                valid=true;
            } else if (!strcmp(key,"hn")) copy(info.name,value);
            else if (!strcmp(key,"gm")) copy(info.mode,value);
            else if (!strcmp(key,"la")) copy(info.language,value);
            else if (!strcmp(key,"pc")) info.players=strtoul(value,nullptr,10);
            else if (!strcmp(key,"pm")) info.capacity=strtoul(value,nullptr,10);
            else if (!strcmp(key,"pa")) info.password=!strcmp(value,"true");
        } while (r.take(','));
        if (!r.take('}')) return false;
        if (valid && count<Max && e.info.players<=e.info.capacity && e.info.capacity<=65535)
            servers[count++]=e;
        if (!r.take(',')) break;
    }
    if (!r.take(']')) return false;
    r.space();
    return !*r.p && count;
}
Status poll() { return Status(result.load()); }
void refresh(const char* settings) {
    if (poll()==Loading) return;
    result.store(Loading);
    *cache=0;
    if (settings && *settings) {
        const char* slash=strrchr(settings,'/');
        if (slash) snprintf(cache,sizeof cache,"%.*sservers.json",int(slash-settings+1),settings);
    }
#ifdef __3DS__
    if (!threadCreate([](void*) { load(); },nullptr,32*1024,0x31,-2,true)) result.store(Failed);
#else
#ifdef __vita__
    if (!initNetwork()) { result.store(Failed); return; }
#endif
    SDL_Thread* t=SDL_CreateThread([](void*) { load(); return 0; },"server-list",nullptr);
    if (t) SDL_DetachThread(t);
    else result.store(Failed);
#endif
}

void stopLan() {
    if (fd<0) return;
#ifdef __vita__
    sceNetSocketClose(fd);
#else
    close(fd);
#endif
    fd=-1;
}

void startLan(unsigned port) {
    stopLan();
    int yes=1;
#ifdef __vita__
    if (!initNetwork()) return;
    fd=sceNetSocket("lan",SCE_NET_AF_INET,SCE_NET_SOCK_DGRAM,SCE_NET_IPPROTO_UDP);
    if (fd<0 || sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&yes,sizeof yes)<0 ||
        sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_BROADCAST,&yes,sizeof yes)<0) return stopLan();
#else
    fd=socket(AF_INET,SOCK_DGRAM,0);
    if (fd<0 || fcntl(fd,F_SETFL,O_NONBLOCK)<0 ||
        setsockopt(fd,SOL_SOCKET,SO_BROADCAST,&yes,sizeof yes)<0) return stopLan();
#endif
    // One broadcast per configured game port. Loopback is queried separately.
    for (unsigned p:{7777u,port}) {
        if (!p || p>65535) continue;
        uint8_t msg[]={'S','A','M','P',255,255,255,255,uint8_t(p),uint8_t(p>>8),'i'};
#ifdef __vita__
        SceNetSockaddrIn to{};
        to.sin_len=sizeof to;
        to.sin_family=SCE_NET_AF_INET;
        to.sin_port=sceNetHtons(p);
        to.sin_addr.s_addr=SCE_NET_INADDR_BROADCAST;
        sceNetSendto(fd,msg,sizeof msg,0,reinterpret_cast<SceNetSockaddr*>(&to),sizeof to);
#else
        sockaddr_in to{};
        to.sin_family=AF_INET;
        to.sin_port=htons(p);
        to.sin_addr.s_addr=INADDR_BROADCAST;
        sendto(fd,msg,sizeof msg,0,reinterpret_cast<sockaddr*>(&to),sizeof to);
#endif
        if (port==7777) break;
    }
}
bool receiveLan(Entry& e) {
    if (fd<0) return false;
    uint8_t data[1401];
#ifdef __vita__
    SceNetSockaddrIn from{};
    unsigned len=sizeof from;
    int n=sceNetRecvfrom(fd,data,sizeof data,0,reinterpret_cast<SceNetSockaddr*>(&from),&len);
    if (n<11 || !sceNetInetNtop(SCE_NET_AF_INET,&from.sin_addr,e.ip,sizeof e.ip)) return false;
    unsigned port=sceNetNtohs(from.sin_port);
#else
    sockaddr_in from{};
    socklen_t len=sizeof from;
    int n=recvfrom(fd,data,sizeof data,0,reinterpret_cast<sockaddr*>(&from),&len);
    if (n<11 || !inet_ntop(AF_INET,&from.sin_addr,e.ip,sizeof e.ip)) return false;
    unsigned port=ntohs(from.sin_port);
#endif
    snprintf(e.port,sizeof e.port,"%u",port);
    return port && port==unsigned(data[8]+256*data[9]) && Client::decodeInfo(data,n,e.info);
}
}
