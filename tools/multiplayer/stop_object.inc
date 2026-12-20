// Include after <open.mp>. Send a final pose with standard RPCs 45 and 46
// after RPC 122. All three messages use the same ordered channel.
#if defined _sanopendreas_stop_object
    #endinput
#endif
#define _sanopendreas_stop_object

stock bool:StopObjectSynced(objectid)
{
    new Float:x, Float:y, Float:z, Float:rx, Float:ry, Float:rz;
    if (!StopObject(objectid) || !GetObjectPos(objectid,x,y,z) ||
        !GetObjectRot(objectid,rx,ry,rz)) return false;
    return SetObjectPos(objectid,x,y,z) && SetObjectRot(objectid,rx,ry,rz);
}

stock bool:StopPlayerObjectSynced(playerid,objectid)
{
    new Float:x, Float:y, Float:z, Float:rx, Float:ry, Float:rz;
    if (!StopPlayerObject(playerid,objectid) || !GetPlayerObjectPos(playerid,objectid,x,y,z) ||
        !GetPlayerObjectRot(playerid,objectid,rx,ry,rz)) return false;
    return SetPlayerObjectPos(playerid,objectid,x,y,z) && SetPlayerObjectRot(playerid,objectid,rx,ry,rz);
}
