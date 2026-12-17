#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
void *world_records(size_t count, size_t size);
void world_release(void *records);
#ifdef __cplusplus
}
#endif
