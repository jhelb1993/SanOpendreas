#include <open.mp>
const TestRows = 22;
new testCar, tuneCar, targetActor=INVALID_ACTOR_ID;
new TestActions[][][] = {
    {"Johnson house", "/house"},
    {"Burger Shot", "/burger"},
    {"Police station", "/lspd"},
    {"Grove Street", "/outside"},
    {"Find ground", "/findz"},
    {"Hide car", "/hidecar"},
    {"Show car", "/showcar"},
    {"Shared car", "/sharedcar"},
    {"Food shop", "/food"},
    {"Ammu-Nation", "/arms"},
    {"Map click", "/map"},
    {"Police radio", "/report"},
    {"Plate camera", "/plate"},
    {"Change plate", "/newplate"},
    {"Reset camera", "/resetcam"},
    {"Manual aim", "/manual"},
    {"Fishing idle", "/fish"},
    {"Animation test", "/poses"},
    {"Tuning driver", "/driver"},
    {"World 1", "/world1"},
    {"World 0", "/world0"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
main() {}
public OnGameModeInit() {
    CreateTestMenu();
    testCar=AddStaticVehicle(411,2499.0,-1663.5,13.25,90.0,3,1);
    tuneCar=AddStaticVehicle(560,2499.0,-1658.0,13.25,90.0,3,1);
    new worldCar=AddStaticVehicle(451,2499.0,-1663.5,13.25,90.0,1,1);
    SetVehicleVirtualWorld(worldCar,1);
    new worldActor=CreateActor(285,2496.0,-1657.0,13.25,180.0);
    SetActorVirtualWorld(worldActor,1);
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_KNIFE,1,WEAPON_GRENADE,3,WEAPON_COLT45,17);
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
public OnPlayerConnect(playerid) {
    RemoveBuildingForPlayer(playerid,1211,2495.0,-1660.0,13.0,5.0);
    return 1;
}
public OnPlayerInteriorChange(playerid,newinteriorid,oldinteriorid) {
    printf("AREA %d %d",oldinteriorid,newinteriorid);
    return 1;
}
public OnPlayerSpawn(playerid) {
    SetPlayerInterior(playerid,0);
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerClickMap(playerid,Float:fX,Float:fY,Float:fZ) {
    printf("MAP %.2f %.2f %.2f",fX,fY,fZ);
    SendClientMessage(playerid,0x66FFCCFF,"Map click received (%.1f, %.1f, %.1f)",fX,fY,fZ);
    if (floatabs(fX-1000.0)<0.5 && floatabs(fY+500.0)<0.5) GivePlayerMoney(playerid,73);
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/world1",true) || !strcmp(cmdtext,"/world0",true)) {
        TestClose(playerid);
        SetPlayerVirtualWorld(playerid,cmdtext[6]-'0');
        SetPlayerInterior(playerid,0);
        SetPlayerPos(playerid,2495.0,-1663.5,13.4);
        return 1;
    }
    if (!strcmp(cmdtext,"/fish",true)) {
        TestClose(playerid);
        ApplyAnimation(playerid,"SAMP","FishingIdle",4.1,true,false,false,false,5000,SYNC_ALL);
        if (IsValidActor(targetActor)) ApplyActorAnimation(targetActor,"SAMP","FishingIdle",4.1,true,false,false,false,5000);
        return 1;
    }
    if (!strcmp(cmdtext,"/manual",true) || !strcmp(cmdtext,"/poses",true)) {
        TestClose(playerid);
        if (!IsValidActor(targetActor)) targetActor=CreateActor(285,2496.0,-1657.5,13.25,180.0);
        if (!strcmp(cmdtext,"/manual",true)) {
            ClearAnimations(playerid);
            SetPlayerArmedWeapon(playerid,WEAPON_COLT45);
        } else {
            ApplyActorAnimation(targetActor,"PED","WALK_civi",4.1,true,false,false,false,1800);
            ApplyAnimation(playerid,"DANCING","dnce_M_a",4.1,true,false,false,false,1800,SYNC_ALL);
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/driver",true)) {
        TestClose(playerid);
        SetPlayerInterior(playerid,0);
        PutPlayerInVehicle(playerid,tuneCar,0);
        return 1;
    }
    if (!strcmp(cmdtext,"/report",true)) {
        TestClose(playerid);
        return PlayCrimeReportForPlayer(playerid,playerid,3);
    }
    if (!strcmp(cmdtext,"/plate",true) || !strcmp(cmdtext,"/newplate",true)) {
        LinkVehicleToInterior(testCar,0);
        if (!strcmp(cmdtext,"/plate",true)) SetVehicleNumberPlate(testCar,"SAN 2026");
        else SetVehicleNumberPlate(testCar,"OPEN 123");
        SetPlayerInterior(playerid,0);
        SetPlayerPos(playerid,2495.0,-1663.5,13.4);
        SetPlayerCameraPos(playerid,2503.4,-1663.5,13.3);
        SetPlayerCameraLookAt(playerid,2501.1,-1663.5,12.95);
        return 1;
    }
    if (!strcmp(cmdtext,"/resetcam",true)) return SetCameraBehindPlayer(playerid);
    // Automated teardown only. Removing the road lasts until disconnect.
    if (!strcmp(cmdtext,"/removefloor",true)) {
        RemoveBuildingForPlayer(playerid,-1,2495.0,-1663.5,13.0,200.0);
        return 1;
    }
    if (!strcmp(cmdtext,"/hidecar",true)) return LinkVehicleToInterior(testCar,3);
    if (!strcmp(cmdtext,"/sharedcar",true)) return LinkVehicleToInterior(testCar,13);
    if (!strcmp(cmdtext,"/showcar",true)) return LinkVehicleToInterior(testCar,0);
    if (!strcmp(cmdtext,"/map",true)) {
        TestClose(playerid);
        SendClientMessage(playerid,0x66FFCCFF,"Press M or hold Down and press Select / Back. Pick a point on the map.");
        return 1;
    }
    SetPlayerShopName(playerid,"");
    if (!strcmp(cmdtext,"/findz",true)) {
        ClearPlayerWorldBounds(playerid);
        SetPlayerInterior(playerid,0);
        SetPlayerPosFindZ(playerid,2495.0,-1663.5,55.0);
    } else if (!strcmp(cmdtext,"/food",true) || !strcmp(cmdtext,"/arms",true)) {
        TestClose(playerid);
        ResetPlayerMoney(playerid);
        GivePlayerMoney(playerid,5000);
        if (!strcmp(cmdtext,"/food",true)) {
            SetPlayerInterior(playerid,10);
            SetPlayerPos(playerid,363.11,-74.87,1001.51);
            SetPlayerHealth(playerid,50.0);
            SetPlayerShopName(playerid,"FDBURG");
        } else {
            SetPlayerInterior(playerid,1);
            SetPlayerPos(playerid,286.15,-40.19,1001.52);
            SetPlayerShopName(playerid,"AMMUN1");
        }
    } else if (!strcmp(cmdtext,"/house",true)) {
        SetPlayerInterior(playerid,3);
        // All three interiors lie outside this exterior test area.
        SetPlayerWorldBounds(playerid,2496.0,2488.0,-1658.0,-1670.0);
        SetPlayerPos(playerid,2496.05,-1695.24,1014.75);
    } else if (!strcmp(cmdtext,"/burger",true)) {
        SetPlayerPos(playerid,363.11,-74.87,1001.51);
        SetPlayerInterior(playerid,10);
    } else if (!strcmp(cmdtext,"/lspd",true)) {
        SetPlayerInterior(playerid,6);
        SetPlayerPos(playerid,246.78,63.90,1003.65);
    } else if (!strcmp(cmdtext,"/outside",true)) {
        ClearPlayerWorldBounds(playerid);
        SetPlayerPos(playerid,2495.0,-1663.5,13.4);
        SetPlayerInterior(playerid,0);
    } else return 0;
    SetPlayerFacingAngle(playerid,0.0);
    SetCameraBehindPlayer(playerid);
    return 1;
}

public OnVehicleMod(playerid,vehicleid,componentid) {
    printf("TUNING part %d",componentid);
    if (vehicleid==tuneCar && componentid==1010) GivePlayerMoney(playerid,1);
    return 1;
}
public OnVehiclePaintjob(playerid,vehicleid,paintjobid) {
    printf("TUNING paint %d",paintjobid);
    if (vehicleid==tuneCar && paintjobid==1) GivePlayerMoney(playerid,10);
    return 1;
}
public OnVehicleRespray(playerid,vehicleid,color1,color2) {
    printf("TUNING colours %d %d",color1,color2);
    if (vehicleid==tuneCar && color1==45 && color2==120) GivePlayerMoney(playerid,100);
    return 1;
}

public OnEnterExitModShop(playerid,enterexit,interiorid) {
    printf("TUNING shop %d %d",enterexit,interiorid);
    if (GetPlayerVehicleID(playerid)==tuneCar && interiorid==3)
        GivePlayerMoney(playerid,enterexit ? 1000 : 10000);
    return 1;
}
