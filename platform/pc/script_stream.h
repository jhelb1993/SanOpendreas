#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum { PC_SCRIPT_MODELS = 16 };
unsigned pc_script_models(int ids[PC_SCRIPT_MODELS]);
int pc_ambient_streaming(void);
#if defined(__vita__) || defined(__3DS__)
int pc_packed_mesh_state(int id);
#endif

#ifdef __cplusplus
}
#endif
