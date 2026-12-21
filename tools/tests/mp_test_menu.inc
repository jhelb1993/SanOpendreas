// Shared by local open.mp fixtures. Define TestActions and TestRows first.
// Keep the controls on the sides so the subject stays visible during a test.
static Text:testButtons[sizeof TestActions];
static Text:testHeader[2];
static testColumns;
static bool:testsOpen[MAX_PLAYERS];

stock CreateTestMenu() {
    #if TestRows > 28
        const Float:spacing=13.5;
    #elseif TestRows > 24
        const Float:spacing=14.0;
    #elseif TestRows > 22
        const Float:spacing=15.5;
    #elseif TestRows == 22
        const Float:spacing=16.5;
    #elseif TestRows >= 20
        const Float:spacing=18.0;
    #else
        const Float:spacing=20.0;
    #endif
    testColumns=1+_:(sizeof TestActions>TestRows);
    #if defined TEST_AUDIO_MENU
        testColumns=1;
    #endif
    for (new i=0;i<testColumns;i++) {
        new Float:x=i==0 ? 14.0 : 489.0;
        new title[48];
        if (testColumns==1) format(title,sizeof title,"  TEST MENU");
        else format(title,sizeof title,"  TESTS    %02d / %02d",i+1,testColumns);
        #if defined TEST_LEGACY_MENU
            format(title,sizeof title,"  Menu tests  >");
        #endif
        new Text:h=TextDrawCreate(x,53.0,title);
        testHeader[i]=h;
        TextDrawFont(h,TEXT_DRAW_FONT_1);
        TextDrawLetterSize(h,0.29,1.95);
        TextDrawSetProportional(h,true);
        TextDrawTextSize(h,x+137.0,18.0);
        TextDrawUseBox(h,true);
        TextDrawBoxColour(h,0x62E5C4FF);
        TextDrawColour(h,0x09202AFF);
        TextDrawSetShadow(h,0);
        #if defined TEST_LEGACY_MENU
            TextDrawSetSelectable(h,true);
        #endif
    }
    for (new i=0;i<sizeof TestActions;i++) {
        new Float:x=i<TestRows ? 14.0 : 489.0;
        new row=i<TestRows ? i : i-TestRows;
        #if defined TEST_AUDIO_MENU
            if (i==sizeof TestActions-1) row--;
        #endif
        new Float:y=76.0+float(row)*spacing;
        #if defined TEST_AUDIO_MENU
            if (i==sizeof TestActions-2) y=53.0;
        #endif
        new label[96];
        format(label,sizeof label,"  %s",TestActions[i][0]);
        new Text:b=TextDrawCreate(x,y,label);
        testButtons[i]=b;
        TextDrawFont(b,TEXT_DRAW_FONT_1);
        TextDrawSetProportional(b,true);
        TextDrawLetterSize(b,0.265,(spacing-3.0)/9.0);
        TextDrawTextSize(b,x+137.0,spacing*0.78);
        TextDrawAlignment(b,TEXT_DRAW_ALIGN_LEFT);
        TextDrawUseBox(b,true);
        TextDrawBoxColour(b,i==sizeof TestActions-1 ? 0x372A29FF : row%2 ? 0x192D3DFA : 0x102130FA);
        TextDrawColour(b,i==sizeof TestActions-1 ? 0xFFBE85FF : 0xE9F3FAFF);
        #if defined TEST_AUDIO_MENU
            if (i==sizeof TestActions-2) {
                TextDrawBoxColour(b,0x214356FF);
                TextDrawColour(b,0xF1FFFFFF);
                TextDrawLetterSize(b,0.29,1.95);
            }
        #endif
        TextDrawSetShadow(b,0);
        TextDrawSetSelectable(b,true);
    }
}
stock HideTestMenu(playerid) {
    testsOpen[playerid]=false;
    for (new i=0;i<testColumns;i++) TextDrawHideForPlayer(playerid,testHeader[i]);
    for (new i=0;i<sizeof TestActions;i++) TextDrawHideForPlayer(playerid,testButtons[i]);
}
stock TestMenuHint(playerid) {
    if (testsOpen[playerid]) {
        HideTestMenu(playerid);
        CancelSelectTextDraw(playerid);
    }
    SendClientMessage(playerid,0x74E8C4FF,"/tests  -  Open test menu");
}
stock TestMenu(playerid, const cmdtext[]) {
    if (strcmp(cmdtext,"/tests",true)) return 0;
    testsOpen[playerid]=true;
    for (new i=0;i<testColumns;i++) TextDrawShowForPlayer(playerid,testHeader[i]);
    for (new i=0;i<sizeof TestActions;i++) TextDrawShowForPlayer(playerid,testButtons[i]);
    SelectTextDraw(playerid,0x74E8C4FF);
    return 1;
}
stock TestClick(playerid, Text:clickedid) {
    if (!testsOpen[playerid]) return 0;
    #if defined TEST_LEGACY_MENU
        if (clickedid==testHeader[0]) {
            new command[]="/menus";
            return OnPlayerCommandText(playerid,command);
        }
    #endif
    new i=0;
    while (i<sizeof TestActions && clickedid!=testButtons[i]) i++;
    if (i==sizeof TestActions && clickedid!=INVALID_TEXT_DRAW) return 0;
    if (i<sizeof TestActions-1)
        return OnPlayerCommandText(playerid,TestActions[i][1]);
    HideTestMenu(playerid);
    if (clickedid!=INVALID_TEXT_DRAW) CancelSelectTextDraw(playerid);
    return 1;
}
stock TestClose(playerid) { return TestClick(playerid,testButtons[sizeof TestActions-1]); }
stock bool:TestActive(playerid) { return testsOpen[playerid]; }
