#include <open.mp>
const TestRows = 5;
new TestActions[][][] = {
    {"Johnson house", "/house"},
    {"Burger Shot", "/burger"},
    {"Police station", "/lspd"},
    {"Grove Street", "/outside"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
main() {}
public OnGameModeInit() {
    CreateTestMenu();
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_KNIFE,1,WEAPON_GRENADE,3,WEAPON_COLT45,17);
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
public OnPlayerSpawn(playerid) {
    SetPlayerInterior(playerid,0);
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/house",true)) {
        SetPlayerInterior(playerid,3);
        SetPlayerPos(playerid,2496.05,-1695.24,1014.75);
    } else if (!strcmp(cmdtext,"/burger",true)) {
        SetPlayerPos(playerid,363.11,-74.87,1001.51);
        SetPlayerInterior(playerid,10);
    } else if (!strcmp(cmdtext,"/lspd",true)) {
        SetPlayerInterior(playerid,6);
        SetPlayerPos(playerid,246.78,63.90,1003.65);
    } else if (!strcmp(cmdtext,"/outside",true)) {
        SetPlayerPos(playerid,2495.0,-1663.5,13.4);
        SetPlayerInterior(playerid,0);
    } else return 0;
    SetPlayerFacingAngle(playerid,0.0);
    SetCameraBehindPlayer(playerid);
    return 1;
}
