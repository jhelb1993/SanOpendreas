#include <open.mp>
const TestRows = 4;
new TestActions[][][] = {
    {"Colours / accents", "/colours"},
    {"Message burst", "/burst"},
    {"Check uptime", "/uptime"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
main() {}
public OnGameModeInit() {
    CreateTestMenu();
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    return 1;
}
public OnPlayerSpawn(playerid) {
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
public OnClientCheckResponse(playerid, actionid, memaddr, retndata) {
    if (actionid == 72) {
        printf("Client uptime %u result %d",memaddr,retndata);
        SendClientMessage(playerid,-1,"Client uptime (ms, low 32 bits) %u",memaddr);
    }
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (!strcmp(cmdtext,"/uptime")) {
        SendClientCheck(playerid,72,0,0,2);
        return 1;
    }
    if (TestMenu(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/colours")) {
        SendClientMessage(playerid,-1,"{FA7050}Rot {60FF80}Gr%cn {66BFFF}Blau {FFFFFF}%c%c%c %c%c%c %c",252,196,214,220,228,246,252,223);
        SendClientMessage(playerid,-1,"White {FFD060}This gold sentence should wrap across multiple lines without losing its original colour. {66FFCC}End.");
        return 1;
    }
    if (!strcmp(cmdtext,"/burst")) {
        for (new i=1;i<=16;i++) SendClientMessage(playerid,-1,"Message %d / 16",i);
        return 1;
    }
    return 0;
}
public OnPlayerText(playerid,text[]) {
    if (strlen(text)==5) printf("Chat bytes %d %d %d %d %d",text[0],text[1],text[2],text[3],text[4]);
    SendClientMessage(playerid,-1,"Echo {66FFCC}%s",text);
    return 0;
}

// Automated loopback test only. Count unique payloads independently of delivery order.
new bool:mapPoints[MAX_PLAYERS][100], pointCount[MAX_PLAYERS];
public OnPlayerConnect(playerid) {
    pointCount[playerid]=0;
    for (new i=0;i<100;i++) mapPoints[playerid][i]=false;
    return 1;
}
public OnPlayerClickMap(playerid,Float:fX,Float:fY,Float:fZ) {
    if (fY!=-1234.0 || fZ!=12.0 || fX<0.0 || fX>=100.0) return 0;
    new index=floatround(fX);
    if (index>=100 || mapPoints[playerid][index]) return 0;
    mapPoints[playerid][index]=true;
    if (++pointCount[playerid]==100) SendClientMessage(playerid,-1,"100 unique map clicks");
    return 1;
}
