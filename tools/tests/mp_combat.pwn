#include <open.mp>
new cover, crate, readyMask;

main() {}
public OnGameModeInit() {
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_COLT45,100,WEAPON_FIST,0,WEAPON_FIST,0);
    cover=CreateVehicle(560,2495.0,-1660.0,13.15,90.0,1,1,-1);
    crate=CreateObject(1271,2489.0,-1661.0,13.5,0.0,0.0,0.0);
    return 1;
}
public OnPlayerSpawn(playerid) { GivePlayerWeapon(playerid,WEAPON_COLT45,100); SetPlayerArmedWeapon(playerid,WEAPON_COLT45); return 1; }
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (!strcmp(cmdtext,"/unarmed")) {
        ResetPlayerWeapons(playerid);
        SetPlayerFacingAngle(playerid,0.0);
        return 1;
    }
    if (!strcmp(cmdtext,"/vehicle_ready")) {
        // Both clients must have streamed the other player on foot.
        readyMask |= 1 << playerid;
        if (readyMask == 3) PutPlayerInVehicle(0,cover,0);
        return 1;
    }
    if (!strcmp(cmdtext,"/slide")) {
        MoveObject(crate,2489.0,-1655.0,13.5,5.0);
        return 1;
    }
    if (!strcmp(cmdtext,"/drive")) {
        cover=CreateVehicle(560,2495.0,-1660.0,13.15,90.0,1,1,-1);
        PutPlayerInVehicle(playerid,cover,0);
        return 1;
    }
    if (strcmp(cmdtext,"/clear")) return 0;
    DestroyVehicle(cover);
    return 1;
}
public OnPlayerExitVehicle(playerid,vehicleid) {
    printf("EXIT %d car %d",playerid,vehicleid);
    return 1;
}
public OnPlayerGiveDamage(playerid, damagedid, Float:amount, WEAPON:weaponid, bodypart) {
    printf("GIVE %d -> %d weapon %d part %d amount %f",playerid,damagedid,_:weaponid,bodypart,amount);
    return 1;
}
public OnPlayerTakeDamage(playerid, issuerid, Float:amount, WEAPON:weaponid, bodypart) {
    printf("TAKE %d -> %d weapon %d part %d amount %f",issuerid,playerid,_:weaponid,bodypart,amount);
    return 1;
}

public OnPlayerWeaponShot(playerid, WEAPON:weaponid, BULLET_HIT_TYPE:hittype, hitid, Float:fX, Float:fY, Float:fZ) {
    printf("SHOT %d -> %d weapon %d kind %d",playerid,hitid,_:weaponid,_:hittype);
    return 1;
}

public OnVehicleDamageStatusUpdate(vehicleid,playerid) {
    new VEHICLE_PANEL_STATUS:panels, VEHICLE_DOOR_STATUS:doors, VEHICLE_LIGHT_STATUS:lights, VEHICLE_TYRE_STATUS:tyres;
    GetVehicleDamageStatus(vehicleid,panels,doors,lights,tyres);
    printf("TYRES %d %d %x",vehicleid,playerid,tyres);
    return 1;
}
