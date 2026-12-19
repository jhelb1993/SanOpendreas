#pragma once
#include "worldcol.h"

const uint8_t *dff_collision_chunk(const uint8_t *data, size_t length, size_t *size);
int worldcol_parse_server(const uint8_t *source, size_t length, worldcol_entry *out);
