#pragma once

// Loads ENEDAT formations and their bounded enemy-bytecode spans. The
// shared byte storage comes from allocator; an invalid file leaves no spans.

#include "core/io/reader.h"

typedef struct {
    const uint8_t *data;
    uint8_t size;
} ENEMY_SCRIPT;

typedef struct {
    ENEMY_SCRIPT scripts[16];
    uint8_t count;
} FORMATION;

typedef struct {
    FORMATION items[24];
    uint8_t count;
    const uint8_t *storage;
    uint16_t storage_size;
} FORMATIONS;

RESULT Scripts_LoadFormations(
    READER *reader, const ALLOCATOR *allocator, FORMATIONS *out);

void Scripts_FreeFormations(FORMATIONS *formations, const ALLOCATOR *allocator);
