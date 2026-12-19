#include <open.mp>
const TestRows = 2;
new TestActions[][][] = {
    {"Show previews", "/preview"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
new Text:sprite, Text:car, Text:skin;
main() {}
stock Text:MakePreview(Float:x, model) {
    new Text:b=TextDrawCreate(x,160.0,"_");
    TextDrawFont(b,TEXT_DRAW_FONT_MODEL_PREVIEW);
    TextDrawTextSize(b,100.0,100.0);
    TextDrawColour(b,-1);
    TextDrawBackgroundColour(b,0x102434DD);
    TextDrawSetPreviewModel(b,model);
    TextDrawSetPreviewRot(b,model==411 ? -18.0 : 0.0,0.0,32.0,1.0);
    TextDrawSetSelectable(b,true);
    return b;
}
public OnGameModeInit() {
    CreateTestMenu();
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    sprite=TextDrawCreate(190.0,160.0,"LD_BEAT:chit");
    TextDrawFont(sprite,TEXT_DRAW_FONT_SPRITE_DRAW);
    TextDrawTextSize(sprite,100.0,100.0);
    TextDrawColour(sprite,0x78EEFFFF);
    TextDrawSetSelectable(sprite,true);
    car=MakePreview(300.0,411);
    TextDrawSetPreviewVehicleColours(car,3,1);
    skin=MakePreview(410.0,285);
    return 1;
}
public OnPlayerSpawn(playerid) {
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    if (clickedid==sprite) {
        TextDrawSetStringForPlayer(sprite,playerid,"HUD:radardisc");
        return 1;
    }
    new result;
    if (clickedid==car || clickedid==skin) result=TestClose(playerid);
    else result=TestClick(playerid,clickedid);
    if (!TestActive(playerid)) {
        TextDrawHideForPlayer(playerid,car);
        TextDrawHideForPlayer(playerid,skin);
        TextDrawHideForPlayer(playerid,sprite);
    }
    return result;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    if (strcmp(cmdtext,"/preview")) return 0;
    TextDrawShowForPlayer(playerid,sprite);
    TextDrawShowForPlayer(playerid,car);
    TextDrawShowForPlayer(playerid,skin);
    SendClientMessage(playerid,-1,"Click sprite to change it, or a model to close.");
    return 1;
}
