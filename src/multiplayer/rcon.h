#pragma once

namespace mp {
// Only reserve the exact /rcon token. Server commands such as /rconhelp
// continue to use RPC 50. Preserve case inside the command and password.
struct Rcon {
    const char* command{};
    const char* password{};
    static const char* token(const char* p,const char* name) {
        while (*p==' ' || *p=='\t') ++p;
        while (*name) {
            char c=*p++;
            if (c>='A' && c<='Z') c+='a'-'A';
            if (c!=*name++) return nullptr;
        }
        if (*p && *p!=' ' && *p!='\t') return nullptr;
        while (*p==' ' || *p=='\t') ++p;
        return p;
    }
    explicit Rcon(const char* text) {
        command=token(text,"/rcon");
        if (command) password=token(command,"login");
    }
};
}
