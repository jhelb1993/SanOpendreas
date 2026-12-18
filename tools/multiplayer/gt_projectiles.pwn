// Optional open.mp side script for clients supporting GTG1.
// Compile with USE_COLANDREAS defined for map triangle collisions.
#include <open.mp>
#if defined USE_COLANDREAS
    #include <colandreas>
#endif

#define CHANNEL (0x47545000)
#define POOL (32)
enum Shot {
    serial, owner, world, interior, start, tick, lastSent,
    Float:px, Float:py, Float:pz, Float:vx, Float:vy, Float:vz, Float:floorZ
}
new shots[POOL][Shot], sequence, timerId;
new bool:subscribed[MAX_PLAYERS], bool:held[MAX_PLAYERS], lastFire[MAX_PLAYERS];

forward AdvanceGrenades();
public OnFilterScriptInit() {
    #if defined USE_COLANDREAS
        CA_Init();
    #endif
    timerId=SetTimer("AdvanceGrenades", 50, true);
    return 1;
}
public OnFilterScriptExit() {
    KillTimer(timerId);
    return 1;
}
public OnPlayerConnect(playerid) {
    held[playerid]=subscribed[playerid]=false;
    lastFire[playerid]=GetTickCount()-1000;
    return 1;
}
public OnPlayerSpawn(playerid) {
    if (!subscribed[playerid]) SendClientMessage(playerid,CHANNEL,"GT projectiles v1");
    return 1;
}
public OnPlayerDisconnect(playerid, reason) {
    subscribed[playerid]=false;
    for (new i=0;i<POOL;i++) if (shots[i][owner]==playerid) shots[i][serial]=0;
    return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
    if (strcmp(cmdtext,"/gtprojectiles",true)) return 0;
    subscribed[playerid]=true;
    return 1;
}
public OnPlayerUpdate(playerid) {
    new KEY:keys,ud,lr;
    GetPlayerKeys(playerid,keys,ud,lr);
    new bool:fire=(keys & KEY_FIRE)!=KEY:0 && GetPlayerWeapon(playerid)==WEAPON_GRENADE &&
        GetPlayerState(playerid)==PLAYER_STATE_ONFOOT && GetPlayerAnimationIndex(playerid)!=644;
    new bool:launch=fire && !held[playerid];
    held[playerid]=fire;
    new now=GetTickCount();
    if (!launch || now-lastFire[playerid]<550) return 1;
    for (new i=0;i<POOL;i++) if (!shots[i][serial]) {
        new Float:x,Float:y,Float:z;
        GetPlayerCameraFrontVector(playerid,x,y,z);
        new Float:n=floatsqroot(x*x+y*y+z*z);
        if (!(n>0.5 && n<1.5)) return 1;
        lastFire[playerid]=now;
        if (++sequence>999999) sequence=1;
        shots[i][serial]=sequence;
        shots[i][owner]=playerid;
        shots[i][world]=GetPlayerVirtualWorld(playerid);
        shots[i][interior]=GetPlayerInterior(playerid);
        shots[i][start]=now;
        shots[i][tick]=0;
        shots[i][lastSent]=-6;
        GetPlayerPos(playerid,shots[i][px],shots[i][py],shots[i][pz]);
        shots[i][floorZ]=shots[i][pz]-0.815;
        shots[i][pz]+=0.35;
        shots[i][vx]=15*x/n;
        shots[i][vy]=15*y/n;
        shots[i][vz]=5+15*z/n;
        break;
    }
    return 1;
}
static StepShot(s[Shot]) {
    if (++s[tick]>141 || (s[vx]==0 && s[vy]==0 && s[vz]==0)) return;
    s[vz]-=9.81/60;
    new Float:x=s[px]+s[vx]/60,Float:y=s[py]+s[vy]/60,Float:z=s[pz]+s[vz]/60;
    #if defined USE_COLANDREAS
        new Float:hx,Float:hy,Float:hz,Float:nx,Float:ny,Float:nz;
        if (CA_RayCastLineNormal(s[px],s[py],s[pz],x,y,z-0.085,hx,hy,hz,nx,ny,nz)) {
            new Float:dot=nx*s[vx]+ny*s[vy]+nz*s[vz];
            if (dot>0) { nx=-nx; ny=-ny; nz=-nz; dot=-dot; }
            x=hx+nx*0.09; y=hy+ny*0.09; z=hz+nz*0.09;
            s[vx]=0.53*s[vx]-0.88*dot*nx;
            s[vy]=0.53*s[vy]-0.88*dot*ny;
            s[vz]=0.53*s[vz]-0.88*dot*nz;
        }
    #else
        if (z<=s[floorZ]) {
            z=s[floorZ];
            s[vz]*=-0.35; s[vx]*=0.53; s[vy]*=0.53;
        }
    #endif
    if (floatabs(s[vz])<0.6 && s[vx]*s[vx]+s[vy]*s[vy]<0.64 && z<=s[floorZ]+0.1)
        s[vx]=s[vy]=s[vz]=0.0;
    s[px]=x; s[py]=y; s[pz]=z;
}
public AdvanceGrenades() {
    new now=GetTickCount(),maxid=GetMaxPlayers()-1;
    for (new i=0;i<POOL;i++) if (shots[i][serial]) {
        new end=min(150,(now-shots[i][start])*60/1000);
        while (shots[i][tick]<end) StepShot(shots[i]);
        if (end<150 && end-shots[i][lastSent]<6) continue;
        shots[i][lastSent]=end;
        new msg[120];
        format(msg,sizeof msg,"@GTG1 %d %d %d %d %d %d %d %d %d",
            shots[i][owner],shots[i][serial],end,
            floatround(shots[i][px]*100),floatround(shots[i][py]*100),floatround(shots[i][pz]*100),
            floatround(shots[i][vx]*100),floatround(shots[i][vy]*100),floatround(shots[i][vz]*100));
        for (new p=0;p<=maxid;p++) if (subscribed[p] &&
            GetPlayerVirtualWorld(p)==shots[i][world] && GetPlayerInterior(p)==shots[i][interior] &&
            IsPlayerInRangeOfPoint(p,120.0,shots[i][px],shots[i][py],shots[i][pz]))
            SendClientMessage(p,CHANNEL,msg);
        if (end==150) shots[i][serial]=0;
    }
    return 1;
}
