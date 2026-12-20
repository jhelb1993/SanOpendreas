#include <open.mp>
new truck, trailer;
const TestRows = 29;
new TestActions[][][] = {
    {"Drive sedan", "/sedan"},
    {"Tow truck", "/tow"},
    {"Detach trailer", "/detach"},
    {"Attach trailer", "/attach"},
    {"Bus passengers", "/busentry"},
    {"Coach passengers", "/coachentry"},
    {"Van rear seats", "/vanentry"},
    {"Motorcycle entry", "/bikeentry"},
    {"Motorcycle driver", "/bikerider"},
    {"Motorcycle passenger", "/bikeback"},
    {"Boat entry", "/boatentry"},
    {"Plane entry", "/planeentry"},
    {"Helicopter entry", "/helientry"},
    {"Lock", "/lock"},
    {"Unlock", "/unlock"},
    {"Engine off", "/off"},
    {"Engine on", "/on"},
    {"Lights on", "/lights"},
    {"Alarm", "/alarm"},
    {"Open windows", "/windows"},
    {"Driver window only", "/driverwindow"},
    {"Close windows", "/glass"},
    {"Mark for me", "/mark"},
    {"Remove marker", "/unmark"},
    {"Siren on", "/siren"},
    {"Signals off", "/quiet"},
    {"Open doors", "/doors"},
    {"Close doors", "/shut"},
    {"Damage", "/damage"},
    {"Repair", "/repair"},
    {"Window camera", "/sidecam"},
    {"Light camera", "/beamcam"},
    {"Reset camera", "/resetcam"},
    {"Sunset", "/sunset"},
    {"Rain", "/rain"},
    {"Fog", "/fog"},
    {"Sandstorm", "/sand"},
    {"Moonlight", "/night"},
    {"Clear noon", "/noon"},
    {"Run clock", "/clockon"},
    {"Pause clock", "/clockoff"},
    {"Single pistol", "/solo"},
    {"Dual pistols", "/pair"},
    {"Drive-by Uzi", "/driveby"},
    {"Cycle Deagle skill", "/deskill"},
    {"Vehicle surfing", "/surf"},
    {"Watch player", "/watchped"},
    {"Watch Infernus", "/watchcar"},
    {"Fixed camera", "/watchfixed"},
    {"Side camera", "/watchside"},
    {"Camera path", "/watchpath"},
    {"Stop watching", "/watchoff"},
    {"Physical flags", "/physics"},
    {"Burn sedan (driver)", "/burncar"},
    {"Wreck sedan (passenger)", "/wreckcar"},
    {"Drive Infernus", "/jackdriver"},
    {"Engine smoke", "/smoke"},
    {"Close", "/"}
};
#include "mp_test_menu.inc"
public OnPlayerClickTextDraw(playerid,Text:clickedid) {
    return TestClick(playerid,clickedid);
}
main() {}
public OnGameModeInit() {
 CreateTestMenu();
 AddPlayerClass(0,2495.0,-1663.5,13.25,0.0,WEAPON_KNIFE,1,WEAPON_GRENADE,3,WEAPON_COLT45,17);
 CreateVehicle(411,2496.45,-1663.5,13.1,0.0,3,1,-1,true);
 CreateVehicle(522,2490.0,-1658.0,13.0,0.0,6,6,-1);
 CreateVehicle(560,2500.0,-1656.0,13.1,90.0,2,2,-1);
 CreateVehicle(411,2486.0,-1660.0,13.1,90.0,1,1,-1);
 truck=CreateVehicle(403,2504.0,-1661.0,13.6,0.0,3,1,-1);
 trailer=CreateVehicle(435,2504.0,-1671.0,13.6,0.0,1,1,-1);
 CreateVehicle(446,780.0,-2220.0,0.0,0.0,3,1,-1);
 CreateVehicle(593,1685.0,-2330.0,13.85,0.0,3,1,-1);
 CreateVehicle(487,1710.0,-2330.0,13.85,0.0,3,1,-1);
 CreateVehicle(431,1730.0,-2330.0,13.85,0.0,3,1,-1);
 CreateVehicle(437,1750.0,-2330.0,13.85,0.0,3,1,-1);
 CreateVehicle(413,1770.0,-2330.0,13.85,0.0,3,1,-1);
 return 1;
}
public OnClientCheckResponse(playerid, actionid, memaddr, retndata) {
 if (actionid==2) {
  printf("Physical flags %08x result %d",memaddr,retndata);
  SendClientMessage(playerid,-1,"Physical flags %08x",memaddr);
 }
 return 1;
}
public OnPlayerCommandText(playerid,cmdtext[]) {
 if (!strcmp(cmdtext,"/physics")) {
  SendClientCheck(playerid,2,0,0,4);
  return 1;
 }
 if (TestMenu(playerid,cmdtext)) return 1;
 if (!strcmp(cmdtext,"/watchoff")) {
  TogglePlayerSpectating(playerid,false);
  return 1;
 }
 if (!strcmp(cmdtext,"/watchped")) {
  for (new i=0;i<MAX_PLAYERS;i++) if (i!=playerid && IsPlayerConnected(i)) {
   TogglePlayerSpectating(playerid,true);
   PlayerSpectatePlayer(playerid,i,SPECTATE_MODE_NORMAL);
   return 1;
  }
  return SendClientMessage(playerid,-1,"Join with another player first.");
 }
 if (!strcmp(cmdtext,"/watchcar") || !strcmp(cmdtext,"/watchside") || !strcmp(cmdtext,"/watchfixed")) {
  TogglePlayerSpectating(playerid,true);
  PlayerSpectateVehicle(playerid,1,!strcmp(cmdtext,"/watchcar") ? SPECTATE_MODE_NORMAL :
      !strcmp(cmdtext,"/watchside") ? SPECTATE_MODE_SIDE : SPECTATE_MODE_FIXED);
  return 1;
 }
 if (!strcmp(cmdtext,"/watchpath")) {
  TogglePlayerSpectating(playerid,true);
  InterpolateCameraPos(playerid,2485.0,-1669.0,16.0,2493.0,-1669.0,18.0,1000,CAMERA_MOVE);
  InterpolateCameraLookAt(playerid,2495.0,-1663.0,13.0,2497.0,-1663.0,13.0,1000,CAMERA_MOVE);
  return 1;
 }
 if (!strcmp(cmdtext,"/surf")) {
  if (IsPlayerInAnyVehicle(playerid)) return SendClientMessage(playerid,-1,"Exit first.");
  new Float:sx,Float:sy,Float:sz;
  GetVehiclePos(1,sx,sy,sz);
  SetPlayerPos(playerid,sx,sy,sz+2.3);
  GivePlayerWeapon(playerid,WEAPON_COLT45,50);
  SetPlayerArmedWeapon(playerid,WEAPON_COLT45);
  return 1;
 }
 if (!strcmp(cmdtext,"/deskill")) {
  static next[MAX_PLAYERS];
  new level=next[playerid];
  SetPlayerSkillLevel(playerid,WEAPONSKILL_DESERT_EAGLE,level);
  GivePlayerWeapon(playerid,WEAPON_DEAGLE,14);
  SetPlayerArmedWeapon(playerid,WEAPON_DEAGLE);
  SendClientMessage(playerid,-1,"Desert Eagle skill %d",level);
  next[playerid]=level==0 ? 200 : level==200 ? 999 : 0;
  return 1;
 }
 if (!strcmp(cmdtext,"/driveby")) {
  GivePlayerWeapon(playerid,WEAPON_UZI,120);
  SetPlayerArmedWeapon(playerid,WEAPON_COLT45);
  return 1;
 }
 if (!strcmp(cmdtext,"/solo") || !strcmp(cmdtext,"/pair")) {
  GivePlayerWeapon(playerid,WEAPON_COLT45,17);
  SetPlayerSkillLevel(playerid,WEAPONSKILL_PISTOL,!strcmp(cmdtext,"/solo") ? 500 : 1000);
  SetPlayerArmedWeapon(playerid,WEAPON_COLT45);
  return 1;
 }
 new v=GetPlayerVehicleID(playerid);
 if (!v) v=1;
 new engine, lights, alarm, doors, bonnet, boot, objective;
 GetVehicleParamsEx(v,engine,lights,alarm,doors,bonnet,boot,objective);
 if (!strcmp(cmdtext,"/clockon") || !strcmp(cmdtext,"/clockoff")) {
  TogglePlayerClock(playerid,!strcmp(cmdtext,"/clockon"));
  return 1;
 }
 if (!strcmp(cmdtext,"/sunset") || !strcmp(cmdtext,"/rain") || !strcmp(cmdtext,"/fog") ||
     !strcmp(cmdtext,"/night") || !strcmp(cmdtext,"/sand") || !strcmp(cmdtext,"/noon")) {
  new sky=1,hour=12,minute=0;
  if (!strcmp(cmdtext,"/sunset")) { sky=0; hour=18; minute=30; }
  if (!strcmp(cmdtext,"/night")) hour=0;
  if (!strcmp(cmdtext,"/rain")) sky=8;
  if (!strcmp(cmdtext,"/fog")) sky=9;
  if (!strcmp(cmdtext,"/sand")) sky=19;
  SetPlayerWeather(playerid,sky);
  SetPlayerTime(playerid,hour,minute);
  if (hour==12 && sky==1) SetCameraBehindPlayer(playerid);
  else {
   SetPlayerCameraPos(playerid,2506,-1663,36);
   SetPlayerCameraLookAt(playerid,2476,-1733,36,CAMERA_CUT);
  }
  return 1;
 }
 if (!strcmp(cmdtext,"/sidecam") || !strcmp(cmdtext,"/beamcam")) {
  new Float:x,Float:y,Float:z,Float:angle;
  GetVehiclePos(v,x,y,z);
  GetVehicleZAngle(v,angle);
  new Float:s=floatsin(angle,degrees), Float:c=floatcos(angle,degrees);
  if (!strcmp(cmdtext,"/sidecam")) {
   SetPlayerCameraPos(playerid,x-5*c,y-5*s,z+1);
   SetPlayerCameraLookAt(playerid,x,y,z+1,CAMERA_CUT);
  } else {
   SetPlayerTime(playerid,0,0);
   SetPlayerCameraPos(playerid,x+3*s,y-3*c,z+5);
   SetPlayerCameraLookAt(playerid,x-7*s,y+7*c,z-0.2,CAMERA_CUT);
  }
 } else if (!strcmp(cmdtext,"/resetcam")) { SetPlayerTime(playerid,12,0); SetCameraBehindPlayer(playerid); }
 else if (!strcmp(cmdtext,"/lock")) SetVehicleParamsEx(v,engine,lights,alarm,1,bonnet,boot,objective);
 else if (!strcmp(cmdtext,"/unlock")) SetVehicleParamsEx(v,engine,lights,alarm,0,bonnet,boot,objective);
 else if (!strcmp(cmdtext,"/off")) SetVehicleParamsEx(v,0,lights,alarm,doors,bonnet,boot,objective);
 else if (!strcmp(cmdtext,"/on")) SetVehicleParamsEx(v,1,lights,alarm,doors,bonnet,boot,objective);
 else if (!strcmp(cmdtext,"/lights")) SetVehicleParamsEx(v,engine,1,alarm,doors,bonnet,boot,objective);
 else if (!strcmp(cmdtext,"/windows")) SetVehicleParamsCarWindows(v,0,0,0,0);
 else if (!strcmp(cmdtext,"/driverwindow")) SetVehicleParamsCarWindows(v,0,1,1,1);
 else if (!strcmp(cmdtext,"/glass")) SetVehicleParamsCarWindows(v,1,1,1,1);
 else if (!strcmp(cmdtext,"/mark")) SetVehicleParamsForPlayer(v,playerid,1,doors);
 else if (!strcmp(cmdtext,"/unmark")) SetVehicleParamsEx(v,engine,lights,alarm,doors,bonnet,boot,0);
 else if (!strcmp(cmdtext,"/alarm")) SetVehicleParamsEx(v,engine,lights,1,doors,bonnet,boot,objective);
 else if (!strcmp(cmdtext,"/siren")) SetVehicleParamsSirenState(v,true);
 else if (!strcmp(cmdtext,"/quiet")) {
  SetVehicleParamsSirenState(v,false);
  SetVehicleParamsEx(v,engine,0,0,doors,bonnet,boot,objective);
 } else if (!strcmp(cmdtext,"/doors") || !strcmp(cmdtext,"/shut")) {
  new opened=!strcmp(cmdtext,"/doors");
  SetVehicleParamsEx(v,engine,lights,alarm,doors,opened,opened,objective);
  SetVehicleParamsCarDoors(v,opened,opened,opened,opened);
 } else if (!strcmp(cmdtext,"/damage")) {
  SetVehicleHealth(v,640.0);
  UpdateVehicleDamageStatus(v,VEHICLE_PANEL_STATUS:0x100001,
      VEHICLE_DOOR_STATUS_FRONT_RIGHT_MISSING | VEHICLE_DOOR_STATUS_BONNET_DAMAGED,
      VEHICLE_LIGHT_STATUS_FRONT_LEFT_BROKEN,VEHICLE_TYRE_STATUS_FRONT_LEFT_POPPED);
 } else if (!strcmp(cmdtext,"/repair")) RepairVehicle(v);
 else if (!strcmp(cmdtext,"/tow")) {
  PutPlayerInVehicle(playerid,truck,0);
  AttachTrailerToVehicle(trailer,truck);
 } else if (!strcmp(cmdtext,"/detach")) DetachTrailerFromVehicle(truck);
 else if (!strcmp(cmdtext,"/attach")) AttachTrailerToVehicle(trailer,truck);
 else if (!strcmp(cmdtext,"/burncar") || !strcmp(cmdtext,"/wreckcar")) {
  new seat = !strcmp(cmdtext,"/wreckcar");
  RepairVehicle(3);
  PutPlayerInVehicle(playerid,3,seat);
  SetPlayerArmour(playerid,100.0);
  SetVehicleHealth(3,seat ? 0.0 : 125.0);
 }
 else if (!strcmp(cmdtext,"/bikerider")) PutPlayerInVehicle(playerid,2,0);
 else if (!strcmp(cmdtext,"/bikeback")) PutPlayerInVehicle(playerid,2,1);
 else if (!strcmp(cmdtext,"/jackdriver")) PutPlayerInVehicle(playerid,1,0);
 else if (!strcmp(cmdtext,"/smoke")) SetVehicleHealth(1,350.0);
 else if (!strcmp(cmdtext,"/observeimpact")) SetPlayerPos(playerid,2475,-1663,13.3);
 else if (!strcmp(cmdtext,"/sedan")) PutPlayerInVehicle(playerid,3,0);
 else if (!strcmp(cmdtext,"/vanentry")) SetPlayerPos(playerid,1771.6,-2330.0,13.7);
 else if (!strcmp(cmdtext,"/busentry")) SetPlayerPos(playerid,1731.8,-2324.93,13.7);
 else if (!strcmp(cmdtext,"/coachentry")) SetPlayerPos(playerid,1752.12,-2327.73,13.7);
 else if (!strcmp(cmdtext,"/bikeentry")) SetPlayerPos(playerid,2489.0,-1658.0,13.4);
 else if (!strcmp(cmdtext,"/boatentry")) SetPlayerPos(playerid,777.7,-2220.5,0.0);
 else if (!strcmp(cmdtext,"/planeentry")) SetPlayerPos(playerid,1683.5,-2330.0,13.7);
 else if (!strcmp(cmdtext,"/helientry")) SetPlayerPos(playerid,1708.5,-2330.0,13.7);
 else return 0;
 return 1;
}
public OnVehicleDamageStatusUpdate(vehicleid,playerid) {
 new VEHICLE_PANEL_STATUS:panels, VEHICLE_DOOR_STATUS:doors, VEHICLE_LIGHT_STATUS:lights, VEHICLE_TYRE_STATUS:tyres;
 GetVehicleDamageStatus(vehicleid,panels,doors,lights,tyres);
 printf("DAMAGE %d %d %x %x %x %x",vehicleid,playerid,panels,doors,lights,tyres);
 return 1;
}
public OnTrailerUpdate(playerid,vehicleid) {
 static last;
 if (GetTickCount()-last>500) {
  printf("TRAILER %d %d",playerid,vehicleid);
  last=GetTickCount();
 }
 return 1;
}
public OnUnoccupiedVehicleUpdate(vehicleid,playerid,passenger_seat,Float:new_x,Float:new_y,Float:new_z,Float:vel_x,Float:vel_y,Float:vel_z) {
 printf("LOOSE %d %d %f %f seat=%d velocity=%f,%f",playerid,vehicleid,new_x,new_y,passenger_seat,vel_x,vel_y);
 return 1;
}
public OnPlayerSpawn(playerid) {
 TestMenuHint(playerid);
 GivePlayerWeapon(playerid,WEAPON_KNIFE,1);
 GivePlayerWeapon(playerid,WEAPON_GRENADE,3);
 GivePlayerWeapon(playerid,WEAPON_COLT45,17);
 return 1;
}
public OnPlayerUpdate(playerid) {
 if (GetPlayerState(playerid)==PLAYER_STATE_SPECTATING) {
  new KEY:keys,KEY:ud,KEY:lr;
  GetPlayerKeys(playerid,keys,ud,lr);
  if ((keys & KEY_JUMP) && _:ud==64 && (_:lr & 65535)==65408)
   print("SPECTATOR INPUT OK");
 }
 return 1;
}
public OnPlayerStateChange(playerid,PLAYER_STATE:newstate,PLAYER_STATE:oldstate) {
 printf("STATE %d %d -> %d",playerid,oldstate,newstate);
 return 1;
}
public OnPlayerGiveDamage(playerid, damagedid, Float:amount, WEAPON:weaponid, bodypart) {
 printf("GIVE %d -> %d weapon %d amount %f",playerid,damagedid,_:weaponid,amount);
 return 1;
}
public OnPlayerTakeDamage(playerid, issuerid, Float:amount, WEAPON:weaponid, bodypart) {
 printf("TAKE %d -> %d weapon %d amount %f",issuerid,playerid,_:weaponid,amount);
 return 1;
}
