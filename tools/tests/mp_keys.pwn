#include <open.mp>

// Standalone /tests fixture for actual packet 207, 200 and 211 input.
main() {}
new vehicle, bool:monitor[MAX_PLAYERS];
new KEY:lastUD[MAX_PLAYERS], KEY:lastLR[MAX_PLAYERS];

public OnGameModeInit() {
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    vehicle=CreateVehicle(411,2495.0,-1657.0,13.4,90.0,1,1,-1);
    return 1;
}
#if defined TEST_CLASSIC
    public OnPlayerSpawn(playerid) {
        printf("COMPAT_SPAWN %d",playerid);
        return 1;
    }
#endif
public OnPlayerConnect(playerid) {
    #if defined TEST_CLASSIC
        printf("COMPAT_JOIN %d",playerid);
    #endif
    #if defined TEST_OMP_ENCRYPTION
        printf("OMP_TRANSPORT %d %d official=%d",playerid,IsPlayerUsingOmp(playerid),IsPlayerUsingOfficialClient(playerid));
    #endif
    monitor[playerid]=true;
    lastUD[playerid]=lastLR[playerid]=KEY_NONE;
    SendClientMessage(playerid,-1,"/tests - Inspect controls on foot or in a vehicle");
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    #if defined TEST_OMP_ENCRYPTION
        if (!strcmp(cmdtext,"/burst",true)) {
            static body[3501];
            for (new i=0;i<3500;i++) body[i]='a'+i%26;
            body[3500]=0;
            for (new i=0;i<4;i++) {
                body[0]='0'+i;
                ShowPlayerDialog(playerid,40+i,DIALOG_STYLE_MSGBOX,"Window",body,"OK","");
            }
            return 1;
        }
    #endif
    if (strcmp(cmdtext,"/tests",true)) return 0;
    ShowPlayerDialog(playerid,31,DIALOG_STYLE_LIST,"Input monitor",
        "On foot\nDriver\nPassenger\nToggle key display","Select","Close");
    return 1;
}
public OnDialogResponse(playerid,dialogid,response,listitem,inputtext[]) {
    if (dialogid!=31 || !response) return 0;
    if (listitem==3) monitor[playerid]=!monitor[playerid];
    else if (listitem==0) RemovePlayerFromVehicle(playerid);
    else PutPlayerInVehicle(playerid,vehicle,listitem-1);
    return 1;
}
stock Report(playerid,KEY:buttons,KEY:ud,KEY:lr) {
    lastUD[playerid]=ud;
    lastLR[playerid]=lr;
    new msg[96];
    format(msg,sizeof msg,"KEYS state=%d mask=%d ud=%d lr=%d",_:GetPlayerState(playerid),_:buttons,_:ud,_:lr);
    print(msg);
    if (monitor[playerid]) SendClientMessage(playerid,-1,msg);
}
public OnPlayerKeyStateChange(playerid,KEY:newkeys,KEY:oldkeys) {
    new KEY:keys,KEY:ud,KEY:lr;
    GetPlayerKeys(playerid,keys,ud,lr);
    Report(playerid,newkeys,ud,lr);
    return 1;
}
public OnPlayerUpdate(playerid) {
    new KEY:keys,KEY:ud,KEY:lr;
    GetPlayerKeys(playerid,keys,ud,lr);
    if (lastUD[playerid]!=ud || lastLR[playerid]!=lr) Report(playerid,keys,ud,lr);
    return 1;
}
