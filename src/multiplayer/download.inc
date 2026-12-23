// Included in namespace mp. One bounded transfer per session, pumped by update().
void Downloads::closeTransfer() {
    closeTLS(tls);
    if (fd>=0) {
#ifdef __vita__
        sceNetSocketClose(fd);
#else
        ::close(fd);
#endif
        fd=-1;
    }
    if (file) fclose(file);
    file=nullptr;
    if (*temp) remove(temp);
    *temp=0;
    sent=used=bytes=crc=0;
}

void Downloads::reset() {
    closeTransfer();
    if (models!=small) delete[] models;
    delete[] links;
    links=nullptr;
    models=small;
    allocated=sizeof small/sizeof *small;
    for (auto& m:small) m={};
    ++revision;
    cursor=total=received=budget=world=redirects=0;
    resolving=secure=false;
    host[0]=resource[0]=0;
    pending=removedFirst=false;
    stage=Idle;
}

void Downloads::refresh(uint32_t now) {
    if (stage==Confirm) { pending=true; return; }
    closeTransfer();
    cursor=0;
    since=now;
    stage=Scan;
}

// CCustomModels::MarkResourceRequests applies virtual worlds to simple
// models only. Character skins remain available after a world change.
static bool activeModel(const Downloads::Model& m,int32_t world) {
    return m.type==1 || (m.type==2 && (m.world==-1 || m.world==world));
}

bool Downloads::reserve(unsigned count) {
    if (count<=allocated) return true;
    unsigned capacity=allocated*2;
    if (capacity<count) capacity=count;
    if (capacity>Capacity) capacity=Capacity;
    auto* entries=new(std::nothrow) Model[capacity]{};
    auto* buckets=new(std::nothrow) Links[capacity]{};
    if (!entries || !buckets) {
        delete[] entries;
        delete[] buckets;
        return false;
    }
    memcpy(entries,models,total*sizeof(Model));
    if (models!=small) delete[] models;
    delete[] links;
    models=entries;
    links=buckets;
    allocated=capacity;
    for (unsigned i=0;i<total;i++) if (models[i].type) linkModel(i,false);
    return true;
}

void Downloads::linkModel(unsigned index,bool remove) {
    if (!links) return;
    const auto& m=models[index];
    for (unsigned column=0;column<3;column++) {
        uint32_t value=column ? m.crc[column-1] : uint32_t(m.id);
        auto* head=&links[value%allocated].head[column];
        auto& following=links[index].next[column];
        if (remove) {
            while (*head && *head!=index+1) head=&links[*head-1].next[column];
            if (*head) *head=following;
            following=0;
        } else {
            following=*head;
            *head=uint16_t(index+1);
        }
    }
}

unsigned Downloads::first(unsigned column,uint32_t value) const {
    if (!links) return 0;
    unsigned slot=links[value%allocated].head[column];
    return slot ? slot-1 : total;
}

unsigned Downloads::next(unsigned column,unsigned index) const {
    if (!links) return index+1;
    unsigned slot=links[index].next[column];
    return slot ? slot-1 : total;
}

int Downloads::index(int id,bool includeInactive) const {
    // Prefer the first exact match in wire order even after rehashing.
    int exact=-1,global=-1,inactive=-1;
    for (unsigned i=first(0,uint32_t(id));i<total;i=next(0,i)) {
        const auto& m=models[i];
        if (!m.type || m.id!=id) continue;
        int& match=m.type==1 || m.world==world ? exact : m.world==-1 ? global : inactive;
        if (match<0 || int(i)<match) match=int(i);
    }
    if (exact>=0) return exact;
    return global>=0 || !includeInactive ? global : inactive;
}

int Downloads::base(int id) const {
    int i=index(id);
    return i<0 ? -1 : models[i].base;
}

