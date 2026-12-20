#include <open.mp>

// One test client on an isolated open.mp DL server.
main() {}
new ids[1000], count, timer, owner=INVALID_PLAYER_ID;

public OnGameModeInit() {
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    print("STREAM READY");
    return 1;
}

stock ClearScene() {
    if (timer) KillTimer(timer);
    timer=0;
    while (count) {
        --count;
        if (count<500) DestroyObject(ids[count]);
        else DestroyPlayerObject(owner,ids[count]);
    }
    owner=INVALID_PLAYER_ID;
}

public OnPlayerDisconnect(playerid,reason) {
    if (playerid==owner) ClearScene();
    return 1;
}

forward StreamBatch();
public StreamBatch() {
    for (new n=0;n<10 && count<1000;n++) {
        new Float:x=2495.0+float(999-count)*2.0;
        new id;
        if (count<500) {
            id=CreateObject(1224,x,-1658.0,13.25,0.0,0.0,0.0);
            SetObjectMaterial(id,0,19379,"wood","wood",0xFF0000FF);
            SetObjectMaterialText(id,"Street",1);
        } else {
            id=CreatePlayerObject(owner,1224,x,-1658.0,13.25,0.0,0.0,0.0);
            SetPlayerObjectMaterial(owner,id,0,19379,"wood","wood",0xFF00FF00);
            SetPlayerObjectMaterialText(owner,id,"Private",1);
        }
        if (id==INVALID_OBJECT_ID) {
            printf("SPAWN FAILED %d",count);
            ClearScene();
            return 1;
        }
        ids[count++]=id;
    }
    if (count==1000) {
        KillTimer(timer);
        timer=0;
        SetPlayerObjectMaterialText(owner,ids[999],"Destination",1);
        print("STREAM FULL");
    }
    return 1;
}

public OnPlayerCommandText(playerid,cmdtext[]) {
    if (strcmp(cmdtext,"/tests",true)) return 0;
    ShowPlayerDialog(playerid,41,DIALOG_STYLE_LIST,"Object streaming",
        "Load 1000 objects\nChange world and interior\nReturn and clear","Run","Close");
    return 1;
}

public OnDialogResponse(playerid,dialogid,response,listitem,inputtext[]) {
    if (dialogid!=41 || !response || (owner!=INVALID_PLAYER_ID && owner!=playerid)) return 1;
    switch (listitem) {
        case 0: {
            ClearScene();
            owner=playerid;
            timer=SetTimer("StreamBatch",50,true);
        }
        case 1: {
            if (count!=1000) return 1;
            SetPlayerVirtualWorld(playerid,7);
            SetPlayerInterior(playerid,3);
            SetPlayerPos(playerid,2495.0,-1658.0,1014.0);
            DestroyPlayerObject(playerid,ids[999]);
            new id=CreatePlayerObject(playerid,1224,2495.0,-1658.0,1013.0,0.0,0.0,0.0);
            printf("REPLACE %d %d",ids[999],id);
            ids[999]=id;
            SetPlayerObjectMaterialText(playerid,id,"Inside",15);
        }
        case 2: {
            ClearScene();
            SetPlayerVirtualWorld(playerid,0);
            SetPlayerInterior(playerid,0);
            SetPlayerPos(playerid,2495.0,-1663.5,13.25);
            print("STREAM CLEAR");
        }
    }
    return 1;
}
