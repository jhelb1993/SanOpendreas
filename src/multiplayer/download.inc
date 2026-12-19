// Included in namespace mp. One bounded transfer per session, pumped by update().
void Downloads::closeTransfer() {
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
    for (auto& m:models) m.type=0;
    ++revision;
    cursor=total=received=budget=world=0;
    pending=false;
    stage=Idle;
}

void Downloads::refresh(uint32_t now) {
    if (stage==Confirm) { pending=true; return; }
    closeTransfer();
    cursor=0;
    since=now;
    stage=Scan;
}

int Downloads::index(int id) const {
    for (unsigned i=0;i<total;i++) {
        const auto& m=models[i];
        if (m.type && m.id==id && (m.world==-1 || m.world==world)) return int(i);
    }
    return -1;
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
        if (!models[index].type) ++received;
        ++revision;
        models[index]=m;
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
        // Never resolve names or follow redirects. Connect only to the selected
        // IPv4 peer on the game port or the default artwork port.
        char url[256]{},prefix[32];
        memcpy(url,p+7,p[6]);
        for (unsigned i=0;i<p[6];i++) if (p[7+i]<33 || p[7+i]>126) return "BAD DL URL";
        snprintf(prefix,sizeof prefix,"http://%s:",cfg.ip);
        if (strncmp(url,prefix,strlen(prefix))) return "DL REQUIRES SAME HOST HTTP";
        char* port=url+strlen(prefix);
        char* route=strchr(port,'/');
        if (!route) return "BAD DL URL";
        *route++=0;
        if (strcmp(port,cfg.port) && strcmp(port,"7777")) return "DL PORT NOT ALLOWED";
        snprintf(request,sizeof request,"GET /%s HTTP/1.0\r\nHost: %s:%s\r\nUser-Agent: SAMP/0.3\r\nConnection: close\r\n\r\n",route,cfg.ip,port);
#ifdef __vita__
        SceNetSockaddrIn a{};
        a.sin_len=sizeof a;
        a.sin_family=SCE_NET_AF_INET;
        a.sin_port=sceNetHtons(atoi(port));
        int yes=1;
        fd=sceNetSocket("dl",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,SCE_NET_IPPROTO_TCP);
        if (fd<0 || sceNetInetPton(SCE_NET_AF_INET,cfg.ip,&a.sin_addr)!=1 ||
            sceNetSetsockopt(fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&yes,sizeof yes)<0) return "DL SOCKET ERROR";
        int result=sceNetConnect(fd,reinterpret_cast<SceNetSockaddr*>(&a),sizeof a);
        if (result<0 && unsigned(result)!=SCE_NET_ERROR_EINPROGRESS) return "DL CONNECT ERROR";
#else
        sockaddr_in a{};
        a.sin_family=AF_INET;
        a.sin_port=htons(atoi(port));
        fd=socket(AF_INET,SOCK_STREAM,0);
        if (fd<0 || inet_pton(AF_INET,cfg.ip,&a.sin_addr)!=1 || fcntl(fd,F_SETFL,O_NONBLOCK)<0 ||
            (connect(fd,reinterpret_cast<sockaddr*>(&a),sizeof a)<0 && errno!=EINPROGRESS)) return "DL CONNECT ERROR";
#endif
        stage=Connect;
        since=now;
    }
    return nullptr;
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
    if (received!=total || stage==Confirm || stage==Url) return nullptr;
    if (stage==Scan) {
        if (now-since<100) return nullptr;
        for (;cursor<total*2;cursor++) {
            const auto& m=models[cursor/2];
            if ((m.world==-1 || m.world==world) && !(m.ready&(1u<<(cursor%2)))) break;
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
#ifdef __vita__
        int n=writing ? sceNetSend(fd,request+sent,strlen(request)-sent,0) : sceNetRecv(fd,buf,sizeof buf,0);
        if (unsigned(n)==SCE_NET_ERROR_EWOULDBLOCK || unsigned(n)==SCE_NET_ERROR_EINTR ||
            (writing && unsigned(n)==SCE_NET_ERROR_ENOTCONN)) return nullptr;
#else
        int flags=0;
#ifdef MSG_NOSIGNAL
        flags=MSG_NOSIGNAL;
#endif
        int n=writing ? send(fd,request+sent,strlen(request)-sent,flags) : recv(fd,buf,sizeof buf,0);
        if (n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR || (writing && errno==ENOTCONN))) return nullptr;
#endif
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
                    if (used<13 || (memcmp(header,"HTTP/1.1 200 ",13) && memcmp(header,"HTTP/1.0 200 ",13)))
                        return "DL HTTP ERROR";
                    snprintf(temp,sizeof temp,"%s.part",path);
                    file=fopen(temp,"wb");
                    if (!file) return "DL CACHE ERROR";
                    stage=Body;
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
    model.ready|=1u<<kind;
    ++cursor;
    stage=Scan;
    since=now-100;
    return nullptr;
}