const char* Downloads::receive(unsigned code,const uint8_t* p,unsigned n,const Config& cfg,uint32_t now) {
    if (code==48) {
        if (n!=4) return "BAD DL WORLD";
        world=int32_t(integer(p,4));
        refresh(now);
    } else if (code==180) {
        // ScrCustomModelsReset calls Initialize (idempotent) then
        // DeleteRecord(0). Keep other wire indices, world and cache files.
        if (n || !total || !models[0].type) return nullptr;
        linkModel(0,true);
        models[0]={};
        --received;
        if (total==1) total=0;
        removedFirst=total!=0;
        ++revision;
        if (!total && stage!=Confirm) {
            closeTransfer();
            cursor=0;
            stage=Idle;
        } else if (stage!=Confirm && cursor<2) refresh(now);
    } else if (code==179) {
        if (n!=39) return "BAD DL MANIFEST";
        unsigned index=integer(p,4),count=integer(p+4,4);
        if (index>=count || count>Capacity) return "DL MODEL LIMIT";
        Model m{int32_t(integer(p+9,4)),int32_t(integer(p+13,4)),int32_t(integer(p+17,4)),
                {integer(p+21,4),integer(p+25,4)},{integer(p+29,4),integer(p+33,4)},p[8],p[37],p[38],0};
        if (m.type==1 ? !validSkin(m.base) || m.id<20001 || m.id>30000 :
            m.type!=2 || m.base<=0 || m.base>65535 || m.id< -30000 || m.id> -1000)
            return "BAD DL MODEL";
        for (auto size:m.size) if (!size || size>32*1024*1024) return "DL FILE LIMIT";
        if (!reserve(count)) return "DL MANIFEST MEMORY";
        const auto& old=models[index];
        if (!old.type) {
            ++received;
            if (!index) removedFirst=false;
        }
        else {
            // Retransmission must not invalidate resident meshes or restart
            // a transfer. Retain only unchanged, verified file bindings.
            for (unsigned k=0;k<2;k++)
                if (old.crc[k]==m.crc[k] && old.size[k]==m.size[k])
                    m.ready|=old.ready&(1u<<k);
            if (count==total && old.type==m.type && old.world==m.world &&
                old.id==m.id && old.base==m.base && old.on==m.on && old.off==m.off &&
                old.crc[0]==m.crc[0] && old.crc[1]==m.crc[1] &&
                old.size[0]==m.size[0] && old.size[1]==m.size[1]) return nullptr;
        }
        ++revision;
        if (old.type) linkModel(index,true);
        models[index]=m;
        linkModel(index,false);
        if (count>total) total=count;
        refresh(now);
    } else if (code==185) {
        if (stage==Confirm && !n) {
            stage=Idle;
            if (pending) { pending=false; refresh(now); }
        }
    } else if (code==183 && stage==Url) {
        if (n<8 || p[0]!=6 || n!=7u+p[6]) return "BAD DL URL";
        if (p[1]!=1+cursor%2 || integer(p+2,4)!=models[cursor/2].crc[cursor%2]) return nullptr;
        char url[256]{};
        memcpy(url,p+7,p[6]);
        if (strlen(url)!=p[6]) return "BAD DL URL";
        redirects=0;
        return openURL(cfg,url,now);
    }
    return nullptr;
}

// The worker owns no session memory. A cancelled lookup may finish after
// disconnect, but only a matching hostname can consume its result.
namespace {
struct IPv4Resolver {
    char host[254]{};
    uint32_t address{};
    std::atomic<bool> running{false};
    void resolve() {
#ifdef __vita__
        int id=sceNetResolverCreate("artwork",nullptr,0);
        if (id>=0) {
            SceNetInAddr ip{};
            if (!sceNetResolverStartNtoa(id,host,&ip,5000000,1,0)) address=ip.s_addr;
            sceNetResolverDestroy(id);
        }
#else
        addrinfo hints{},*list=nullptr;
        hints.ai_family=AF_INET;
        hints.ai_socktype=SOCK_STREAM;
#ifdef __SWITCH__
        resolverSetEnableServiceDiscovery(false);
#endif
        if (!getaddrinfo(host,nullptr,&hints,&list)) {
            for (auto* p=list;p;p=p->ai_next) if (p->ai_family==AF_INET && p->ai_addrlen>=sizeof(sockaddr_in)) {
                address=reinterpret_cast<sockaddr_in*>(p->ai_addr)->sin_addr.s_addr;
                if (Downloads::publicAddress(address)) break;
            }
            freeaddrinfo(list);
        }
#endif
        running.store(false);
    }
    bool start(const char* name) {
        strcpy(host,name);
        address=0;
        running.store(true);
#ifdef __3DS__
        if (threadCreate([](void* p){ static_cast<IPv4Resolver*>(p)->resolve(); },this,32768,0x31,-2,true)) return true;
#elif defined(__vita__)
        auto* t=SDL_CreateThread([](void* p){ static_cast<IPv4Resolver*>(p)->resolve(); return 0; },"artwork",this);
        if (t) { SDL_DetachThread(t); return true; }
#else
        pthread_t t;
        if (!pthread_create(&t,nullptr,[](void* p)->void* {
            static_cast<IPv4Resolver*>(p)->resolve();
            return nullptr;
        },this)) { pthread_detach(t); return true; }
#endif
        running.store(false);
        return false;
    }
} artworkDNS,serverDNS;
}

