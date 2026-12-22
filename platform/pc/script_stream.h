#pragma once

#ifdef __cplusplus
namespace pc_ped {
bool definedPed(int id);
void specialName(int slot,const char* name);
bool specialLoaded(int slot);
void resetSpecials();
}
extern "C" {
#endif

enum { PC_SCRIPT_MODELS = 16, PC_SCENE_MODELS = 12 };
int pc_scene_scan(float* x,float* y);
void pc_scene_offer(int model,int area,float x,float y,float z);
unsigned pc_scene_models(int ids[PC_SCENE_MODELS]);
unsigned pc_script_models(int ids[PC_SCRIPT_MODELS]);
int pc_ambient_streaming(void);
// Tag DFFs contain the rival and Grove materials on overlapping faces.
int pc_tag_layer(float x,float y,float z);
static inline int pc_tag_model(int model) { return model==1490 || (model>=1524 && model<=1531); }
#if defined(__vita__) || defined(__3DS__)
int pc_packed_mesh_state(int id);
#endif

#ifdef __cplusplus
}
#endif
