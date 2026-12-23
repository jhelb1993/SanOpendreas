#include <open.mp>
#include "../multiplayer/stop_object.inc"
new zone, car, crate[MAX_PLAYERS], box[MAX_PLAYERS];
new deck[MAX_PLAYERS];
new chain[MAX_PLAYERS][33];
const TestRows = 19;
new TestActions[][][] = {
    {"Paint crate", "/paint"},
    {"Replace texture", "/texture"},
    {"Grove sign", "/sign"},
    {"Wear cone", "/hat"},
    {"Remove cone", "/off"},
    {"Carry box", "/carry"},
    {"Move crate", "/move"},
    {"Turn 270 degrees", "/turn"},
    {"Shift mid-move", "/shift"},
    {"Stop crate", "/stop"},
    {"Reset position", "/reset"},
    {"Remove crates", "/remove"},
    {"High platform", "/highmap"},
    {"Underground", "/lowmap"},
    {"Return to Grove", "/mapreset"},
    {"Chain root first", "/chain"},
    {"Chain leaf first", "/reverse"},
    {"Remove chain", "/clearchain"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
main() {}
public OnGameModeInit() {
    CreateTestMenu();
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    CreateObject(1425,2491.5,-1659.5,12.95,0.0,0.0,15.0,100.0);
    car=CreateVehicle(411,2499.0,-1659.0,13.2,90.0,1,1,60);
    new cone=CreateObject(1238,2499.0,-1659.0,14.5,0.0,0.0,0.0);
    AttachObjectToVehicle(cone,car,0.0,0.0,1.05,0.0,0.0,0.0);
    zone=GangZoneCreate(2440.0,-1695.0,2510.0,-1640.0);
    return 1;
}
public OnPlayerConnect(playerid) {
    deck[playerid]=INVALID_OBJECT_ID;
    for (new i=0;i<33;i++) chain[playerid][i]=INVALID_OBJECT_ID;
    return 1;
}
public OnPlayerSpawn(playerid) {
    TestMenuHint(playerid);
    GangZoneShowForPlayer(playerid,zone,0x22CC6688);
    GangZoneFlashForPlayer(playerid,zone,0xDB467788);
    RemoveBuildingForPlayer(playerid,1211,2495.0,-1663.5,13.25,35.0);
    crate[playerid]=CreatePlayerObject(playerid,1224,2493.0,-1660.0,13.0,0.0,0.0,0.0,100.0);
    box[playerid]=CreatePlayerObject(playerid,1271,2493.0,-1660.0,14.0,0.0,0.0,0.0);
    AttachPlayerObjectToObject(playerid,box[playerid],crate[playerid],0.25,0.0,0.93,0.0,0.0,0.0);
    SetPlayerObjectMaterial(playerid,box[playerid],0,1271,"gunbox","Crate_B",0xFF55FF55);
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    new id=crate[playerid];
    if (!strcmp(cmdtext,"/chain") || !strcmp(cmdtext,"/reverse") || !strcmp(cmdtext,"/clearchain")) {
        for (new i=32;i>=0;i--) {
            if (chain[playerid][i]!=INVALID_OBJECT_ID) DestroyPlayerObject(playerid,chain[playerid][i]);
            chain[playerid][i]=INVALID_OBJECT_ID;
        }
        if (!strcmp(cmdtext,"/clearchain")) return 1;
        new bool:reverse=!strcmp(cmdtext,"/reverse");
        for (new i=0;i<33;i++) {
            new k=reverse ? 32-i : i;
            chain[playerid][k]=CreatePlayerObject(playerid,1271,2480.0,-1657.0,13.0,0.0,0.0,0.0);
        }
        for (new i=1;i<33;i++) {
            AttachPlayerObjectToObject(playerid,chain[playerid][i],chain[playerid][i-1],1.0,0.0,0.0,0.0,0.0,0.0);
        }
        SetPlayerObjectMaterial(playerid,chain[playerid][31],0,-1,"none","none",0xFF123456);
        return 1;
    }
    if (!strcmp(cmdtext,"/highmap") || !strcmp(cmdtext,"/lowmap") || !strcmp(cmdtext,"/mapreset")) {
        if (deck[playerid]!=INVALID_OBJECT_ID) {
            DestroyPlayerObject(playerid,deck[playerid]);
            deck[playerid]=INVALID_OBJECT_ID;
        }
        new bool:low=!strcmp(cmdtext,"/lowmap");
        SetPlayerVirtualWorld(playerid,low ? 7 : 0);
        SetPlayerInterior(playerid,low ? 3 : 0);
        if (!strcmp(cmdtext,"/mapreset")) {
            SetPlayerWorldBounds(playerid,20000.0,-20000.0,20000.0,-20000.0);
            SetPlayerPos(playerid,2495.0,-1663.5,13.25);
            return 1;
        }
        new Float:x=low ? -6400.0 : 4500.0, Float:y=low ? 7250.0 : -5100.0;
        new Float:z=low ? -450.0 : 65000.0;
        SetPlayerWorldBounds(playerid,x+8.0,x-8.0,y+8.0,y-8.0);
        deck[playerid]=CreatePlayerObject(playerid,1224,x,y,z,0.0,0.0,0.0);
        SetPlayerObjectMaterial(playerid,deck[playerid],0,-1,"none","none",low ? 0xFF55FF55 : 0xFFFF4040);
        // Start below the sky platform to exercise the full-column fallback.
        SetPlayerPosFindZ(playerid,x,y,low ? z+10.0 : z-10.0);
        return 1;
    }
    if (!strcmp(cmdtext,"/paint"))
        SetPlayerObjectMaterial(playerid,id,0,-1,"none","none",0xFFFF4040);
    else if (!strcmp(cmdtext,"/texture"))
        SetPlayerObjectMaterial(playerid,id,0,1271,"gunbox","Crate_B");
    else if (!strcmp(cmdtext,"/sign"))
        SetPlayerObjectMaterialText(playerid,id,"GROVE",0,OBJECT_MATERIAL_SIZE_256x128,"Arial",48,true,0xFFFFFFFF,0xFF005533,OBJECT_MATERIAL_TEXT_ALIGN_CENTER);
    else if (!strcmp(cmdtext,"/hat"))
        SetPlayerAttachedObject(playerid,0,1238,2,0.3,0.0,0.0,0.0,90.0,0.0,0.6,0.6,0.6,0xFF123456,0xFFABCDEF);
    else if (!strcmp(cmdtext,"/off")) RemovePlayerAttachedObject(playerid,0);
    else if (!strcmp(cmdtext,"/carry"))
        AttachPlayerObjectToPlayer(playerid,box[playerid],playerid,0.75,0.0,0.0,0.0,0.0,0.0);
    else if (!strcmp(cmdtext,"/move"))
        MovePlayerObject(playerid,id,2497.0,-1660.0,13.0,2.0,0.0,0.0,90.0);
    else if (!strcmp(cmdtext,"/turn"))
        MovePlayerObject(playerid,id,2497.0,-1660.0,13.0,2.0,0.0,0.0,270.0);
    else if (!strcmp(cmdtext,"/shift")) {
        SetPlayerObjectPos(playerid,id,2495.0,-1660.0,13.0);
        SetPlayerObjectRot(playerid,id,0.0,0.0,135.0);
    }
    else if (!strcmp(cmdtext,"/stop")) {
        if (!StopPlayerObjectSynced(playerid,id)) return 0;
        new Float:x, Float:y, Float:z, Float:rx, Float:ry, Float:rz;
        GetPlayerObjectPos(playerid,id,x,y,z);
        GetPlayerObjectRot(playerid,id,rx,ry,rz);
        SendClientMessage(playerid,-1,"Stopped X=%.5f Z-angle=%.5f",x,rz);
    }
    else if (!strcmp(cmdtext,"/reset")) {
        StopPlayerObject(playerid,id);
        SetPlayerObjectPos(playerid,id,2493.0,-1660.0,13.0);
        SetPlayerObjectRot(playerid,id,0.0,0.0,0.0);
        GangZoneStopFlashForPlayer(playerid,zone);
    } else if (!strcmp(cmdtext,"/remove")) {
        DestroyPlayerObject(playerid,box[playerid]);
        DestroyPlayerObject(playerid,id);
        GangZoneHideForPlayer(playerid,zone);
    } else return 0;
    return 1;
}
