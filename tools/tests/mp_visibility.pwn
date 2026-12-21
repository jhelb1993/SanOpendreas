#include <open.mp>
// The local open.mp server exports only the short SA:MP native name.
native bool:CameraPassThrough(playerid,objectid) = SetPlayerObjectNoCameraCol;
const TestRows = 22;
new TestActions[][][] = {
    {"Hide names", "/hide"}, {"Show names", "/show"},
    {"Hide markers", "/off"}, {"Show markers", "/on"},
    {"Moving camera", "/track"}, {"Reset camera", "/reset"},
    {"Look at actor", "/actor"}, {"Look at car", "/car"},
    {"Look at crate", "/crate"}, {"Look at player", "/peer"},
    {"Read targets", "/read"},
    {"Arm pistol", "/pistol"}, {"Weapon targets", "/weaponids"},
    {"3D pickups", "/models"},
    {"TextDraw demo", "/letters"}, {"Sign text", "/sign"},
    {"Fighting style", "/fightstyle"},
    {"Object surfing", "/platform"},
    {"Streaming test", "/streamtest"},
    {"Sultan tuning", "/tune"},
    {"Change team", "/teamtest"}, {"Vehicle death", "/wrecktest"},
    {"Contact test", "/contact"},
    {"Clear", "/clear"},
    {"Stars and clock", "/stars"},
    {"Widescreen", "/wide"},
    {"Reset HUD", "/resethud"},
    {"Scoreboard", "/scoretest"},
    {"Select object", "/pick"}, {"Edit crate", "/edit"},
    {"Personal crate", "/localedit"}, {"Edit headwear", "/hat"},
    {"Cancel in 2s", "/timeout"},
    {"Play radio", "/radio"}, {"3D radio", "/radio3d"},
    {"Stop radio", "/radiooff"},
    {"Stunt bike", "/stuntbike"}, {"Bonus off", "/bonusoff"},
    {"Camera crate", "/camcrate"},
    {"Knife attacker", "/blade"}, {"Knife target", "/victim"}, {"Audio tests  >", "/sounds"}, {"Close", "/"}
};
#define TEST_AUDIO_MENU
#define TEST_LEGACY_MENU
#include "mp_test_menu.inc"
#define VISIBILITY_MENU
#include "mp_pickups.pwn"
new camera[MAX_PLAYERS],crate,personal[MAX_PLAYERS];
new bike[MAX_PLAYERS],blocker[MAX_PLAYERS];
new Text:letters[5], bool:showing[MAX_PLAYERS], signId[MAX_PLAYERS];
new platform[MAX_PLAYERS], rideTimer[MAX_PLAYERS];
stock RemovePlatform(playerid) {
    if (rideTimer[playerid]) KillTimer(rideTimer[playerid]);
    if (platform[playerid]) DestroyObject(platform[playerid]);
    rideTimer[playerid]=platform[playerid]=0;
}
forward RidePlatform(playerid);
public RidePlatform(playerid) {
    rideTimer[playerid]=0;
    if (!platform[playerid]) return 0;
    MoveObject(platform[playerid],2491.0,-1657.0,16.0,1.6,0.0,0.0,90.0);
    return 1;
}
new wreck[MAX_PLAYERS],wreckStage[MAX_PLAYERS];
public OnVehicleDeath(vehicleid,killerid) {
    for (new i=0;i<MAX_PLAYERS;i++) if (wreck[i]==vehicleid) {
        printf("Vehicle death test vehicle=%d reporter=%d stage=%d",vehicleid,killerid,wreckStage[i]);
        SendClientMessage(i,-1,"OnVehicleDeath received. Click Vehicle death again to clear.");
        break;
    }
    return 1;
}
new tuned[MAX_PLAYERS], tuneStage[MAX_PLAYERS];
new const kit[]={1026,1028,1073,1138,1141,1169,1010,1087};
stock ClearTuning(playerid) {
    if (tuned[playerid] && IsValidVehicle(tuned[playerid])) DestroyVehicle(tuned[playerid]);
    tuned[playerid]=tuneStage[playerid]=0;
}
new streamOwner=INVALID_PLAYER_ID,streamCars[63],streamCrates[36],streamActors[24];
stock RemoveStreamTest() {
    for (new i=0;i<sizeof streamActors;i++) if (IsValidActor(streamActors[i])) DestroyActor(streamActors[i]);
    for (new i=0;i<sizeof streamCars;i++) if (streamCars[i]!=INVALID_VEHICLE_ID) DestroyVehicle(streamCars[i]);
    for (new i=0;i<sizeof streamCrates;i++) if (streamCrates[i]!=INVALID_OBJECT_ID) DestroyObject(streamCrates[i]);
    streamOwner=INVALID_PLAYER_ID;
}
new Menu:shopMenu,Menu:confirmMenu;
public OnPlayerSelectedMenuRow(playerid,row) {
    new Menu:current=GetPlayerMenu(playerid);
    printf("Legacy menu %d selected row %d",_:current,row);
    HideMenuForPlayer(current,playerid);
    if (current==shopMenu && row==2) ShowMenuForPlayer(confirmMenu,playerid);
    else if (current==confirmMenu && row==0) ShowMenuForPlayer(shopMenu,playerid);
    else SendClientMessage(playerid,0x74E8C4FF,"Menu selection received.");
    return 1;
}
public OnPlayerExitedMenu(playerid) {
    printf("Legacy menu exit %d",playerid);
    SendClientMessage(playerid,0x74E8C4FF,"Menu exit received.");
    return 1;
}
main() {}
public OnGameModeInit() {
    CreateTestMenu();
    shopMenu=CreateMenu("Garage",2,160.0,112.0,200.0,120.0);
    SetMenuColumnHeader(shopMenu,0,"Service");
    SetMenuColumnHeader(shopMenu,1,"Status");
    AddMenuItem(shopMenu,0,"Repair");
    AddMenuItem(shopMenu,1,"Available");
    AddMenuItem(shopMenu,0,"Nitro");
    AddMenuItem(shopMenu,1,"Locked");
    DisableMenuRow(shopMenu,1);
    AddMenuItem(shopMenu,0,"More options");
    AddMenuItem(shopMenu,1,">");
    confirmMenu=CreateMenu("Options",1,220.0,112.0,200.0);
    AddMenuItem(confirmMenu,0,"Back to garage");
    AddMenuItem(confirmMenu,0,"Finish test");
    for (new i=0;i<4;i++) {
        new Text:b=TextDrawCreate(224.0,125.0+i*40.0,"~g~Grove ~w~Street");
        letters[i]=b;
        TextDrawFont(b,TEXT_DRAW_FONT:i);
        TextDrawLetterSize(b,0.48,1.5);
        TextDrawSetProportional(b,true);
        TextDrawSetOutline(b,i%2);
        TextDrawSetShadow(b,2*(1-i%2));
        TextDrawTextSize(b,422.0,30.0);
    }
    letters[4]=TextDrawCreate(408.0,125.0,"_");
    TextDrawFont(letters[4],TEXT_DRAW_FONT_MODEL_PREVIEW);
    TextDrawTextSize(letters[4],108.0,140.0);
    TextDrawBackgroundColour(letters[4],0x102434EE);
    TextDrawSetPreviewModel(letters[4],0);
    printf("Editor and visibility menu loaded (%d buttons)",sizeof TestActions);
    ShowNameTags(true);
    ShowPlayerMarkers(PLAYER_MARKERS_MODE_GLOBAL);
    SetNameTagDrawDistance(42.0);
    #if defined TEST_TEAM_FF
        #if TEST_TEAM_FF
            EnableVehicleFriendlyFire();
        #endif
        AddPlayerClassEx(0,0,2495.0,-1663.5,13.25,0.0,WEAPON_COLT45,100,WEAPON_KNIFE,1,WEAPON_GRENADE,3);
    #else
        AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_COLT45,100,WEAPON_KNIFE,1,WEAPON_GRENADE,3);
    #endif
    CreateActor(285,2492.0,-1659.0,13.35,180.0);
    CreateVehicle(411,2499.0,-1659.0,13.45,90.0,1,1,-1);
    crate=CreateObject(1271,2497.0,-1661.0,13.5,0.0,0.0,0.0);
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
public OnPlayerSpawn(playerid) {
    ClearItems(playerid);
    SetPlayerColor(playerid,0x28FF80FF);
    EnablePlayerCameraTarget(playerid,true);
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerDisconnect(playerid,reason) {
    if (wreck[playerid]) DestroyVehicle(wreck[playerid]);
    wreck[playerid]=0;
    ClearTuning(playerid);
    if (streamOwner==playerid) RemoveStreamTest();
    RemovePlatform(playerid);
    showing[playerid]=false;
    signId[playerid]=0;
    if (camera[playerid]) DestroyObject(camera[playerid]);
    camera[playerid]=0;
    if (bike[playerid]) DestroyVehicle(bike[playerid]);
    bike[playerid]=blocker[playerid]=0;
    return 1;
}
public OnDialogResponse(playerid,dialogid,response,listitem,inputtext[]) {
    if (dialogid==815) {
        static const cues[]={1062,1068,1076,1097,1142,1181,1183,1185,1187,0,1031,1150,1159,1163};
        if (response && listitem>=sizeof cues+2 && listitem<=sizeof cues+7) {
            new Float:x,Float:y,Float:z;
            GetPlayerPos(playerid,x,y,z);
            switch (listitem-sizeof cues) {
                case 2: PlayerPlaySound(playerid,1164);
                case 3: PlayerPlaySound(playerid,1079,x+3.0,y,z);
                case 4: PlayerPlaySound(playerid,1079,x+30.0,y,z);
                case 5: PlayerPlaySound(playerid,1081,x,y+4.0,z);
                case 6: PlayerPlaySound(playerid,1082,x,y+4.0,z);
                case 7: PlayerPlaySound(playerid,1176);
            }
            return 1;
        }
        if (response && listitem>=sizeof cues+8 && listitem<=sizeof cues+11) {
            switch (listitem-sizeof cues) {
                case 8: PlayAudioStreamForPlayer(playerid,"http://127.0.0.1:17932/redirect");
                case 9: PlayAudioStreamForPlayer(playerid,"http://127.0.0.1:17932/list.pls");
                case 10: PlayAudioStreamForPlayer(playerid,"http://127.0.0.1:17932/radio.aac");
                case 11: PlayAudioStreamForPlayer(playerid,"http://127.0.0.1:17932/master.m3u8");
            }
            return 1;
        }
        if (response && listitem==sizeof cues+1) {
            PlayAudioStreamForPlayer(playerid,"http://127.0.0.1:17932/radio.ogg");
            return 1;
        }
        if (response && listitem==sizeof cues) {
            PlayAudioStreamForPlayer(playerid,"http://127.0.0.1:17932/radio.wav");
            return 1;
        }
        if (!response || listitem<0 || listitem>=sizeof cues) return 1;
        if (cues[listitem]) PlayerPlaySound(playerid,cues[listitem]);
        else for (new i=0;i<9;i++) PlayerPlaySound(playerid,cues[i]+1);
        return 1;
    }
    if (dialogid!=814) return 0;
    static const FIGHT_STYLE:styles[]={FIGHT_STYLE_NORMAL,FIGHT_STYLE_BOXING,FIGHT_STYLE_KUNGFU,
        FIGHT_STYLE_KNEEHEAD,FIGHT_STYLE_GRABKICK,FIGHT_STYLE_ELBOW};
    if (response && listitem>=0 && listitem<sizeof styles) {
        SetPlayerArmedWeapon(playerid,WEAPON_FIST);
        SetPlayerFightingStyle(playerid,styles[listitem]);
        SendClientMessage(playerid,-1,"Style applied. Hold attack to perform a combo.");
    }
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (!strcmp(cmdtext,"/blade") || !strcmp(cmdtext,"/victim")) {
        if (TestActive(playerid)) TestClose(playerid);
        new bool:attacker=!strcmp(cmdtext,"/blade");
        SetPlayerTeam(playerid,0);
        SetPlayerPos(playerid,2495.0,attacker ? -1663.5 : -1662.4,13.25);
        SetPlayerFacingAngle(playerid,0.0);
        SetCameraBehindPlayer(playerid);
        SetPlayerHealth(playerid,100.0);
        SetPlayerArmour(playerid,50.0);
        if (attacker) {
            GivePlayerWeapon(playerid,WEAPON_KNIFE,1);
            SetPlayerArmedWeapon(playerid,WEAPON_KNIFE);
            SendClientMessage(playerid,-1,"Aim and attack behind the target. Both players are on team 0.");
        } else SendClientMessage(playerid,-1,"Stand still facing north. Have another player choose Knife attacker.");
        return 1;
    }
    // Only the automated MarkerPeer understands this fixture signal.
    if (!strcmp(cmdtext,"/pausepeer") && playerid==0 && IsPlayerConnected(1))
        return SendClientMessage(1,-1,"Pause sync");
    if (!strcmp(cmdtext,"/teamtest")) {
        if (TestActive(playerid)) TestClose(playerid);
        new team=GetPlayerTeam(playerid);
        team=team==0 ? 1 : team==1 ? NO_TEAM : 0;
        SetPlayerTeam(playerid,team);
        SetPlayerColor(playerid,team==0 ? 0x28AAFFFF : team==1 ? 0xFF6040FF : 0x28FF80FF);
        SendClientMessage(playerid,-1,team==0 ? "Team 0 (blue)" : team==1 ? "Team 1 (red)" : "No team (255)");
        return 1;
    }
    if (!strcmp(cmdtext,"/wrecktest")) {
        if (TestActive(playerid)) TestClose(playerid);
        if (wreck[playerid] && wreckStage[playerid]==1) {
            new car=wreck[playerid];
            RepairVehicle(car);
            PutPlayerInVehicle(playerid,car,0);
            wreckStage[playerid]=2;
            SendClientMessage(playerid,-1,"Repaired. Select Vehicle death to exit and start a second fire.");
        } else if (wreck[playerid] && wreckStage[playerid]==2) {
            RemovePlayerFromVehicle(playerid);
            SetPlayerPos(playerid,2495.0,-1663.5,13.25);
            SetVehicleHealth(wreck[playerid],125.0);
            wreckStage[playerid]=3;
            SendClientMessage(playerid,-1,"Last driver test. Wait for the server confirmation.");
        } else if (wreck[playerid]) {
            DestroyVehicle(wreck[playerid]);
            wreck[playerid]=0;
            wreckStage[playerid]=0;
        } else {
            new car=CreateVehicle(400,2490.0,-1657.0,13.45,90.0,3,3,-1);
            if (car==INVALID_VEHICLE_ID) return SendClientMessage(playerid,-1,"Vehicle pool full.");
            wreck[playerid]=car;
            wreckStage[playerid]=1;
            SetVehicleHealth(car,125.0);
            SendClientMessage(playerid,-1,"Observe the explosion. Select Vehicle death again within 15s for repair and entry.");
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/tune")) {
        if (TestActive(playerid)) TestClose(playerid);
        new car=tuned[playerid];
        if (!car || !IsValidVehicle(car)) {
            car=CreateVehicle(560,2492.0,-1663.5,13.55,0.0,1,1,-1);
            if (car==INVALID_VEHICLE_ID) return SendClientMessage(playerid,-1,"Vehicle pool full.");
            tuned[playerid]=car;
            tuneStage[playerid]=1;
            for (new i=0;i<sizeof kit;i++) AddVehicleComponent(car,kit[i]);
            ChangeVehiclePaintjob(car,0);
            SendClientMessage(playerid,-1,"Sultan ready. Accelerate + fire for nitro, horn for hydraulics. Click again for a new paintjob.");
        } else if (tuneStage[playerid]==1) {
            ChangeVehicleColours(car,3,6);
            ChangeVehiclePaintjob(car,1);
            tuneStage[playerid]=2;
            SendClientMessage(playerid,-1,"Paintjob changed. Click again to remove the kit.");
        } else if (tuneStage[playerid]==2) {
            for (new i=0;i<sizeof kit;i++) RemoveVehicleComponent(car,kit[i]);
            ChangeVehiclePaintjob(car,3);
            ChangeVehicleColours(car,1,1);
            tuneStage[playerid]=3;
            SendClientMessage(playerid,-1,"Stock Sultan. Click again to remove it.");
        } else ClearTuning(playerid);
        return 1;
    }
    if (!strcmp(cmdtext,"/streamtest")) {
        if (TestActive(playerid)) TestClose(playerid);
        if (streamOwner==playerid) RemoveStreamTest();
        else if (streamOwner!=INVALID_PLAYER_ID) SendClientMessage(playerid,-1,"Another player is running the streaming test.");
        else {
            streamOwner=playerid;
            for (new i=0;i<sizeof streamActors;i++)
                streamActors[i]=CreateActor(100+i,2486.0+float(i%12)*1.5,-1665.0-float(i/12)*1.4,13.25,0.0);
            for (new i=0;i<sizeof streamCars;i++)
                streamCars[i]=CreateVehicle(i%2 ? 411 : 560,2473.0+float(i%7)*6.0,-1662.0-float(i/7)*6.0,13.55,90.0,i+1,i+2,-1);
            for (new i=0;i<sizeof streamCrates;i++)
                streamCrates[i]=CreateObject(1271,2470.0+float(i)*1.2,-1672.0,13.0,0.0,0.0,0.0);
            SendClientMessage(playerid,-1,"24 actors, 63 vehicles and 36 crates added. Select Streaming test again to remove them.");
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/platform")) {
        if (TestActive(playerid)) TestClose(playerid);
        if (platform[playerid]) RemovePlatform(playerid);
        else {
            platform[playerid]=CreateObject(1271,2491.0,-1664.0,14.5,0.0,0.0,0.0);
            if (platform[playerid]==INVALID_OBJECT_ID) {
                platform[playerid]=0;
                return 1;
            }
            SetPlayerPos(playerid,2491.2,-1664.0,16.4);
            rideTimer[playerid]=SetTimerEx("RidePlatform",1200,false,"i",playerid);
            SendClientMessage(playerid,-1,"Ride the rotating crate. Jump off or select Object surfing again to remove it.");
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/fightstyle")) {
        if (TestActive(playerid)) TestClose(playerid);
        ShowPlayerDialog(playerid,814,DIALOG_STYLE_LIST,"Fighting style","Normal\nBoxing\nKung Fu\nKneehead\nGrabkick\nElbow","Apply","Back");
        return 1;
    }
    if (TestMenu(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/menus")) {
        if (TestActive(playerid)) TestClose(playerid);
        ShowMenuForPlayer(shopMenu,playerid);
        return 1;
    }
    if (!strcmp(cmdtext,"/sounds")) {
        if (TestActive(playerid)) TestClose(playerid);
        ShowPlayerDialog(playerid,815,DIALOG_STYLE_LIST,"Mission audio","Go Go\nDuality\nBee\nAward\nOff-track betting\nTempest\nDriving award\nBike award\nPilot award\nStop music\nTarget shatter\nPickup\nExplosion\nFall\nPCM WAV stream\nOgg Vorbis stream\nStereo air horn\nFreezer door (3 m)\nFreezer door (30 m)\nStart conveyor\nStop conveyor\nTempest warp\nRedirect to M3U\nPLS playlist\nAAC stream\nHLS stream","Select","Back");
        return 1;
    }
    if (!strcmp(cmdtext,"/letters")) {
        if (TestActive(playerid)) TestClose(playerid);
        showing[playerid]=!showing[playerid];
        for (new i=0;i<sizeof letters;i++) {
            if (showing[playerid]) TextDrawShowForPlayer(playerid,letters[i]);
            else TextDrawHideForPlayer(playerid,letters[i]);
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/sign")) {
        if (TestActive(playerid)) TestClose(playerid);
        if (signId[playerid]) {
            DestroyPlayerObject(playerid,signId[playerid]);
            signId[playerid]=0;
        } else {
            new id=CreatePlayerObject(playerid,1224,2493.4,-1660.0,13.5,0.0,0.0,0.0);
            signId[playerid]=id;
            SetPlayerObjectMaterialText(playerid,id,"~g~GROVE~n~~w~STREET",0,OBJECT_MATERIAL_SIZE_256x128,"Pricedown",48,true,0xFFFFFFFF,0xFF005533,OBJECT_MATERIAL_TEXT_ALIGN_CENTER);
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/stuntbike") || !strcmp(cmdtext,"/bonusoff")) {
        if (TestActive(playerid)) TestClose(playerid);
        new bool:enable=!strcmp(cmdtext,"/stuntbike");
        EnableStuntBonusForPlayer(playerid,enable);
        if (enable) {
            if (!bike[playerid]) bike[playerid]=CreateVehicle(522,2494.0,-1667.0,13.5,90.0,1,1,-1);
            PutPlayerInVehicle(playerid,bike[playerid],0);
            SendClientMessage(playerid,-1,"Bonuses ON. Accelerate + lean back for wheelie, brake + lean forward for stoppie.");
        } else SendClientMessage(playerid,-1,"Stunt bonuses OFF.");
        return 1;
    }
    if (!strcmp(cmdtext,"/camcrate")) {
        if (TestActive(playerid)) TestClose(playerid);
        new bool:pass=blocker[playerid] && !IsPlayerObjectNoCameraCol(playerid,blocker[playerid]);
        if (blocker[playerid]) DestroyPlayerObject(playerid,blocker[playerid]);
        blocker[playerid]=CreatePlayerObject(playerid,1271,2495.0,-1665.5,14.1,0.0,0.0,0.0);
        if (pass) CameraPassThrough(playerid,blocker[playerid]);
        SendClientMessage(playerid,-1,pass ? "Camera passes through the crate." : "Crate blocks camera. Select again to toggle.");
        return 1;
    }
    if (!strcmp(cmdtext,"/radio") || !strcmp(cmdtext,"/radio3d") || !strcmp(cmdtext,"/radiooff")) {
        if (TestActive(playerid)) TestClose(playerid);
        if (!strcmp(cmdtext,"/radiooff")) StopAudioStreamForPlayer(playerid);
        else {
            new bool:spatial=!strcmp(cmdtext,"/radio3d");
            PlayAudioStreamForPlayer(playerid,"http://127.0.0.1:17932/radio.mp3",2499.0,-1659.0,14.0,22.0,spatial);
            if (spatial) SendClientMessage(playerid,-1,"Radio at the Infernus. Walk away to hear the fade.");
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/models")) {
        SetPlayerHealth(playerid,50.0);
        SetPlayerArmour(playerid,0.0);
    }
    if (!strcmp(cmdtext,"/pick") || !strcmp(cmdtext,"/edit") || !strcmp(cmdtext,"/localedit") ||
        !strcmp(cmdtext,"/hat") || !strcmp(cmdtext,"/timeout")) {
        if (TestActive(playerid)) TestClose(playerid);
        if (!strcmp(cmdtext,"/pick")) SelectObject(playerid);
        else if (!strcmp(cmdtext,"/localedit")) {
            if (!IsValidPlayerObject(playerid,personal[playerid]))
                personal[playerid]=CreatePlayerObject(playerid,1271,2493.5,-1661.0,13.5,0.0,0.0,0.0);
            EditPlayerObject(playerid,personal[playerid]);
        } else if (!strcmp(cmdtext,"/hat")) {
            if (!IsPlayerAttachedObjectSlotUsed(playerid,0)) SetPlayerAttachedObject(playerid,0,1238,2,0.3,0.0,0.0,0.0,90.0,0.0);
            EditAttachedObject(playerid,0);
        } else {
            EditObject(playerid,crate);
            if (!strcmp(cmdtext,"/timeout")) SetTimerEx("StopTestEdit",2000,false,"i",playerid);
        }
        return 1;
    }
    if (PickupCommand(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/track",true)) {
        if (camera[playerid]) DestroyObject(camera[playerid]);
        camera[playerid]=CreateObject(19300,2490.0,-1668.0,17.0,0.0,0.0,0.0);
        AttachCameraToObject(playerid,camera[playerid]);
        SetPlayerCameraLookAt(playerid,2495.0,-1663.5,14.0,CAMERA_CUT);
        MoveObject(camera[playerid],2500.0,-1668.0,17.0,2.0);
    } else if (!strcmp(cmdtext,"/reset",true)) {
        EnablePlayerCameraTarget(playerid,true);
        SetCameraBehindPlayer(playerid);
        if (camera[playerid]) DestroyObject(camera[playerid]);
        camera[playerid]=0;
    } else if (!strcmp(cmdtext,"/pistol",true)) {
        GivePlayerWeapon(playerid,WEAPON_COLT45,20);
        SetPlayerArmedWeapon(playerid,WEAPON_COLT45);
        EnablePlayerCameraTarget(playerid,false);
    } else if (!strcmp(cmdtext,"/weaponids",true)) {
        new msg[96];
        format(msg,sizeof msg,"Weapon player %d actor %d",GetPlayerTargetPlayer(playerid),GetPlayerTargetActor(playerid));
        SendClientMessage(playerid,-1,msg);
    } else if (!strcmp(cmdtext,"/read",true)) {
        new msg[128];
        format(msg,sizeof msg,"Camera object %d vehicle %d player %d actor %d",GetPlayerCameraTargetObject(playerid),
            GetPlayerCameraTargetVehicle(playerid),GetPlayerCameraTargetPlayer(playerid),GetPlayerCameraTargetActor(playerid));
        print(msg);
        SendClientMessage(playerid,-1,msg);
    } else if (!strcmp(cmdtext,"/actor",true) || !strcmp(cmdtext,"/car",true) ||
               !strcmp(cmdtext,"/crate",true) || !strcmp(cmdtext,"/peer",true)) {
        new Float:x=2495.0,Float:y=-1659.0,Float:z=13.5;
        if (!strcmp(cmdtext,"/actor",true)) x=2492.0;
        else if (!strcmp(cmdtext,"/car",true)) x=2499.0;
        else if (!strcmp(cmdtext,"/crate",true)) { x=2497.0; y=-1661.0; }
        else {
            new other=INVALID_PLAYER_ID;
            for (new i=0;i<MAX_PLAYERS;i++) if (i!=playerid && IsPlayerConnected(i)) {
                other=i;
                break;
            }
            if (other==INVALID_PLAYER_ID) return SendClientMessage(playerid,-1,"Join with a second player first.");
            GetPlayerPos(other,x,y,z);
        }
        SetPlayerCameraPos(playerid,x,-1666.0,z+1.0);
        SetPlayerCameraLookAt(playerid,x,y,z,CAMERA_CUT);
    } else {
        new count=0;
        for (new i=0;i<MAX_PLAYERS;i++) if (i!=playerid && IsPlayerConnected(i)) {
            count++;
            if (!strcmp(cmdtext,"/hide",true)) ShowPlayerNameTagForPlayer(playerid,i,false);
            else if (!strcmp(cmdtext,"/show",true)) ShowPlayerNameTagForPlayer(playerid,i,true);
            else if (!strcmp(cmdtext,"/off",true)) SetPlayerMarkerForPlayer(playerid,i,0x28FF8000);
            else if (!strcmp(cmdtext,"/on",true)) SetPlayerMarkerForPlayer(playerid,i,0x28FF80FF);
            else return 0;
        }
        if (!count) SendClientMessage(playerid,-1,"Join with a second player first.");
    }
    return 1;
}
public OnPlayerSelectObject(playerid,SELECT_OBJECT:type,objectid,modelid,Float:fX,Float:fY,Float:fZ) {
    printf("Selected %d %d model %d at %.2f %.2f %.2f",_:type,objectid,modelid,fX,fY,fZ);
    if (type==SELECT_OBJECT_PLAYER_OBJECT) EditPlayerObject(playerid,objectid);
    else EditObject(playerid,objectid);
    return 1;
}
public OnPlayerEditObject(playerid,playerobject,objectid,EDIT_RESPONSE:response,Float:fX,Float:fY,Float:fZ,
                          Float:fRotX,Float:fRotY,Float:fRotZ) {
    new msg[100];
    format(msg,sizeof msg,"Edit %d id %d response %d x %.2f rz %.2f",playerobject,objectid,_:response,fX,fRotZ);
    print(msg);
    if (response==EDIT_RESPONSE_UPDATE) return 1;
    SendClientMessage(playerid,-1,msg);
    if (response==EDIT_RESPONSE_FINAL) {
        if (playerobject) {
            SetPlayerObjectPos(playerid,objectid,fX,fY,fZ);
            SetPlayerObjectRot(playerid,objectid,fRotX,fRotY,fRotZ);
        } else {
            SetObjectPos(objectid,fX,fY,fZ);
            SetObjectRot(objectid,fRotX,fRotY,fRotZ);
        }
    }
    return 1;
}
public OnPlayerEditAttachedObject(playerid,EDIT_RESPONSE:response,index,modelid,boneid,
        Float:fOffsetX,Float:fOffsetY,Float:fOffsetZ,Float:fRotX,Float:fRotY,Float:fRotZ,
        Float:fScaleX,Float:fScaleY,Float:fScaleZ) {
    new msg[100];
    format(msg,sizeof msg,"Accessory %d model %d bone %d response %d scale %d.%02d",index,modelid,boneid,_:response,floatround(fScaleX*100)/100,floatround(fScaleX*100)%100);
    print(msg);
    SendClientMessage(playerid,-1,msg);
    if (response==EDIT_RESPONSE_FINAL)
        SetPlayerAttachedObject(playerid,index,modelid,boneid,fOffsetX,fOffsetY,fOffsetZ,
            fRotX,fRotY,fRotZ,fScaleX,fScaleY,fScaleZ);
    return 1;
}
forward StopTestEdit(playerid);
public StopTestEdit(playerid) {
    if (IsPlayerConnected(playerid)) CancelEdit(playerid);
    return 1;
}
