#pragma once

#ifdef __cplusplus
namespace pc_ped {
bool canDismiss(int actor);
int recruitLimit();
}
extern "C"
#endif
void pc_group_input(int call, int wait, float yaw);
