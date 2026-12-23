#include <open.mp>
const TestRows = 13;
new TestActions[][][] = {
    {"Create actor", "/create"},
    {"Walk in place", "/walk"},
    {"Stop animation", "/stop"},
    {"Move", "/move"},
    {"Turn", "/turn"},
    {"Invulnerable", "/protect"},
    {"Vulnerable", "/expose"},
    {"Kill", "/killactor"},
    {"Restore health", "/heal"},
    {"Hide in world 1", "/hide"},
    {"Show in world 0", "/show"},
    {"Destroy", "/destroy"},
    {"Big Smoke (149)", "/smoke"},
    {"OG Loc (293)", "/ogloc"},
    {"Skin 311", "/extra"},
    {"HUD and sound", "/hudtest"},
    {"Clear icons", "/clearicons"},
    {"Bubble (2 players)", "/bubble"},
    {"Long bubble", "/longbubble"},
    {"3D sound", "/spatial"},
    {"Timed animation", "/timed"},
    {"Spawn NPC", "/bot"},
    {"Move NPC", "/jog"},
    {"Kill NPC", "/botkill"},
    {"Remove NPC", "/botremove"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
new npc=INVALID_ACTOR_ID, bot=INVALID_PLAYER_ID;
main() {}
stock SpawnTestActor(skin=285) {
    if (IsValidActor(npc)) DestroyActor(npc);
    npc=CreateActor(skin,2496.6,-1660.0,13.35,180.0);
    printf("Created actor %d",npc);
    SetActorInvulnerable(npc,false);
}
public OnGameModeInit() {
    CreateTestMenu();
    AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_COLT45,100,WEAPON_KNIFE,1,WEAPON_GRENADE,3);
    SpawnTestActor();
    return 1;
}
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
public OnPlayerSpawn(playerid) {
    TestMenuHint(playerid);
    return 1;
}
public OnPlayerGiveDamageActor(playerid, damaged_actorid, Float:amount, WEAPON:weaponid, bodypart) {
    new Float:hp;
    GetActorHealth(damaged_actorid,hp);
    printf("Actor hit %d by %d weapon %d part %d damage %f",damaged_actorid,playerid,_:weaponid,bodypart,amount);
    SetActorHealth(damaged_actorid,hp>amount ? hp-amount : 0.0);
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (TestMenu(playerid,cmdtext)) return 1;
    if (!strcmp(cmdtext,"/create",true)) SpawnTestActor();
    else if (!strcmp(cmdtext,"/smoke",true)) SpawnTestActor(149);
    else if (!strcmp(cmdtext,"/ogloc",true)) SpawnTestActor(293);
    else if (!strcmp(cmdtext,"/extra",true)) SpawnTestActor(311);
    else if (!strcmp(cmdtext,"/hudtest",true)) {
        SetPlayerMapIcon(playerid, 99, 2492.0,-1651.0,13.25, 35, 0, MAPICON_GLOBAL_CHECKPOINT);
        SetPlayerMapIcon(playerid, 98, 2517.0,-1653.0,13.25, 0, 0x00FF00FF, MAPICON_LOCAL);
        GameTextForPlayer(playerid, "~g~Ready~n~~w~GO!", 4000, 4);
        PlayerPlaySound(playerid,1057);
    }
    else if (!strcmp(cmdtext,"/clearicons",true)) {
        RemovePlayerMapIcon(playerid, 98);
        RemovePlayerMapIcon(playerid, 99);
    }
    else if (!strcmp(cmdtext,"/bubble",true)) SetPlayerChatBubble(playerid,"Hello {50FF99}world!",0xFFFFFFFF,35.0,5000);
    else if (!strcmp(cmdtext,"/longbubble",true)) SetPlayerChatBubble(playerid,"Follow this message while I walk, crouch and get into a vehicle. {50FF99}Watch the line breaks.",0xFFFFFFFF,35.0,10000);
    else if (!strcmp(cmdtext,"/spatial",true)) PlayerPlaySound(playerid,1131,2496.6,-1660.0,13.35);
    else if (!strcmp(cmdtext,"/bot",true)) {
        if (NPC_IsValid(bot)) NPC_Destroy(bot);
        bot=NPC_Create("Walker23");
        if (!NPC_IsValid(bot)) return 0;
        NPC_Spawn(bot);
        NPC_SetSkin(bot,285);
        NPC_SetPos(bot,2491.0,-1662.0,13.35);
    }
    else if (!strcmp(cmdtext,"/jog",true) && NPC_IsValid(bot))
        NPC_Move(bot,2500.0,-1662.0,13.35,NPC_MOVE_TYPE_JOG);
    else if (!strcmp(cmdtext,"/botkill",true) && NPC_IsValid(bot)) NPC_Kill(bot);
    else if (!strcmp(cmdtext,"/botremove",true) && NPC_IsValid(bot)) {
        NPC_Destroy(bot);
        bot=INVALID_PLAYER_ID;
    }
    else if (!IsValidActor(npc)) return 0;
    else if (!strcmp(cmdtext,"/timed",true)) ApplyActorAnimation(npc,"PED","WALK_CIVI",4.0,true,true,true,false,1100);
    else if (!strcmp(cmdtext,"/walk",true)) ApplyActorAnimation(npc,"PED","WALK_CIVI",4.0,true,true,true,false,0);
    else if (!strcmp(cmdtext,"/stop",true)) ClearActorAnimations(npc);
    else if (!strcmp(cmdtext,"/move",true)) SetActorPos(npc,2493.0,-1660.0,13.35);
    else if (!strcmp(cmdtext,"/turn",true)) SetActorFacingAngle(npc,90.0);
    else if (!strcmp(cmdtext,"/protect",true)) SetActorInvulnerable(npc,true);
    else if (!strcmp(cmdtext,"/expose",true)) SetActorInvulnerable(npc,false);
    else if (!strcmp(cmdtext,"/killactor",true)) SetActorHealth(npc,0.0);
    else if (!strcmp(cmdtext,"/heal",true)) SetActorHealth(npc,100.0);
    else if (!strcmp(cmdtext,"/hide",true)) SetActorVirtualWorld(npc,1);
    else if (!strcmp(cmdtext,"/show",true)) SetActorVirtualWorld(npc,0);
    else if (!strcmp(cmdtext,"/destroy",true)) { DestroyActor(npc); npc=INVALID_ACTOR_ID; }
    else return 0;
    return 1;
}