int ServerLookup::poll(uint32_t now,Config& result) {
    if (!endpoint.valid() || now-started>=8000) return -1;
    result=endpoint.numeric(endpoint.ip);
    if (result.valid()) return 1;
    if (!strcasecmp(endpoint.ip,"localhost")) {
        result=endpoint.numeric("127.0.0.1");
        return 1;
    }
    if (serverDNS.running.load()) return 0;
    if (!issued) {
        issued=serverDNS.start(endpoint.ip);
        return issued ? 0 : -1;
    }
    if (!serverDNS.address || strcmp(endpoint.ip,serverDNS.host)) return -1;
    uint8_t octets[4];
    memcpy(octets,&serverDNS.address,sizeof octets);
    snprintf(result.ip,sizeof result.ip,"%u.%u.%u.%u",octets[0],octets[1],octets[2],octets[3]);
    return result.valid() ? 1 : -1;
}

// Inspect the same network-order bytes used by connect(), including DNS results.
bool Downloads::publicAddress(uint32_t address) {
    uint8_t ip[4];
    memcpy(ip,&address,4);
    const unsigned a=ip[0],b=ip[1],c=ip[2];
    return a && a!=10 && a!=127 && a<224 &&
        !(a==100 && b>=64 && b<=127) && !(a==169 && b==254) &&
        !(a==172 && b>=16 && b<=31) &&
        !(a==192 && (b==168 || (b==0 && (c==0 || c==2)) || (b==88 && c==99))) &&
        !(a==198 && (b==18 || b==19 || (b==51 && c==100))) &&
        !(a==203 && b==0 && c==113);
}

