#include <open.mp>
#if !defined VISIBILITY_MENU
const TestRows = 8;
new TestActions[][][] = {
    {"3D pickups", "/models"},
    {"Contact test", "/contact"},
    {"Clear", "/clear"},
    {"Stars and clock", "/stars"},
    {"Widescreen", "/wide"},
    {"Reset HUD", "/resethud"},
    {"Scoreboard", "/scoretest"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
main() {}
public OnGameModeInit() {
    CreateTestMenu();
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    return 1;
}
#endif
new items[MAX_PLAYERS][4];
new bool:contactOnly[MAX_PLAYERS];
stock ClearItems(playerid) {
    for (new i=0;i<4;i++) {
        if (items[playerid][i]!=INVALID_PICKUP) DestroyPlayerPickup(playerid,items[playerid][i]);
        items[playerid][i]=INVALID_PICKUP;
    }
}
public OnPlayerConnect(playerid) {
    for (new i=0;i<4;i++) items[playerid][i]=INVALID_PICKUP;
    return 1;
}
#if !defined VISIBILITY_MENU
public OnPlayerSpawn(playerid) {
    ClearItems(playerid);
    SetPlayerHealth(playerid,50.0);
    SetPlayerArmour(playerid,0.0);
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    return PickupCommand(playerid,cmdtext);
}
#endif
stock PickupCommand(playerid, const cmdtext[]) {
    new Float:x,Float:y,Float:z;
    GetPlayerPos(playerid,x,y,z);
    if (!strcmp(cmdtext,"/scoretest")) {
        if (TestActive(playerid)) TestClose(playerid);
        SetPlayerScore(playerid,-42);
        SetPlayerColor(playerid,0x60E0BBFF);
        SendClientMessage(playerid,-1,"Open the scoreboard and select a player to receive 7 points.");
        return 1;
    }
    if (!strcmp(cmdtext,"/stars")) {
        SetPlayerWantedLevel(playerid,4);
        SetPlayerTime(playerid,18,30);
        TogglePlayerClock(playerid,true);
        return 1;
    }
    if (!strcmp(cmdtext,"/wide")) {
        TogglePlayerWidescreen(playerid,true);
        return 1;
    }
    if (!strcmp(cmdtext,"/resethud")) {
        TogglePlayerWidescreen(playerid,false);
        TogglePlayerClock(playerid,false);
        SetPlayerWantedLevel(playerid,0);
        SetPlayerTime(playerid,12,0);
        return 1;
    }
    if (!strcmp(cmdtext,"/models")) {
        ClearItems(playerid);
        contactOnly[playerid]=false;
        new models[]={1240,1242,1212,356};
        for (new i=0;i<4;i++) items[playerid][i]=CreatePlayerPickup(playerid,models[i],2,x-3.0+float(i)*2.0,y+2.2,z);
        if (TestActive(playerid)) TestClose(playerid);
        SendClientMessage(playerid,-1,"Walk into the heart, armour, money or M4 to collect it.");
        return 1;
    }
    if (!strcmp(cmdtext,"/contact")) {
        ClearItems(playerid);
        contactOnly[playerid]=true;
        items[playerid][0]=CreatePlayerPickup(playerid,1212,2,x,y,z);
        return 1;
    }
    if (!strcmp(cmdtext,"/clear")) {
        ClearItems(playerid);
        return 1;
    }
    return 0;
}
public OnPlayerPickUpPlayerPickup(playerid,pickupid) {
    if (pickupid==INVALID_PICKUP) return 1;
    for (new i=0;i<4;i++) {
        if (items[playerid][i]!=pickupid) continue;
        items[playerid][i]=INVALID_PICKUP;
        DestroyPlayerPickup(playerid,pickupid);
        if (contactOnly[playerid]) {
            printf("Money pickup confirmed for %d",playerid);
            SendClientMessage(playerid,-1,"Contact received. No local cash reward.");
            return 1;
        }
        switch (i) {
            case 0: {
                SetPlayerHealth(playerid,100.0);
                SendClientMessage(playerid,-1,"Health restored");
            }
            case 1: {
                SetPlayerArmour(playerid,100.0);
                SendClientMessage(playerid,-1,"Armour restored");
            }
            case 2: {
                GivePlayerMoney(playerid,100);
                SendClientMessage(playerid,-1,"Cash +$100");
            }
            case 3: {
                GivePlayerWeapon(playerid,WEAPON_M4,120);
                SendClientMessage(playerid,-1,"M4 +120 rounds");
            }
        }
        printf("Collected item %d for player %d",i,playerid);
        break;
    }
    return 1;
}

public OnPlayerClickPlayer(playerid,clickedplayerid,CLICK_SOURCE:source) {
    if (source!=CLICK_SOURCE_SCOREBOARD) return 0;
    printf("Scoreboard click %d -> %d",playerid,clickedplayerid);
    SetPlayerScore(playerid,GetPlayerScore(playerid)+7);
    return 1;
}
