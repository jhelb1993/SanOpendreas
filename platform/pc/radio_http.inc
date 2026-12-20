// Included inside pc_stream's worker namespace. No network library follows
// redirects itself. Resolve and approve every destination before connecting.
using Url=char[256];
char approved[112];
bool resolve(const char* base,const char* ref,Url& out) {
    char origin[112];
    if (!*ref || !mp::streamOrigin(base,origin)) return false;
    size_t prefix=0;
    if (!strncmp(ref,"//",2)) prefix=strchr(base,':')-base+1;
    else if (*ref=='/') prefix=strlen(origin);
    else if (!strstr(ref,"://")) {
        if (ref[strcspn(ref,"/?#:")]==':') return false;
        prefix=strcspn(base,"?#");
        if (*ref!='?') while (prefix>strlen(origin) && base[prefix-1]!='/') --prefix;
        if (prefix==strlen(origin) && *ref!='?') {
            if (strlen(ref)+prefix+1>=sizeof out) return false;
            memcpy(out,base,prefix);
            out[prefix++]='/';
        } else memcpy(out,base,prefix);
    }
    if (prefix+strlen(ref)>=sizeof out) return false;
    if (*ref=='/') memcpy(out,base,prefix);
    strcpy(out+prefix,ref);
    return mp::streamOrigin(out,origin);
}
bool authorize(const char* url) {
    if (cancel || !mp::streamOrigin(url,destination)) return false;
    if (strcmp(destination,approved)) {
        waiting=true;
        while (waiting && !cancel) waitSpace();
        if (cancel) return false;
        strcpy(approved,destination);
    }
    return !cancel;
}
struct Response {
    unsigned status;
    Url location;
    char text[16385];
    unsigned size;
    bool playlist,audio,invalid,segment;
    int pid;
    unsigned fill;
    uint8_t packet[188];
    void header(const char* line,size_t n) {
        while (n && (line[n-1]=='\r' || line[n-1]==' ' || line[n-1]=='\t')) --n;
        if (n>=9 && !strncasecmp(line,"Location:",9)) {
            line+=9; n-=9;
            while (n && (*line==' ' || *line=='\t')) { ++line; --n; }
            if (n && n<sizeof location && !memchr(line,0,n)) {
                memcpy(location,line,n);
                location[n]=0;
            }
        } else if (n>=13 && !strncasecmp(line,"Content-Type:",13)) {
            for (size_t i=13;i+7<=n;i++) if (!strncasecmp(line+i,"mpegurl",7) ||
                !strncasecmp(line+i,"scpls",5)) playlist=true;
        }
    }
    // Audio PES payloads from 188-byte MPEG-TS packets.
    bool transport() {
        auto* p=packet;
        if (p[0]!=0x47 || (p[1]&128)) return false;
        if (!(p[3]&16)) return true;
        int id=((p[1]&31)<<8)|p[2];
        unsigned i=(p[3]&32) ? 5u+p[4] : 4u;
        if (i>=188) return i==188;
        if (p[1]&64) {
            if (i+9>188 || memcmp(p+i,"\0\0\1",3) || (p[i+3]&0xe0)!=0xc0) return id!=pid;
            if (pid<0) pid=id;
            i+=9+p[i+8];
        }
        return id!=pid || (i<=188 && decoder.feed(p+i,188-i));
    }
    bool body(const uint8_t* data,unsigned n) {
        if (!n) return true;
        if (segment && (pid!=-2 || (!audio && *data==0x47))) {
            if (pid==-2) pid=-1;
            while (n--) {
                packet[fill++]=*data++;
                if (fill==188) {
                    fill=0;
                    if (!transport()) return false;
                }
            }
            return true;
        }
        if (segment || audio) { audio=true; return decoder.feed(data,n); }
        if (size+n>=sizeof text) return false;
        memcpy(text+size,data,n);
        size+=n;
        text[size]=0;
        if (!playlist && size>=12) {
            playlist=!strncasecmp(text,"#EXTM3U",7) || !strncasecmp(text,"[playlist]",10) ||
                !strncasecmp(text,"http://",7) || !strncasecmp(text,"https://",8);
            if (!playlist) {
                audio=true;
                return decoder.feed(reinterpret_cast<uint8_t*>(text),size);
            }
        }
        return true;
    }
    bool feed(unsigned n) {
        if (body(chunk,n)) return true;
        invalid=decoder.format!=Decoder::Pcm || decoder.remaining!=0;
        return false;
    }
};
