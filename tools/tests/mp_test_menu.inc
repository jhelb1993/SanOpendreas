// Shared by local open.mp fixtures. Define TestActions and TestRows first.
// Keep the controls on the sides so the subject stays visible during a test.
static Text:testButtons[sizeof TestActions];
static bool:testsOpen[MAX_PLAYERS];

stock CreateTestMenu() {
    #if TestRows > 24
        const Float:spacing=14.0;
    #elseif TestRows > 22
        const Float:spacing=15.5;
    #elseif TestRows > 20
        const Float:spacing=18.0;
    #else
        const Float:spacing=20.0;
    #endif
    for (new i=0;i<sizeof TestActions;i++) {
        new Float:x=i<TestRows ? 14.0 : 489.0;
        new Float:y=76.0+float(i<TestRows ? i : i-TestRows)*spacing;
        new Text:b=TextDrawCreate(x,y,TestActions[i][0]);
        testButtons[i]=b;
        TextDrawLetterSize(b,0.27,0.90);
        TextDrawTextSize(b,x+137.0,16.0);
        TextDrawAlignment(b,TEXT_DRAW_ALIGN_LEFT);
        TextDrawUseBox(b,true);
        TextDrawBoxColour(b,0x0D1721FF);
        TextDrawColour(b,i==sizeof TestActions-1 ? 0xFFB879FF : 0xF1F8FFFF);
        TextDrawSetShadow(b,0);
        TextDrawSetSelectable(b,true);
    }
}
stock TestMenuHint(playerid) {
    if (testsOpen[playerid]) {
        testsOpen[playerid]=false;
        for (new i=0;i<sizeof TestActions;i++) TextDrawHideForPlayer(playerid,testButtons[i]);
        CancelSelectTextDraw(playerid);
    }
    SendClientMessage(playerid,0x74E8C4FF,"/tests  -  Open test menu");
}
stock TestMenu(playerid, const cmdtext[]) {
    if (strcmp(cmdtext,"/tests",true)) return 0;
    testsOpen[playerid]=true;
    for (new i=0;i<sizeof TestActions;i++) TextDrawShowForPlayer(playerid,testButtons[i]);
    SelectTextDraw(playerid,0x74E8C4FF);
    return 1;
}
stock TestClick(playerid, Text:clickedid) {
    if (!testsOpen[playerid]) return 0;
    new i=0;
    while (i<sizeof TestActions && clickedid!=testButtons[i]) i++;
    if (i==sizeof TestActions && clickedid!=INVALID_TEXT_DRAW) return 0;
    if (i<sizeof TestActions-1)
        return OnPlayerCommandText(playerid,TestActions[i][1]);
    testsOpen[playerid]=false;
    for (new j=0;j<sizeof TestActions;j++) TextDrawHideForPlayer(playerid,testButtons[j]);
    if (clickedid!=INVALID_TEXT_DRAW) CancelSelectTextDraw(playerid);
    return 1;
}
stock TestClose(playerid) { return TestClick(playerid,testButtons[sizeof TestActions-1]); }
stock bool:TestActive(playerid) { return testsOpen[playerid]; }
