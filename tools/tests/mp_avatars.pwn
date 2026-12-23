#include <open.mp>
new PlayerText3D:tag[MAX_PLAYERS];
new sultan;
const TestRows = 20;
const LabelCount = 160;
new PlayerText3D:labelPool[MAX_PLAYERS][LabelCount];
new bool:labelsActive[MAX_PLAYERS];
new TestActions[][][] = {
    {"Dance", "/dance"},
    {"Wave", "/wave"},
    {"Hands up", "/hands"},
    {"Phone", "/phone"},
    {"Hang up", "/hangup"},
    {"Drink beer", "/beer"},
    {"Drink wine", "/wine"},
    {"Drink Sprunk", "/sprunk"},
    {"Smoke", "/smoke"},
    {"Handcuffs", "/cuffs"},
    {"Carry", "/carry"},
    {"Jetpack", "/jetpack"},
    {"Clear action", "/clear"},
    {"Toggle label", "/hide"},
    {"Parachute", "/chute"},
    {"Rocket launcher", "/rpg"},
    {"Heat seeker", "/heat"},
    {"Flamethrower", "/flame"},
    {"Satchel + remote", "/charge"},
    {"Army", "/skin"},
    {"CJ", "/reset"},
    {"300  LSPD", "/skin 300"},
    {"301  SFPD", "/skin 301"},
    {"302  LVPD", "/skin 302"},
    {"303  LSPD bike", "/skin 303"},
    {"304  LSPD patrol", "/skin 304"},
    {"305  LVPD bike", "/skin 305"},
    {"306  Officer", "/skin 306"},
    {"307  Officer", "/skin 307"},
    {"308  Medic", "/skin 308"},
    {"309  Officer", "/skin 309"},
    {"310  Sheriff", "/skin 310"},
    {"311  Deputy", "/skin 311"},
    {"Sober up", "/sober"},
    {"Sit down", "/sit"},
    {"Urinate", "/urinate"},
    {"160 labels", "/labels"},
    {"Visual run", "/visualrun"},
    {"Locked run", "/lockedrun"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
main() {}
public OnGameModeInit() {
#if defined TEST_PLAYER_GAIT
    UsePlayerPedAnims();
#endif
    CreateTestMenu();
    AddPlayerClass(285,2495.0,-1663.5,13.25,0.0);
#if defined TEST_CLASS_CAMERA
    AddPlayerClass(287,2495.0,-1663.5,13.25,90.0);
#endif
    sultan=CreateVehicle(560,2499.0,-1659.0,13.2,90.0,3,1,30);
    new Text3D:label=Create3DTextLabel("Sultan",0xFFCC55FF,2499.0,-1659.0,14.9,55.0,0);
    Attach3DTextLabelToVehicle(label,sultan,0.0,0.0,1.7);
    Create3DTextLabel("Grove Street\n{88FFAA}Los Santos",0xFFFFFFFF,2491.0,-1659.0,15.0,35.0,0,true);
    return 1;
}
#if defined TEST_CLASS_CAMERA
public OnPlayerRequestClass(playerid, classid) {
    SetPlayerPos(playerid,2491.0,-1664.0,13.25);
    SetPlayerFacingAngle(playerid,90.0);
    SetPlayerCameraPos(playerid,2488.2,-1664.0,13.65);
    SetPlayerCameraLookAt(playerid,2491.0,-1664.0,13.0);
    return 1;
}
#endif
public OnPlayerDisconnect(playerid, reason) {
    labelsActive[playerid]=false;
    // Keep the same vehicle ID and label when resetting the empty demo.
    for (new i=0; i<MAX_PLAYERS; i++)
        if (i!=playerid && IsPlayerConnected(i)) return 1;
    SetVehicleToRespawn(sultan);
    return 1;
}
public OnPlayerSpawn(playerid) {
    TestMenuHint(playerid);
    tag[playerid]=CreatePlayer3DTextLabel(playerid,"Skin 285",0x88EEFFFF,0.0,0.0,1.45,50.0,playerid);
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/labels") || !strcmp(cmdtext,"/unlabels")) {
        if (labelsActive[playerid]) {
            for (new i=0; i<LabelCount; i++)
                DeletePlayer3DTextLabel(playerid,labelPool[playerid][i]);
            labelsActive[playerid]=false;
        } else if (!strcmp(cmdtext,"/labels")) {
            // Only the last label is in range at spawn.
            for (new i=0; i<LabelCount-1; i++)
                labelPool[playerid][i]=CreatePlayer3DTextLabel(playerid,"Far marker",0xFFFFFFFF,
                    2495.0+float(i),-1610.0,14.5,5.0);
            labelPool[playerid][LabelCount-1]=CreatePlayer3DTextLabel(playerid,"Label 160",
                0x66FF99FF,2497.0,-1659.0,16.5,30.0);
            labelsActive[playerid]=true;
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/sober")) {
        SetPlayerDrunkLevel(playerid,0);
        return 1;
    }
    if (!strcmp(cmdtext,"/skin") || !strcmp(cmdtext,"/reset") || !strcmp(cmdtext,"/skin ",false,6)) {
        new skin=!strcmp(cmdtext,"/skin") ? 287 : 0;
        if (strlen(cmdtext)>6) {
            skin=strval(cmdtext[6]);
            if (skin<300 || skin>311) return 0;
        }
        SetPlayerSkin(playerid,skin);
        UpdatePlayer3DTextLabelText(playerid,tag[playerid],0x88EEFFFF,"Skin %d",skin);
    } else if (!strcmp(cmdtext,"/wave"))
        ApplyAnimation(playerid,"ON_LOOKERS","wave_loop",4.1,true,false,false,false,0,SYNC_ALL);
    else if (!strcmp(cmdtext,"/visualrun"))
        ApplyAnimation(playerid,"PED","RUN_player",4.1,true,false,false,false,0,SYNC_ALL);
    else if (!strcmp(cmdtext,"/lockedrun"))
        ApplyAnimation(playerid,"PED","RUN_player",4.1,true,true,true,false,0,SYNC_ALL);
    else if (!strcmp(cmdtext,"/dance"))
        ApplyAnimation(playerid,"DANCING","dnce_M_a",4.1,true,false,false,false,0,SYNC_ALL);
    else if (!strcmp(cmdtext,"/hands")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_HANDSUP);
    else if (!strcmp(cmdtext,"/phone")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_USECELLPHONE);
    else if (!strcmp(cmdtext,"/hangup")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_STOPUSECELLPHONE);
    else if (!strcmp(cmdtext,"/sit")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_SITTING);
    else if (!strcmp(cmdtext,"/urinate")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_PISSING);
    else if (!strcmp(cmdtext,"/beer")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_DRINK_BEER);
    else if (!strcmp(cmdtext,"/wine")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_DRINK_WINE);
    else if (!strcmp(cmdtext,"/sprunk")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_DRINK_SPRUNK);
    else if (!strcmp(cmdtext,"/smoke")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_SMOKE_CIGGY);
    else if (!strcmp(cmdtext,"/cuffs")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_CUFFED);
    else if (!strcmp(cmdtext,"/carry")) SetPlayerSpecialAction(playerid,SPECIAL_ACTION_CARRY);
    else if (!strcmp(cmdtext,"/rpg") || !strcmp(cmdtext,"/heat") ||
             !strcmp(cmdtext,"/flame") || !strcmp(cmdtext,"/charge")) {
        if (TestActive(playerid)) TestClose(playerid);
        SetPlayerSpecialAction(playerid,SPECIAL_ACTION_NONE);
        ClearAnimations(playerid,SYNC_ALL);
        new WEAPON:w = !strcmp(cmdtext,"/rpg") ? WEAPON_ROCKETLAUNCHER :
            !strcmp(cmdtext,"/heat") ? WEAPON_HEATSEEKER :
            !strcmp(cmdtext,"/flame") ? WEAPON_FLAMETHROWER : WEAPON_SATCHEL;
        if (w==WEAPON_SATCHEL) {
            GivePlayerWeapon(playerid,WEAPON_BOMB,1);
            SendClientMessage(playerid,-1,"Throw a charge, switch to the detonator and fire.");
        }
        GivePlayerWeapon(playerid,w,w==WEAPON_FLAMETHROWER ? 500 : 10);
        SetPlayerArmedWeapon(playerid,w);
    }
    else if (!strcmp(cmdtext,"/chute")) {
        if (TestActive(playerid)) TestClose(playerid);
        SetPlayerSpecialAction(playerid,SPECIAL_ACTION_NONE);
        ClearAnimations(playerid,SYNC_ALL);
        GivePlayerWeapon(playerid,WEAPON_PARACHUTE,1);
        SetPlayerArmedWeapon(playerid,WEAPON_PARACHUTE);
        SetPlayerPos(playerid,2495.0,-1663.5,110.0);
        SetPlayerFacingAngle(playerid,0.0);
        SendClientMessage(playerid,-1,"In freefall press Jump or Fire to open. Steer left/right, pull back to brake.");
    }
    else if (!strcmp(cmdtext,"/jetpack")) {
        if (TestActive(playerid)) TestClose(playerid);
        SetPlayerSpecialAction(playerid,SPECIAL_ACTION_USEJETPACK);
        SendClientMessage(playerid,-1,"Jump to rise, sprint to descend, interact to drop.");
    }
    else if (!strcmp(cmdtext,"/clear")) {
        SetPlayerSpecialAction(playerid,SPECIAL_ACTION_NONE);
        ClearAnimations(playerid,SYNC_ALL);
    } else if (!strcmp(cmdtext,"/hide")) {
        if (IsValidPlayer3DTextLabel(playerid,tag[playerid]))
            DeletePlayer3DTextLabel(playerid,tag[playerid]);
        else {
            new text[24];
            format(text,sizeof text,"Skin %d",GetPlayerSkin(playerid));
            tag[playerid]=CreatePlayer3DTextLabel(playerid,text,0x88EEFFFF,0.0,0.0,1.45,50.0,playerid);
        }
    }
    else return 0;
    if (!strcmp(cmdtext,"/beer") || !strcmp(cmdtext,"/wine") ||
        !strcmp(cmdtext,"/sprunk") || !strcmp(cmdtext,"/smoke"))
        SendClientMessage(playerid,0x74E8C4FF,"Close menu - Fire to use / Enter vehicle key to drop");
    return 1;
}

public OnPlayerUpdate(playerid) {
    static bool:ascending[MAX_PLAYERS];
    static lastAnim[MAX_PLAYERS];
    new Float:x,Float:y,Float:z;
    GetPlayerVelocity(playerid,x,y,z);
    new anim=GetPlayerAnimationIndex(playerid);
    if (anim!=lastAnim[playerid] && anim>=958 && anim<=979)
        printf("Parachute %d animation %d vertical %f",playerid,anim,z);
    lastAnim[playerid]=anim;
    new bool:rise=GetPlayerSpecialAction(playerid)==SPECIAL_ACTION_USEJETPACK && z>0.05;
    if (rise && !ascending[playerid]) printf("Jetpack ascent %d velocity %f",playerid,z);
    ascending[playerid]=rise;
    return 1;
}
