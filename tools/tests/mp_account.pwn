#include <open.mp>

// Loopback fixture only. "demo" is public. No passwords are stored.
main() {}
new DB:db;
new account[MAX_PLAYERS][MAX_PLAYER_NAME+1], cash[MAX_PLAYERS][2], slot[MAX_PLAYERS];
new bool:registered[MAX_PLAYERS], bool:authenticated[MAX_PLAYERS], bool:confirming[MAX_PLAYERS];

public OnGameModeInit() {
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0);
    db=DB_Open("roleplay.db");
    DB_FreeResultSet(DB_ExecuteQuery(db,"CREATE TABLE IF NOT EXISTS accounts(name TEXT PRIMARY KEY, cash INTEGER NOT NULL, other_cash INTEGER NOT NULL)"));
    print("ACCOUNT READY");
    return 1;
}

public OnGameModeExit() {
    DB_Close(db);
    return 1;
}

stock StartLogin(playerid) {
    authenticated[playerid]=confirming[playerid]=false;
    slot[playerid]=-1;
    new DBResult:r=DB_ExecuteQuery(db,"SELECT cash,other_cash FROM accounts WHERE name='%q'",account[playerid]);
    registered[playerid]=DB_GetRowCount(r)>0;
    cash[playerid][0]=registered[playerid] ? DB_GetFieldInt(r) : 120;
    cash[playerid][1]=registered[playerid] ? DB_GetFieldInt(r,1) : 90;
    DB_FreeResultSet(r);
    ShowPlayerDialog(playerid,registered[playerid] ? 812 : 31001,DIALOG_STYLE_PASSWORD,
        registered[playerid] ? "Login" : "Register","Public test password: demo","Continue","Cancel");
}

public OnPlayerConnect(playerid) {
    GetPlayerName(playerid,account[playerid],MAX_PLAYER_NAME+1);
    StartLogin(playerid);
    return 1;
}

stock Characters(playerid) {
    new rows[144];
    new first=registered[playerid] ? 0 : 1;
    format(rows,sizeof rows,registered[playerid] ?
        "Name\tCash\nChris Hill\t$%d\nMax West\t$%d" :
        "Name\tCash\nMax West\t$%d\nChris Hill\t$%d",cash[playerid][first],cash[playerid][1-first]);
    ShowPlayerDialog(playerid,registered[playerid] ? 501 : 20501,DIALOG_STYLE_TABLIST_HEADERS,
        "Select character",rows,"Select","Back");
}

public OnDialogResponse(playerid,dialogid,response,listitem,inputtext[]) {
    if (!response) {
        StartLogin(playerid);
        return 1;
    }
    switch (dialogid) {
        case 812,31001: {
            if (strcmp(inputtext,"demo")) {
                confirming[playerid]=false;
                ShowPlayerDialog(playerid,dialogid,DIALOG_STYLE_PASSWORD,"Retry","Test password: demo","Retry","Cancel");
                return 1;
            }
            if (!registered[playerid]) {
                if (!confirming[playerid]) {
                    confirming[playerid]=true;
                    ShowPlayerDialog(playerid,dialogid,DIALOG_STYLE_PASSWORD,"Confirm","Repeat the test password.","Confirm","Cancel");
                    return 1;
                }
                DB_FreeResultSet(DB_ExecuteQuery(db,"INSERT INTO accounts VALUES('%q',120,90)",account[playerid]));
            }
            authenticated[playerid]=true;
            Characters(playerid);
        }
        case 501,20501: {
            if (!authenticated[playerid] || listitem<0 || listitem>1) return 1;
            slot[playerid]=registered[playerid] ? listitem : 1-listitem;
            new name[16];
            if (slot[playerid]) name="Max West";
            else name="Chris Hill";
            if (strcmp(inputtext,name)) return 1;
            ShowPlayerDialog(playerid,100,DIALOG_STYLE_MSGBOX,"Enter city",name,"Enter","");
        }
        case 100: {
            if (!authenticated[playerid] || slot[playerid]<0) return 1;
            SetSpawnInfo(playerid,NO_TEAM,slot[playerid] ? 7 : 23,slot[playerid] ? 2491.0 : 2497.0,
                -1663.5,13.25,90.0,WEAPON_FIST,0,WEAPON_FIST,0,WEAPON_FIST,0);
            SpawnPlayer(playerid);
        }
    }
    return 1;
}

public OnPlayerRequestSpawn(playerid) { return 0; }

public OnPlayerSpawn(playerid) {
    ResetPlayerMoney(playerid);
    if (!authenticated[playerid] || slot[playerid]<0) return 1;
    GivePlayerMoney(playerid,cash[playerid][slot[playerid]]);
    printf("ACCOUNT SPAWN %d %d",GetPlayerSkin(playerid),GetPlayerMoney(playerid));
    return 1;
}

public OnPlayerCommandText(playerid,cmdtext[]) {
    if (strcmp(cmdtext,"/tests",true)) return 0;
    if (!authenticated[playerid] || slot[playerid]<0 || GetPlayerState(playerid)!=PLAYER_STATE_ONFOOT) return 1;
    cash[playerid][slot[playerid]]+=155;
    DB_FreeResultSet(DB_ExecuteQuery(db,"UPDATE accounts SET cash=%d,other_cash=%d WHERE name='%q'",cash[playerid][0],cash[playerid][1],account[playerid]));
    GivePlayerMoney(playerid,155);
    return 1;
}
