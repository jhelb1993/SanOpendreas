#include <open.mp>
// The local open.mp server exports only the short SA:MP native name.
native bool:CameraPassThrough(playerid,objectid) = SetPlayerObjectNoCameraCol;
const TestRows = 14;
new TestActions[][][] = {
    {"Hide names", "/hide"}, {"Show names", "/show"},
    {"Hide markers", "/off"}, {"Show markers", "/on"},
    {"Moving camera", "/track"}, {"Reset camera", "/reset"},
    {"Look at actor", "/actor"}, {"Look at car", "/car"},
    {"Look at crate", "/crate"}, {"Look at player", "/peer"},
    {"Read targets", "/read"},
    {"3D pickups", "/models"},
    {"TextDraw demo", "/letters"}, {"Sign text", "/sign"},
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
    {"Camera crate", "/camcrate"}, {"Close", "/"}
};
#include "mp_test_menu.inc"
#define VISIBILITY_MENU
#include "mp_pickups.pwn"
new camera[MAX_PLAYERS],crate,personal[MAX_PLAYERS];
new bike[MAX_PLAYERS],blocker[MAX_PLAYERS];
new Text:letters[5], bool:showing[MAX_PLAYERS], signId[MAX_PLAYERS];
main() {}
public OnGameModeInit() {
    CreateTestMenu();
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
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_COLT45,100,WEAPON_KNIFE,1,WEAPON_GRENADE,3);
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
    showing[playerid]=false;
    signId[playerid]=0;
    if (camera[playerid]) DestroyObject(camera[playerid]);
    camera[playerid]=0;
    if (bike[playerid]) DestroyVehicle(bike[playerid]);
    bike[playerid]=blocker[playerid]=0;
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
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
        SetCameraBehindPlayer(playerid);
        if (camera[playerid]) DestroyObject(camera[playerid]);
        camera[playerid]=0;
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
