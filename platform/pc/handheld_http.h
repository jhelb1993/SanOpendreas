#pragma once
#include "src/multiplayer/stream_url.h"
#include "src/multiplayer/tls.h"
#include <SDL_timer.h>
#ifdef __vita__
#include <psp2/net/net.h>
#include <cstdlib>
#else
#include <sys/socket.h>
#include <netdb.h>
#ifdef __SWITCH__
#include <switch.h>
#endif
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#endif
#include <cstdio>
#include <strings.h>

namespace mp::handheld {
// Worker threads only. HTTP/1.0 requests a close-delimited body. Leave
// redirects to the radio approval code so a new host always needs consent.
struct Connection {
    int fd=-1;
    mp::DownloadTLS* tls=nullptr;
    ~Connection() {
        mp::closeTLS(tls);
#ifdef __vita__
        if (fd>=0) sceNetSocketClose(fd);
#else
        if (fd>=0) ::close(fd);
#endif
    }
};

template<class Headers,class Feed,class Cancel>
bool get(const char* url,Headers& response,Feed feed,Cancel cancel) {
    char origin[112];
    if (!mp::streamOrigin(url,origin)) return false;
    bool secure=url[4]=='s';
    const char* authority=origin+(secure ? 8 : 7);
    const char* path=url+strlen(origin);
    char request[512];
    int length=snprintf(request,sizeof request,
        "GET %s%s HTTP/1.0\r\nHost: %s\r\nUser-Agent: SanOpendreas\r\nConnection: close\r\n\r\n",
        *path=='/' ? "" : "/",path,authority);
    if (length<=0 || length>=int(sizeof request)) return false;
    char host[112];
    strcpy(host,authority);
    char* port=strchr(host,':');
    if (port) *port++=0;
    Connection c;
#ifdef __vita__
    // The Vita server directory only uses HTTPS.
    if (!secure) return false;
    SceNetSockaddrIn peer{};
    peer.sin_len=sizeof peer;
    peer.sin_family=SCE_NET_AF_INET;
    peer.sin_port=sceNetHtons(port ? atoi(port) : 443);
    int resolver=sceNetResolverCreate("directory",nullptr,0);
    if (resolver<0) return false;
    int rc=sceNetResolverStartNtoa(resolver,host,&peer.sin_addr,5000000,1,0);
    sceNetResolverDestroy(resolver);
    if (rc<0) return false;
    c.fd=sceNetSocket("directory",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,SCE_NET_IPPROTO_TCP);
    int yes=1;
    if (c.fd<0 || sceNetSetsockopt(c.fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&yes,sizeof yes)<0) return false;
    rc=sceNetConnect(c.fd,reinterpret_cast<SceNetSockaddr*>(&peer),sizeof peer);
    if (rc<0 && unsigned(rc)!=SCE_NET_ERROR_EINPROGRESS) return false;
#else
    addrinfo hints{},*addr=nullptr;
    hints.ai_family=AF_INET;
    hints.ai_socktype=SOCK_STREAM;
#ifdef __SWITCH__
    // Public Internet hostnames do not use Nintendo service discovery.
    bool discovery=resolverGetEnableServiceDiscovery();
    resolverSetEnableServiceDiscovery(false);
#endif
    int rc=getaddrinfo(host,port ? port : secure ? "443" : "80",&hints,&addr);
#ifdef __SWITCH__
    resolverSetEnableServiceDiscovery(discovery);
#endif
    if (rc) return false;
    c.fd=socket(AF_INET,SOCK_STREAM,0);
    bool ok=c.fd>=0 && fcntl(c.fd,F_SETFL,O_NONBLOCK)>=0 &&
        (!connect(c.fd,addr->ai_addr,addr->ai_addrlen) || errno==EINPROGRESS);
    freeaddrinfo(addr);
    if (!ok) return false;
    pollfd p{c.fd,POLLOUT,0};
#endif
    unsigned last=SDL_GetTicks(),used=0,total=0;
    int sent=0;
    bool body=false;
    char line[4096];
    unsigned char buf[4096];
    while (!cancel() && SDL_GetTicks()-last<10000) {
        const char* out=sent<length ? request+sent : nullptr;
        int n;
#ifdef __vita__
        if (mp::transferTLS(c.tls,c.fd,host,out,buf,sizeof buf,n)) return false;
#else
        if (out) {
            int ready=poll(&p,1,50);
            if (!ready) continue;
            if (ready<0 || !(p.revents&POLLOUT) || (p.revents&POLLERR)) return false;
        }
        if (secure) {
            if (mp::transferTLS(c.tls,c.fd,host,out,buf,sizeof buf,n)) return false;
        } else {
            n=out ? send(c.fd,out,length-sent,0) : recv(c.fd,buf,sizeof buf,0);
            if (n<0 && errno!=EAGAIN && errno!=EWOULDBLOCK && errno!=EINTR) return false;
        }
#endif
        if (n<0) { SDL_Delay(5); continue; }
        if (!n) return body && response.status==200;
        last=SDL_GetTicks();
        if (out) { sent+=n; continue; }
        int at=0;
        while (!body && at<n) {
            char ch=buf[at++];
            if (!ch || ++total>32768 || used>=sizeof line-1) return false;
            if (ch!='\n') { line[used++]=ch; continue; }
            if (used && line[used-1]=='\r') --used;
            line[used]=0;
            if (!response.status) {
                if (sscanf(line,"HTTP/%*s %3u",&response.status)!=1 || response.status<200) return false;
            } else if (!used) {
                if (response.status!=200) return false;
                body=true;
            } else {
                if (!strncasecmp(line,"Transfer-Encoding:",18)) return false;
                response.header(line,used);
            }
            used=0;
        }
        if (at<n && !feed(buf+at,unsigned(n-at))) return false;
    }
    return false;
}
}
