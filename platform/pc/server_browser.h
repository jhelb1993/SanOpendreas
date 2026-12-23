#pragma once
#include "src/multiplayer/endpoint.h"
#include <cstdio>
#include <cstring>
#if !defined(__vita__) && !defined(__3DS__) && !defined(_WIN32)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace mp {
struct BrowserClient : Client {
    using Client::Client;
    ServerLookup lookup{};
    Config resolved{};
    bool resolving{},joining{},playersPending{},failed{};
    void disconnect() {
        resolving=joining=playersPending=failed=false;
        Client::disconnect();
    }
    bool active() const { return resolving || Client::active(); }
    State status() const { return failed ? State::Error : resolving ? State::Waiting : Client::status(); }
    void requestPlayers(uint32_t now) {
        if (resolving) playersPending=true;
        else Client::requestPlayers(now);
    }
    void connect(const Endpoint& address,uint32_t now,bool join=false) {
        disconnect();
        lookup={address,now,false};
        joining=join;
        resolving=true;
        update(now);
    }
    void update(uint32_t now) {
        if (!resolving) return Client::update(now);
        int result=lookup.poll(now,resolved);
        if (!result) return;
        resolving=false;
        failed=result<0;
        if (failed || joining) return;
        Client::connect(resolved,now);
        if (playersPending) Client::requestPlayers(now);
    }
};

struct Browser {
    enum Page { Editor, Favorites, Players } page=Editor;
    enum { Capacity=32, Rows=9 };
    struct Favorite {
        char ip[254]{},port[6]{},password[33]{};
    } favorites[Capacity]{};
    unsigned count{},selected{},codepage=1252;
    struct Recent { char ip[254]{},port[6]{}; } history[16]{};
    unsigned recent{};
    bool recorded{};
    void record(const Endpoint& c) {
        unsigned at=0;
        while (at<recent && (strcasecmp(c.ip,history[at].ip) || strcmp(c.port,history[at].port))) ++at;
        if (at==recent && recent<16) ++recent;
        if (at>=16) at=15;
        for (;at;--at) history[at]=history[at-1];
        strcpy(history[0].ip,c.ip);
        strcpy(history[0].port,c.port);
    }
    char password[33]{},backup[33]{};
    bool reveal{},autoCheck=true;
    bool checkingLocal{},localOnline{};
    uint32_t localStart{};
    Endpoint local{};
    // The loopback shortcut is always first and does not consume a favorite.
    int favoriteAt(unsigned row) const {
        int pinned=find(local);
        if (!row) return pinned;
        int i=int(row)-1;
        return pinned>=0 && i>=pinned ? i+1 : i;
    }
    unsigned rows() const { return count+(find(local)<0); }

    int find(const Endpoint& c) const {
        for (unsigned i=0;i<count;i++)
            if (!strcasecmp(c.ip,favorites[i].ip) && !strcmp(c.port,favorites[i].port)) return int(i);
        return -1;
    }
    void loadPassword(const Endpoint& c) {
        int i=find(c);
        strcpy(password,i<0 ? "" : favorites[i].password);
    }
    void remove(unsigned i) {
        if (i>=count) return;
        for (;i+1<count;i++) favorites[i]=favorites[i+1];
        favorites[--count]={};
        if (selected>=count) selected=count ? count-1 : 0;
    }
    int add(const Endpoint& c) {
        int i=find(c);
        if (i>=0 || !c.valid() || count==Capacity) return i;
        auto& f=favorites[count];
        strcpy(f.ip,c.ip);
        strcpy(f.port,c.port);
        return int(count++);
    }
    void load(FILE* file,Endpoint& c) {
        Endpoint loaded;
        if (fscanf(file,"%253s %5s %20s",loaded.ip,loaded.port,loaded.nick)!=3 || !loaded.valid()) return;
        c=loaded;
        char line[320];
        while (fgets(line,sizeof line,file)) {
            if (!strncmp(line,"OMP_REQUIRED",12) && strcspn(line,"\r\n")==12) {
                c.ompEncryption=true;
                continue;
            }
            unsigned cp;
            if (sscanf(line,"CP %u",&cp)==1 && cp>=1250 && cp<=1252) { codepage=cp; continue; }
            if (sscanf(line,"H %253s %5s",loaded.ip,loaded.port)==2 && loaded.valid()) {
                record(loaded);
                continue;
            }
            int pos=0;
            if (sscanf(line,"F %253s %5s%n",loaded.ip,loaded.port,&pos)!=2 || find(loaded)>=0) continue;
            int i=add(loaded);
            if (i<0 || line[pos]!=' ') continue;
            const char* value=line+pos+1;
            size_t len=strcspn(value,"\r\n");
            if (len<=32) memcpy(favorites[i].password,value,len);
        }
        loadPassword(c);
    }
    bool save(const char* path,const Endpoint& c) const {
        if (!*path || !c.valid()) return false;
#if !defined(__vita__) && !defined(__3DS__) && !defined(_WIN32)
        int fd=open(path,O_WRONLY|O_CREAT|O_NOFOLLOW,0600);
        if (fd<0) return false;
        if (fchmod(fd,0600)!=0 || ftruncate(fd,0)!=0) { close(fd); return false; }
        FILE* file=fdopen(fd,"w");
        if (!file) { close(fd); return false; }
#else
        FILE* file=fopen(path,"w");
        if (!file) return false;
#endif
        bool ok=fprintf(file,"%s\n%s\n%s\n",c.ip,c.port,c.nick)>0;
        if (ok) ok=fprintf(file,"CP %u\n",codepage)>0;
        if (ok && c.ompEncryption) ok=fputs("OMP_REQUIRED\n",file)>=0;
        for (unsigned i=0;i<count && ok;i++) {
            const auto& f=favorites[i];
            ok=fprintf(file,"F %s %s%s%s\n",f.ip,f.port,*f.password ? " " : "",f.password)>0;
        }
        for (unsigned i=recent;i && ok;--i)
            ok=fprintf(file,"H %s %s\n",history[i-1].ip,history[i-1].port)>0;
        return fclose(file)==0 && ok;
    }
};
}
