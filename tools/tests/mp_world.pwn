#include <open.mp>
new zone, car, crate[MAX_PLAYERS], box[MAX_PLAYERS];
const TestRows = 14;
new TestActions[][][] = {
    {"Paint crate", "/paint"},
    {"Replace texture", "/texture"},
    {"Grove sign", "/sign"},
    {"Wear cone", "/hat"},
    {"Remove cone", "/off"},
    {"Carry box", "/carry"},
    {"Move crate", "/move"},
    {"Stop crate", "/stop"},
    {"Reset position", "/reset"},
    {"Remove crates", "/remove"},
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
    if (!strcmp(cmdtext,"/paint"))
        SetPlayerObjectMaterial(playerid,id,0,-1,"none","none",0xFFFF4040);
    else if (!strcmp(cmdtext,"/texture"))
        SetPlayerObjectMaterial(playerid,id,0,1271,"gunbox","Crate_B");
    else if (!strcmp(cmdtext,"/sign"))
        SetPlayerObjectMaterialText(playerid,id,"GROVE",0,OBJECT_MATERIAL_SIZE_256x128,"Arial",48,true,0xFFFFFFFF,0xFF005533,OBJECT_MATERIAL_TEXT_ALIGN_CENTER);
    else if (!strcmp(cmdtext,"/hat"))
        SetPlayerAttachedObject(playerid,0,1238,2,0.3,0.0,0.0,0.0,90.0,0.0,0.6,0.6,0.6);
    else if (!strcmp(cmdtext,"/off")) RemovePlayerAttachedObject(playerid,0);
    else if (!strcmp(cmdtext,"/carry"))
        AttachPlayerObjectToPlayer(playerid,box[playerid],playerid,0.75,0.0,0.0,0.0,0.0,0.0);
    else if (!strcmp(cmdtext,"/move"))
        MovePlayerObject(playerid,id,2497.0,-1660.0,13.0,2.0,0.0,0.0,90.0);
    else if (!strcmp(cmdtext,"/stop")) StopPlayerObject(playerid,id);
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
