#include <open.mp>
const TestRows = 5;
new TestActions[][][] = {
    {"Die in vehicle", "/vehicledeath"},
    {"Next spawn", "/nextlife"},
    {"Choose class", "/classdeath"},
    {"Deny next spawn", "/denyspawn"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
new bool:deny[MAX_PLAYERS];
main() {}
public OnGameModeInit() {
    CreateTestMenu();
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_COLT45,17,WEAPON_FIST,0,WEAPON_FIST,0);
    AddPlayerClass(285,2498.0,-1663.5,13.25,90.0,WEAPON_MP5,45,WEAPON_FIST,0,WEAPON_FIST,0);
    CreateVehicle(411,2496.45,-1663.5,13.1,0.0,3,1,-1);
    return 1;
}
public OnPlayerConnect(playerid) {
    deny[playerid]=false;
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
public OnPlayerRequestSpawn(playerid) {
    printf("REQUEST %d",playerid);
    if (!deny[playerid]) return 1;
    deny[playerid]=false;
    return 0;
}
public OnPlayerSpawn(playerid) {
    TestMenuHint(playerid);
    printf("SPAWN %d model %d",playerid,GetPlayerSkin(playerid));
    return 1;
}
public OnPlayerDeath(playerid,killerid,WEAPON:reason) {
    printf("DEATH %d killer %d reason %d",playerid,killerid,_:reason);
    SendDeathMessage(killerid,playerid,reason);
    return 1;
}
forward Fatal(playerid);
public Fatal(playerid) {
    if (IsPlayerConnected(playerid)) SetPlayerHealth(playerid,0.0);
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/vehicledeath")) {
        GivePlayerWeapon(playerid,WEAPON_M4,120);
        SetPlayerArmour(playerid,80.0);
        PutPlayerInVehicle(playerid,1,0);
    } else if (!strcmp(cmdtext,"/nextlife")) {
        SetSpawnInfo(playerid,255,285,2498.0,-1663.5,13.25,90.0,WEAPON_MP5,45);
    } else if (!strcmp(cmdtext,"/classdeath")) {
        ForceClassSelection(playerid);
    } else if (!strcmp(cmdtext,"/denyspawn")) {
        ForceClassSelection(playerid);
        deny[playerid]=true;
    } else return 0;
    SetTimerEx("Fatal",650,false,"i",playerid);
    return 1;
}