const char* Downloads::openURL(const Config& cfg,const char* url,uint32_t now) {
    if (!*url || strlen(url)>1023) return "BAD DL URL";
    for (const char* p=url;*p;p++) if (*p<33 || *p>126 || *p=='\\') return "BAD DL URL";
    char route[1024];
    const bool http=!strncasecmp(url,"http://",7);
    const bool https=!strncasecmp(url,"https://",8);
    if (http && redirects && secure) return "DL TLS DOWNGRADE BLOCKED";
    if (http || https || (redirects && !strncmp(url,"//",2))) {
        if (http || https) secure=https;
        const char* authority=url+(https ? 8 : http ? 7 : 2);
        size_t n=strcspn(authority,"/:?#");
        if (!n || n>=sizeof host) return "BAD DL HOST";
        memcpy(host,authority,n);
        host[n]=0;
        unsigned label=0;
        for (unsigned i=0;i<n;i++) {
            char c=host[i];
            if (c=='.') {
                if (!label || host[i-1]=='-') return "BAD DL HOST";
                label=0;
            } else {
                if (!((c>='0' && c<='9') || (c>='a' && c<='z') || (c>='A' && c<='Z') ||
                      (c=='-' && label)) || ++label>63) return "BAD DL HOST";
            }
        }
        if (!label || host[n-1]=='-') return "BAD DL HOST";
        const char* p=authority+n;
        port=secure ? 443 : 80;
        if (*p==':') {
            port=0;
            for (++p;*p>='0' && *p<='9';++p) {
                port=port*10+(*p-'0');
                if (port>65535) return "BAD DL PORT";
            }
            if (!port) return "BAD DL PORT";
        }
        if (*p && *p!='/' && *p!='?' && *p!='#') return "BAD DL URL";
        if (*p=='/') ++p;
        snprintf(route,sizeof route,"/%s",p);
    } else {
        if (!redirects || url[strcspn(url,":/?#")]==':') return "DL REQUIRES HTTP(S)";
        size_t keep=0;
        if (*url!='/') {
            keep=strcspn(resource,"?");
            if (*url!='?' && *url!='#') while (keep && resource[keep-1]!='/') --keep;
        }
        if (keep+strlen(url)>=sizeof route) return "DL URL LIMIT";
        memcpy(route,resource,keep);
        strcpy(route+keep,url);
    }
    route[strcspn(route,"#")]=0;
    // Resolve literal dot segments, keeping the query and encoded octets intact.
    char* out=resource;
    for (const char* part=route;*part;) {
        if (*part=='?') { strcpy(out,part); out+=strlen(part); break; }
        const size_t length=strcspn(part+1,"/?")+1;
        const bool parent=length==3 && !memcmp(part,"/..",3);
        if (parent || (length==2 && part[1]=='.')) {
            if (parent) while (out>resource && *--out!='/') {}
            if (part[length]!='/') *out++='/';
        } else {
            memcpy(out,part,length);
            out+=length;
        }
        part+=length;
    }
    *out=0;
    const bool same=!strcmp(host,cfg.ip) && (port==unsigned(atoi(cfg.port)) || port==7777);
    const bool allowedPort=secure ? (port==443 || port==8443 || port==7777) :
                                    (port==80 || port==8080 || port==7777);
    if (!same && (!cfg.publicDL || !allowedPort)) return "DL HOST OR PORT BLOCKED";
    char suffix[8];
    snprintf(suffix,sizeof suffix,":%u",port);
    int len=snprintf(request,sizeof request,"GET %s HTTP/1.0\r\nHost: %s%s\r\nUser-Agent: SAMP/0.3\r\nConnection: close\r\n\r\n",
                     resource,host,port==(secure ? 443u : 80u) ? "" : suffix);
    if (len<0 || unsigned(len)>=sizeof request) return "DL URL LIMIT";
    since=now;
    uint32_t ip=0;
#ifdef __vita__
    bool numeric=sceNetInetPton(SCE_NET_AF_INET,host,&ip)==1;
#else
    bool numeric=inet_pton(AF_INET,host,&ip)==1;
#endif
    if (numeric) return connectHTTP(ip,same);
    if (!strchr(host,'.') || same) return "BAD DL HOST";
    stage=Resolve;
    resolving=false;
    return nullptr;
}

const char* Downloads::connectHTTP(uint32_t ip,bool same) {
    if (!same && !publicAddress(ip)) return "DL NONPUBLIC ADDRESS";
#ifdef __vita__
    SceNetSockaddrIn a{};
    a.sin_len=sizeof a;
    a.sin_family=SCE_NET_AF_INET;
    a.sin_addr.s_addr=ip;
    a.sin_port=sceNetHtons(port);
    int yes=1;
    fd=sceNetSocket("dl",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,SCE_NET_IPPROTO_TCP);
    if (fd<0 ||
        sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&yes,sizeof yes)<0) return "DL SOCKET ERROR";
    int result=sceNetConnect(fd,reinterpret_cast<SceNetSockaddr*>(&a),sizeof a);
    if (result<0 && unsigned(result)!=SCE_NET_ERROR_EINPROGRESS) return "DL CONNECT ERROR";
#else
    sockaddr_in a{};
    a.sin_family=AF_INET;
    a.sin_addr.s_addr=ip;
    a.sin_port=htons(port);
    fd=socket(AF_INET,SOCK_STREAM,0);
    if (fd<0 || fcntl(fd,F_SETFL,O_NONBLOCK)<0 ||
        (connect(fd,reinterpret_cast<sockaddr*>(&a),sizeof a)<0 && errno!=EINPROGRESS)) return "DL CONNECT ERROR";
