#include <open.mp>
const TestRows = 12;
new TestActions[][][] = {
    {"Low gravity", "/low"},
    {"Normal gravity", "/normal"},
    {"Launch player", "/launch"},
    {"Limit area", "/bounds"},
    {"Clear limits", "/clear"},
    {"Explosion", "/boom"},
    {"Enter car", "/car"},
    {"Move car", "/moveveh"},
    {"Rotate car", "/turnveh"},
    {"Mark and lock", "/markveh"},
    {"Unmark and unlock", "/unlockveh"},
    {"Launch car", "/boost"},
    {"Spin car", "/spin"},
    {"Ghost cars", "/ghost"},
    {"Solid cars", "/solid"},
    {"Stunt bonus on", "/bonus"},
    {"Stunt bonus off", "/nobonus"},
    {"Exit vehicle", "/exitcar"},
    {"Freeze", "/freeze"},
    {"Unfreeze", "/unfreeze"},
    {"Find ground", "/floor"},
    {"Visit train", "/station"},
    {"Drive train", "/train"},
    {"Move train", "/railmove"},
    {"Reset", "/reset"},
    {"Fractional health", "/fractional"},
    {"Reset health", "/resethealth"},
    {"Fractional vehicle HP", "/fractionalcar"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
new car, train;
main() {}
public OnGameModeInit() {
    CreateTestMenu();
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_COLT45,100,WEAPON_KNIFE,1,WEAPON_GRENADE,3);
    car=CreateVehicle(492,2490.0,-1664.0,13.25,270.0,1,1,-1);
    CreateVehicle(492,2500.0,-1664.0,13.25,90.0,3,3,-1);
    train=AddStaticVehicle(538,2244.31,-1559.95,18.17,0.0,1,1);
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
public OnPlayerSpawn(playerid) {
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/low",true)) SetPlayerGravity(playerid,0.004);
    else if (!strcmp(cmdtext,"/normal",true)) SetPlayerGravity(playerid,0.008);
    else if (!strcmp(cmdtext,"/fractional",true)) {
        SetPlayerHealth(playerid,0.75);
        SetPlayerArmour(playerid,125.5);
    }
    else if (!strcmp(cmdtext,"/resethealth",true)) {
        SetPlayerHealth(playerid,100.0);
        SetPlayerArmour(playerid,0.0);
    }
    else if (!strcmp(cmdtext,"/fractionalcar",true)) SetVehicleHealth(car,999.75);
    else if (!strcmp(cmdtext,"/launch",true)) SetPlayerVelocity(playerid,0.15,0.0,0.20);
    else if (!strcmp(cmdtext,"/bounds",true)) SetPlayerWorldBounds(playerid,2496.0,2488.0,-1658.0,-1670.0);
    else if (!strcmp(cmdtext,"/clear",true)) ClearPlayerWorldBounds(playerid);
    else if (!strcmp(cmdtext,"/boom",true)) {
        new Float:x,Float:y,Float:z;
        GetPlayerPos(playerid,x,y,z);
        CreateExplosionForPlayer(playerid,x,y+4.0,z,0,6.0);
    }
    else if (!strcmp(cmdtext,"/car",true)) PutPlayerInVehicle(playerid,car,0);
    else if (!strcmp(cmdtext,"/exitcar",true)) RemovePlayerFromVehicle(playerid);
    else if (!strcmp(cmdtext,"/freeze",true)) TogglePlayerControllable(playerid,false);
    else if (!strcmp(cmdtext,"/unfreeze",true)) TogglePlayerControllable(playerid,true);
    else if (!strcmp(cmdtext,"/floor",true)) SetPlayerPosFindZ(playerid,2495.0,-1663.5,55.0);
    else if (!strcmp(cmdtext,"/moveveh",true)) SetVehiclePos(car,2493.0,-1664.0,13.25);
    else if (!strcmp(cmdtext,"/turnveh",true)) SetVehicleZAngle(car,180.0);
    else if (!strcmp(cmdtext,"/markveh",true)) SetVehicleParamsForPlayer(car,playerid,1,1);
    else if (!strcmp(cmdtext,"/unlockveh",true)) SetVehicleParamsForPlayer(car,playerid,0,0);
    else if (!strcmp(cmdtext,"/boost",true)) SetVehicleVelocity(car,0.45,0.0,0.30);
    else if (!strcmp(cmdtext,"/spin",true)) SetVehicleAngularVelocity(car,0.0,0.0,0.08);
    else if (!strcmp(cmdtext,"/ghost",true)) DisableRemoteVehicleCollisions(playerid,true);
    else if (!strcmp(cmdtext,"/solid",true)) DisableRemoteVehicleCollisions(playerid,false);
    else if (!strcmp(cmdtext,"/bonus",true)) EnableStuntBonusForPlayer(playerid,true);
    else if (!strcmp(cmdtext,"/nobonus",true)) EnableStuntBonusForPlayer(playerid,false);
    else if (!strcmp(cmdtext,"/station",true)) {
        if (IsPlayerInAnyVehicle(playerid)) RemovePlayerFromVehicle(playerid);
        SetPlayerPos(playerid,2249.0,-1559.95,20.0);
    }
    else if (!strcmp(cmdtext,"/train",true)) PutPlayerInVehicle(playerid,train,0);
    else if (!strcmp(cmdtext,"/railmove",true)) SetVehiclePos(train,2211.0,-1634.89,16.0);
    else if (!strcmp(cmdtext,"/reset",true)) {
        if (IsPlayerInAnyVehicle(playerid)) RemovePlayerFromVehicle(playerid);
        SetPlayerGravity(playerid,0.008);
        ClearPlayerWorldBounds(playerid);
        DisableRemoteVehicleCollisions(playerid,false);
        EnableStuntBonusForPlayer(playerid,false);
        SetPlayerHealth(playerid,100.0);
        SetPlayerPos(playerid,2495.0,-1663.5,13.25);
        SetVehicleToRespawn(car);
    }
    else return 0;
    return 1;
}
