#include <open.mp>
new Text:label, Text:underlay;
main() {}
public OnGameModeInit() {
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    underlay=TextDrawCreate(100.0,120.0,"Behind");
    TextDrawSetSelectable(underlay,true);
    TextDrawTextSize(underlay,200.0,20.0);
    label=TextDrawCreate(100.0,120.0,"Choose");
    TextDrawSetSelectable(label,true);
    TextDrawTextSize(label,200.0,20.0);
    return 1;
}
public OnPlayerSpawn(playerid) {
    CreatePlayerPickup(playerid,1240,2,2495.0,-1663.5,13.25);
    SetPlayerCheckpoint(playerid,2495.0,-1663.5,13.25,2.5);
    SetPlayerRaceCheckpoint(playerid,CP_TYPE_GROUND_NORMAL,2499.0,-1663.5,13.25,2502.0,-1660.0,13.25,3.0);
    TextDrawShowForPlayer(playerid,label);
    TextDrawShowForPlayer(playerid,underlay);
    TextDrawSetString(label,"Select me");
    ShowPlayerDialog(playerid,42,DIALOG_STYLE_TABLIST_HEADERS,"open.mp Demo","Name\tCost\nFirst\t10\n\nSecond\t20","OK","Back");
    return 1;
}
public OnDialogResponse(playerid,dialogid,response,listitem,inputtext[]) {
    printf("Dialog %d %d %d",dialogid,response,listitem);
    if (dialogid==42 && response && listitem==1 && !strcmp(inputtext,"Second"))
        ShowPlayerDialog(playerid,43,DIALOG_STYLE_INPUT,"Name","Enter a test name","Send","Exit");
    if (dialogid==43 && response && !strcmp(inputtext,"Tester"))
        ShowPlayerDialog(playerid,44,DIALOG_STYLE_INPUT,"Cancel test","Enter then cancel","Send","Exit");
    if (dialogid==44 && !response && listitem==-1 && !strcmp(inputtext,"Draft"))
        SelectTextDraw(playerid,0xFFA000FF);
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    if (clickedid==label) {
        CancelSelectTextDraw(playerid);
        TextDrawHideForPlayer(playerid,label);
        TextDrawHideForPlayer(playerid,underlay);
        DisablePlayerCheckpoint(playerid);
        DisablePlayerRaceCheckpoint(playerid);
        SendClientMessage(playerid,-1,"INTERFACE OK");
    }
    return 1;
}
public OnPlayerPickUpPlayerPickup(playerid,pickupid) {
    printf("Pickup %d",pickupid);
    DestroyPlayerPickup(playerid,pickupid);
    return 1;
}