#endif
    stage=Connect;
    return nullptr;
}

const char* Downloads::response(const Config& cfg,uint32_t now) {
    if (used<13 || (memcmp(header,"HTTP/1.1 ",9) && memcmp(header,"HTTP/1.0 ",9)) ||
        header[12]!=' ' || memchr(header,0,used)) return "DL HTTP ERROR";
    if (!memcmp(header+9,"200",3)) {
        snprintf(temp,sizeof temp,"%s.part",path);
        file=fopen(temp,"wb");
        if (!file) return "DL CACHE ERROR";
        stage=Body;
        return nullptr;
    }
    if (memcmp(header+9,"301",3) && memcmp(header+9,"302",3) && memcmp(header+9,"303",3) &&
        memcmp(header+9,"307",3) && memcmp(header+9,"308",3)) return "DL HTTP ERROR";
    if (++redirects>5) return "DL REDIRECT LIMIT";
    header[used-1]=0;
    char* location=nullptr;
    for (char* line=header;auto* end=strstr(line,"\r\n");line=end+2) {
        *end=0;
        if (strncasecmp(line,"Location:",9)) continue;
        if (location) return "DL MULTIPLE LOCATIONS";
        location=line+9;
        location+=strspn(location," \t");
        char* tail=end;
        while (tail>location && (tail[-1]==' ' || tail[-1]=='\t')) *--tail=0;
    }
    if (!location || !*location) return "DL MISSING LOCATION";
    closeTransfer();
    return openURL(cfg,location,now);
}

