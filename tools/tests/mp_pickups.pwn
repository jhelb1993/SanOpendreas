#include <open.mp>
#if !defined VISIBILITY_MENU
const TestRows = 15;
new gateType[MAX_PLAYERS];
new TestActions[][][] = {
    {"3D pickups", "/models"},
    {"Contact test", "/contact"},
    {"Clear", "/clear"},
    {"Stars and clock", "/stars"},
    {"Widescreen", "/wide"},
    {"Reset HUD", "/resethud"},
    {"Scoreboard", "/scoretest"},
    {"Pool stress", "/poolstress"},
    {"Next checkpoint", "/gate"},
    {"Player HUD", "/playerhud"},
    {"Clear player HUD", "/clearplayerhud"},
    {"Run clock", "/runclock"},
    {"Global hour", "/globalhour"},
    {"Freeze hour", "/freezehour"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
new bool:stressActive[MAX_PLAYERS], stressItems[MAX_PLAYERS][160], stressZones[MAX_PLAYERS][260];
stock ClearStress(playerid) {
    if (!stressActive[playerid]) return;
    stressActive[playerid]=false;
    for (new i=0;i<160;i++) if (stressItems[playerid][i]!=INVALID_PICKUP)
        DestroyPlayerPickup(playerid,stressItems[playerid][i]);
    for (new i=0;i<260;i++) if (stressZones[playerid][i]!=INVALID_GANG_ZONE)
        PlayerGangZoneDestroy(playerid,stressZones[playerid][i]);
}
public OnPlayerDisconnect(playerid,reason) {
    stressActive[playerid]=false;
    return 1;
}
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
    #if !defined VISIBILITY_MENU
        ClearStress(playerid);
    #endif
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
    gateType[playerid]=0;
    SetPlayerHealth(playerid,50.0);
    SetPlayerArmour(playerid,0.0);
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerEnterCheckpoint(playerid) {
    printf("GATE normal enter %d",playerid);
    return 1;
}
public OnPlayerLeaveCheckpoint(playerid) {
    printf("GATE normal leave %d",playerid);
    return 1;
}
public OnPlayerEnterRaceCheckpoint(playerid) {
    printf("GATE race enter %d",playerid);
    return 1;
}
public OnPlayerLeaveRaceCheckpoint(playerid) {
    printf("GATE race leave %d",playerid);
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
    #if !defined VISIBILITY_MENU
        if (!strcmp(cmdtext,"/runclock")) {
            if (TestActive(playerid)) TestClose(playerid);
            TogglePlayerClock(playerid,false);
            SetPlayerTime(playerid,23,58);
            SetPlayerWeather(playerid,8);
            TogglePlayerClock(playerid,true);
            return 1;
        }
        if (!strcmp(cmdtext,"/globalhour")) {
            if (TestActive(playerid)) TestClose(playerid);
            SetWorldTime(15);
            SetPlayerWeather(playerid,1);
            return 1;
        }
        if (!strcmp(cmdtext,"/freezehour")) {
            if (TestActive(playerid)) TestClose(playerid);
            TogglePlayerClock(playerid,false);
            SetWorldTime(6);
            SetPlayerWeather(playerid,9);
            return 1;
        }
        if (!strcmp(cmdtext,"/playerhud")) {
            if (TestActive(playerid)) TestClose(playerid);
            new name[24];
            format(name,sizeof name,"Driver_%d",playerid);
            SetPlayerName(playerid,name);
            ResetPlayerMoney(playerid);
            GivePlayerMoney(playerid,125);
            GivePlayerMoney(playerid,-200);
            SetPlayerWantedLevel(playerid,6);
            GameTextForPlayer(playerid,"First",8000,4);
            GameTextForPlayer(playerid,"~r~Debt~N~~h~$75",8000,3);
            return 1;
        }
        if (!strcmp(cmdtext,"/clearplayerhud")) {
            if (TestActive(playerid)) TestClose(playerid);
            ResetPlayerMoney(playerid);
            SetPlayerWantedLevel(playerid,0);
            HideGameTextForPlayer(playerid,3);
            return 1;
        }
        if (!strcmp(cmdtext,"/gate")) {
            new kind=gateType[playerid];
            gateType[playerid]=(kind+1)%9;
            SetPlayerCheckpoint(playerid,x-4.0,y+8.0,z,1.5);
            SetPlayerRaceCheckpoint(playerid,CP_TYPE:kind,x+2.0,y+8.0,z+(kind>=3 ? 2.0 : 0.0),
                x+2.0,y+16.0,z+8.0,2.0);
            SetPlayerMapIcon(playerid,99,x+6.0,y+8.0,z,0,0x62E5C4FF,MAPICON_GLOBAL_CHECKPOINT);
            return 1;
        }
    #endif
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
    #if !defined VISIBILITY_MENU
        if (!strcmp(cmdtext,"/poolstress")) {
            ClearItems(playerid);
            stressActive[playerid]=true;
            for (new i=0;i<160;i++)
                stressItems[playerid][i]=CreatePlayerPickup(playerid,i==159 ? 1240 : 1212,1,
                    x+float(i%16)-8.0,y+12.0-float(i/16),z);
            for (new i=0;i<260;i++) {
                new Float:left=x+float(i%20)*4.0-40.0,Float:bottom=y+float(i/20)*4.0-26.0;
                new zone=CreatePlayerGangZone(playerid,left,bottom,left+3.5,bottom+3.5);
                stressZones[playerid][i]=zone;
                if (zone==INVALID_GANG_ZONE) continue;
                PlayerGangZoneShow(playerid,zone,0x30BB8088);
                if (i>=256) PlayerGangZoneFlash(playerid,zone,0xFF4020FF);
            }
            if (TestActive(playerid)) TestClose(playerid);
            SendClientMessage(playerid,-1,"160 pickups and 260 radar zones. Use /tests > Clear to remove them.");
            return 1;
        }
    #endif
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
        items[playerid][0]=CreatePlayerPickup(playerid,1212,1,x,y,z);
        return 1;
    }
    if (!strcmp(cmdtext,"/clear")) {
        #if !defined VISIBILITY_MENU
            if (stressActive[playerid] && TestActive(playerid)) TestClose(playerid);
            DisablePlayerCheckpoint(playerid);
            DisablePlayerRaceCheckpoint(playerid);
            RemovePlayerMapIcon(playerid,99);
            gateType[playerid]=0;
        #endif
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
