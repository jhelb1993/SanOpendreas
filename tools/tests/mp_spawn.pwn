#include <open.mp>

// Run as a main script. Deny both a class and a normal spawn before
// allowing the server to choose the final skin and position.
main() {}

public OnGameModeInit() {
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    AddPlayerClass(7,2495.0,-1663.5,13.25,0.0);
    return 1;
}

public OnPlayerRequestClass(playerid,classid) {
    if (classid==1) return 1;
    SetPlayerCameraPos(playerid,2488.0,-1664.0,21.0);
    SetPlayerCameraLookAt(playerid,2495.0,-1664.0,13.25);
    ShowPlayerDialog(playerid,90,DIALOG_STYLE_MSGBOX,"Reserved class",
        "This class is unavailable. Confirm and select the next class with Right.","OK","");
    return 0;
}

public OnPlayerRequestSpawn(playerid) {
    ShowPlayerDialog(playerid,91,DIALOG_STYLE_MSGBOX,"Spawn approval",
        "This server chooses your spawn. Continue to the spectator camera.","Continue","Back");
    return 0;
}

stock SpawnTest(playerid) {
    TogglePlayerSpectating(playerid,true);
    SetPlayerCameraPos(playerid,2500.0,-1671.0,20.0);
    SetPlayerCameraLookAt(playerid,2497.0,-1663.5,13.25);
    ShowPlayerDialog(playerid,92,DIALOG_STYLE_MSGBOX,"Server-controlled spawn",
        "Choose a spectator release or an explicit server spawn.","Release","Force spawn");
}

public OnDialogResponse(playerid,dialogid,response,listitem,inputtext[]) {
    if (dialogid==91 && response) SpawnTest(playerid);
    if (dialogid==92) {
        SetSpawnInfo(playerid,NO_TEAM,23,2497.0,-1663.5,13.25,90.0,WEAPON_COLT45,24,WEAPON_FIST,0,WEAPON_FIST,0);
        TogglePlayerSpectating(playerid,false);
        if (!response) SpawnPlayer(playerid);
    }
    return 1;
}

public OnPlayerSpawn(playerid) {
    printf("SPAWN CONFIRMED %d",GetPlayerSkin(playerid));
    return 1;
}

public OnPlayerCommandText(playerid,cmdtext[]) {
    if (strcmp(cmdtext,"/tests",true)) return 0;
    SpawnTest(playerid);
    return 1;
}