static uint32_t modelCRC(uint32_t value,const uint8_t* p,unsigned n) {
    static constexpr uint32_t nibble[]={0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,
        0x4db26158,0x5005713c,0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
    value=~value;
    while (n--) {
        value^=*p++;
        value=(value>>4)^nibble[value&15];
        value=(value>>4)^nibble[value&15];
    }
    return ~value;
}

static bool cachePath(const Config& cfg,const Downloads::Model& m,unsigned kind,char (&path)[512]) {
    char dir[432];
#ifdef __vita__
    strcpy(dir,"ux0:data/sanopendreas/dl");
#elif defined(__3DS__)
    strcpy(dir,"sdmc:/3ds/sanopendreas/dl");
#elif defined(__SWITCH__)
    strcpy(dir,"sdmc:/switch/sanopendreas/dl");
#else
    const char* home=getenv("HOME");
    if (!home || !*home || snprintf(dir,sizeof dir,"%s/.sanopendreas-dl",home)>=int(sizeof dir))
        return false;
#endif
    mkdir(dir,0700);
    snprintf(path,sizeof path,"%s/%s-%s-%08x-%08x.%s",dir,cfg.ip,cfg.port,unsigned(m.crc[kind]),
         unsigned(m.size[kind]),kind ? "txd" : "dff");
    return true;
}

bool Downloads::read(const Config& cfg,const Model& m,unsigned kind,uint8_t* out) const {
    char name[512];
    if (!out || kind>1 || m.ready!=3 || !cachePath(cfg,m,kind,name)) return false;
    FILE* f=fopen(name,"rb");
    if (!f) return false;
    unsigned n=m.size[kind];
    bool ok=fread(out,1,n,f)==n && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    return ok && modelCRC(0,out,n)==m.crc[kind];
}

const char* Downloads::tick(const Config& cfg,uint32_t now,unsigned& action,uint32_t& checksum) {
    action=0;
    if (stage==Idle) return nullptr;
    if (now-since>20000) return "DL TIMEOUT";
    if (received+unsigned(removedFirst)!=total || stage==Confirm || stage==Url) return nullptr;
    if (stage==Resolve) {
        if (artworkDNS.running.load()) return nullptr;
        if (!resolving) {
            if (!artworkDNS.start(host)) return "DL RESOLVER ERROR";
            resolving=true;
            return nullptr;
        }
        if (strcmp(artworkDNS.host,host) || !artworkDNS.address) return "DL DNS ERROR";
        return connectHTTP(artworkDNS.address,false);
    }
    if (stage==Scan) {
        if (now-since<100) return nullptr;
        for (;cursor<total*2;cursor++) {
            const auto& m=models[cursor/2];
            if (activeModel(m,world) && !(m.ready&(1u<<(cursor%2)))) break;
        }
        if (cursor==total*2) {
            action=184;
            stage=Confirm;
            since=now;
            return nullptr;
        }
        if (!cachePath(cfg,models[cursor/2],cursor%2,path)) return "NO DL CACHE";
        file=fopen(path,"rb");
        stage=Cache;
    }
    const unsigned kind=cursor%2;
    auto& model=models[cursor/2];
    const unsigned size=model.size[kind];
    checksum=model.crc[kind];
    uint8_t buf[4096];
    if (stage==Cache) {
        if (file) {
            unsigned n=fread(buf,1,sizeof buf,file);
            bytes+=n;
            crc=modelCRC(crc,buf,n);
            since=now;
            if (bytes<=size && n==sizeof buf) return nullptr;
        }
        if (!file || bytes!=size || crc!=checksum || !feof(file) || ferror(file)) {
            closeTransfer();
            if (size>128*1024*1024-budget) return "DL SESSION LIMIT";
            budget+=size;
            action=181+kind;
            stage=Url;
            since=now;
            return nullptr;
        }
    } else {
        bool writing=stage==Connect;
        int n;
        if (secure) {
            if (auto why=transferTLS(tls,fd,host,writing ? request+sent : nullptr,buf,sizeof buf,n)) return why;
            if (n<0) return nullptr;
        } else {
#ifdef __vita__
            n=writing ? sceNetSend(fd,request+sent,strlen(request)-sent,0) : sceNetRecv(fd,buf,sizeof buf,0);
            if (unsigned(n)==SCE_NET_ERROR_EWOULDBLOCK || unsigned(n)==SCE_NET_ERROR_EINTR ||
                (writing && unsigned(n)==SCE_NET_ERROR_ENOTCONN)) return nullptr;
#else
            int flags=0;
#if defined(MSG_NOSIGNAL) && !defined(__SWITCH__)
            flags=MSG_NOSIGNAL;
#endif
            n=writing ? send(fd,request+sent,strlen(request)-sent,flags) : recv(fd,buf,sizeof buf,0);
            if (n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR || (writing && errno==ENOTCONN))) return nullptr;
#endif
        }
        if (n<0) return "DL NETWORK ERROR";
        since=now;
        if (writing) {
            if (!n) return "DL SEND ERROR";
            sent+=n;
            if (sent==strlen(request)) stage=Header;
            return nullptr;
        }
        unsigned pos=0;
        if (stage==Header) {
            if (!n) return "DL MISSING HEADER";
            while (pos<unsigned(n)) {
                if (used==sizeof header) return "DL HEADER LIMIT";
                header[used++]=buf[pos++];
                if (used>=4 && !memcmp(header+used-4,"\r\n\r\n",4)) {
                    if (auto why=response(cfg,now)) return why;
                    if (stage!=Body) return nullptr; // discard any redirect body
                    break;
                }
            }
        }
        if (n) {
            unsigned amount=n-pos;
            if (amount>size-bytes) return "DL SIZE MISMATCH";
            if (amount && fwrite(buf+pos,1,amount,file)!=amount) return "DL WRITE ERROR";
            crc=modelCRC(crc,buf+pos,amount);
            bytes+=amount;
            return nullptr;
        }
        if (bytes!=size || crc!=checksum) return "DL CHECKSUM MISMATCH";
        int result=fclose(file);
        file=nullptr;
        if (result || rename(temp,path)) return "DL CACHE ERROR";
        *temp=0;
    }
    closeTransfer();
    // A dictionary can be shared by many entries. The cache key includes
    // file type, length and CRC. The loader revalidates bytes on use.
    for (unsigned i=first(kind+1,checksum);i<total;i=next(kind+1,i)) {
        auto& other=models[i];
        if (other.type && other.crc[kind]==checksum && other.size[kind]==size)
            other.ready|=1u<<kind;
    }
    ++cursor;
    stage=Scan;
    since=now-100;
    return nullptr;
}
