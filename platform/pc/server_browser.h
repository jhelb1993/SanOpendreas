#pragma once
#include "src/multiplayer/client.h"
#include <cstdio>
#include <cstring>
#if !defined(__vita__) && !defined(__3DS__) && !defined(_WIN32)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace mp {
struct Browser {
    enum Page { Editor, Favorites, Players } page=Editor;
    enum { Capacity=32, Rows=9 };
    struct Favorite {
        char ip[16]{},port[6]{},password[33]{};
    } favorites[Capacity]{};
    unsigned count{},selected{};
    struct Recent { char ip[16]{},port[6]{}; } history[16]{};
    unsigned recent{};
    bool recorded{};
    void record(const Config& c) {
        unsigned at=0;
        while (at<recent && (strcmp(c.ip,history[at].ip) || strcmp(c.port,history[at].port))) ++at;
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
    Config local{};
    // The loopback shortcut is always first and does not consume a favorite.
    int favoriteAt(unsigned row) const {
        int pinned=find(local);
        if (!row) return pinned;
        int i=int(row)-1;
        return pinned>=0 && i>=pinned ? i+1 : i;
    }
    unsigned rows() const { return count+(find(local)<0); }

    int find(const Config& c) const {
        for (unsigned i=0;i<count;i++)
            if (!strcmp(c.ip,favorites[i].ip) && !strcmp(c.port,favorites[i].port)) return int(i);
        return -1;
    }
    void loadPassword(const Config& c) {
        int i=find(c);
        strcpy(password,i<0 ? "" : favorites[i].password);
    }
    void remove(unsigned i) {
        if (i>=count) return;
        for (;i+1<count;i++) favorites[i]=favorites[i+1];
        favorites[--count]={};
        if (selected>=count) selected=count ? count-1 : 0;
    }
    int add(const Config& c) {
        int i=find(c);
        if (i>=0 || !c.valid() || count==Capacity) return i;
        auto& f=favorites[count];
        strcpy(f.ip,c.ip);
        strcpy(f.port,c.port);
        return int(count++);
    }
    void load(FILE* file,Config& c) {
        Config loaded;
        if (fscanf(file,"%15s %5s %20s",loaded.ip,loaded.port,loaded.nick)!=3 || !loaded.valid()) return;
        c=loaded;
        char line[96];
        while (fgets(line,sizeof line,file)) {
            if (sscanf(line,"H %15s %5s",loaded.ip,loaded.port)==2 && loaded.valid()) {
                record(loaded);
                continue;
            }
            int pos=0;
            if (sscanf(line,"F %15s %5s%n",loaded.ip,loaded.port,&pos)!=2 || find(loaded)>=0) continue;
            int i=add(loaded);
            if (i<0 || line[pos]!=' ') continue;
            const char* value=line+pos+1;
            size_t len=strcspn(value,"\r\n");
            if (len<=32) memcpy(favorites[i].password,value,len);
        }
        loadPassword(c);
    }
    bool save(const char* path,const Config& c) const {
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
