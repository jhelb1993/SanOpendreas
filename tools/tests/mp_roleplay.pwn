#include <open.mp>

// Local UI regression. Use only the dummy password shown on screen.
new Text:confirm, bool:ready[MAX_PLAYERS];
main() {}

public OnGameModeInit() {
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    confirm=TextDrawCreate(225.0,180.0,"Enter the city");
    TextDrawTextSize(confirm,395.0,24.0);
    TextDrawSetSelectable(confirm,true);
    print("DIALOGS READY");
    return 1;
}

stock Login(playerid, bool:retry) {
    ready[playerid]=false;
    ShowPlayerDialog(playerid,70,DIALOG_STYLE_PASSWORD,"Roleplay login",
        retry ? "Try again. Test password: {ABCDEF}demo" : "Test password: {ABCDEF}demo",
        "Login","Cancel");
}

stock Characters(playerid) {
    ShowPlayerDialog(playerid,71,DIALOG_STYLE_TABLIST_HEADERS,"Choose a character",
        "Character\tLevel\tJob\tCash\nAlex\t1\tTaxi\t$90\nJess\t4\tMedic\t$150\nPat\t8\tPilot\t$600\nSam\t2\tDriver\t$25\nLee\t9\tPolice\t$740\nKim\t6\tJudge\t$350\nJo\t3\tChef\t$310\nVic\t2\tClerk\t$45\n{00FF00}Max{FFFFFF} West\t7\tMechanic\t$250\n{FFC040}Chris Hill\t5\tBuilder\t$120",
        "Select","Back");
}

public OnPlayerConnect(playerid) {
    Login(playerid,false);
    return 1;
}

public OnDialogResponse(playerid,dialogid,response,listitem,inputtext[]) {
    switch (dialogid) {
        case 70: {
            if (!response) return 1;
            if (strcmp(inputtext,"demo") && strcmp(inputtext,"{ABCDEF}demo")) Login(playerid,true);
            else Characters(playerid);
        }
        case 71: {
            if (!response) Login(playerid,false);
            else if (listitem==8 && !strcmp(inputtext,"Max West")) {
                ShowPlayerDialog(playerid,72,DIALOG_STYLE_MSGBOX,"City rules",
                    "Read the city rules before choosing a character. Use the arrow keys to scroll through all the information, then go back and select Chris Hill.\n1. Stay in character.\n2. Drive safely.\n3. Respect other players.\n4. Use the right chat.\n5. No spam.\n6. No cheating.\n7. Protect your account.\n8. Report bugs.\n9. Have fun.",
                    "OK","Back");
            } else if (listitem==9 && !strcmp(inputtext,"Chris Hill")) {
                TextDrawShowForPlayer(playerid,confirm);
                SelectTextDraw(playerid,0xFFC040FF);
            } else Characters(playerid);
        }
        case 72: Characters(playerid);
    }
    return 1;
}

public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    TextDrawHideForPlayer(playerid,confirm);
    if (clickedid==confirm) {
        ready[playerid]=true;
        CancelSelectTextDraw(playerid);
        print("ROLEPLAY CONFIRMED");
    } else Characters(playerid);
    return 1;
}

public OnPlayerRequestSpawn(playerid) {
    return ready[playerid];
}

public OnPlayerCommandText(playerid,cmdtext[]) {
    if (strcmp(cmdtext,"/tests",true)) return 0;
    Login(playerid,false);
    return 1;
}
