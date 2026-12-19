#pragma once
#include "src/multiplayer/client.h"

namespace mp::directory {
struct Entry {
    char ip[16]{},port[6]{};
    Info info{};
    int ping=-1;
};
enum { Max=2048 };
enum Status { Idle, Loading, Ready, Cached, Failed };
extern Entry servers[Max];
extern unsigned count;
Status poll();
void refresh(const char* settings);
bool parse(char* text);
void startLan(unsigned port);
bool receiveLan(Entry& result);
void stopLan();
}
