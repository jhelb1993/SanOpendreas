#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void pc_request_save(void);
#ifdef __cplusplus
}
namespace checkpoints {
void directory(const char* root);
void browse(bool saving);
bool input(unsigned keys);
void draw(float width);
void touch(unsigned slot);
bool active();
bool step(unsigned ms);
void startup();
void reset();
bool write(int slot);
bool load(int slot);
}
#endif
