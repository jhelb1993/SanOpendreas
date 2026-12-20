#pragma once
#include <cstring>

namespace mp {
// Keep the approval text identical to the HTTP authority. No userinfo,
// control characters, ambiguous backslashes or URL lists.
inline bool streamOrigin(const char* url,char (&origin)[112]) {
    unsigned base=!strncmp(url,"https://",8) ? 8 : !strncmp(url,"http://",7) ? 7 : 0;
    if (!base) return false;
    unsigned i=base;
    for (;url[i] && url[i]!='/' && url[i]!='?';i++) {
        char c=url[i];
        if (c==':') break;
        if (!(c>='a' && c<='z') && !(c>='A' && c<='Z') &&
            !(c>='0' && c<='9') && c!='.' && c!='-') return false;
    }
    if (i==base) return false;
    if (url[i]==':') {
        unsigned port=0;
        while (url[++i]>='0' && url[i]<='9') {
            port=port*10+unsigned(url[i]-'0');
            if (port>65535) return false;
        }
        if (!port || (url[i] && url[i]!='/' && url[i]!='?')) return false;
    }
    if (i>=sizeof origin) return false;
    for (const auto* p=reinterpret_cast<const unsigned char*>(url);*p;p++)
        if (*p<=32 || *p>=127 || *p=='\\') return false;
    memcpy(origin,url,i);
    origin[i]=0;
    return true;
}
}
