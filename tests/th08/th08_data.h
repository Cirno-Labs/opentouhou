#pragma once

// Writes th08 data directories for tests: th08.dat, built in memory as a
// PBGZ archive, thbgm.dat and loose files.

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *name;
    const char *content;
} TH08_DATA_FILE;

// Holds one shot of an SHT file as the file stores it.
typedef struct {
    int16_t interval;
    int16_t phase;
    float offset_x;
    float offset_y;
    float size_x;
    float size_y;
    float angle;
    float speed;
    int16_t damage;
    int16_t side;
    int16_t option;
    int16_t kind;
    int16_t script;
    int16_t sound;
    uint32_t fire;
    uint32_t move;
    uint32_t draw;
    uint32_t hit;
} TH08_SHT_SHOT;

typedef struct {
    int32_t max_power;
    int32_t count;
    const TH08_SHT_SHOT *shots;
} TH08_SHT_TABLE;

// Holds an SHT file: its header floats from +0xc in file order, the unused
// word at +0x20 included, then its tables.
typedef struct {
    float bombs;
    int32_t bomb_window;
    float floats[11];
    int32_t table_count;
    const TH08_SHT_TABLE *tables;
} TH08_SHT;

// Writes th08.dat in directory, holding files.
void Th08Data_WriteArchive(
    const char *directory, const TH08_DATA_FILE *files, int32_t count);

// Writes thbgm.dat in directory: the header of 1.00 and then size bytes
// of pcm.
void Th08Data_WriteMusic(const char *directory, const void *pcm, size_t size);

// Writes size bytes of data as the loose file name in directory.
void Th08Data_WriteFile(
    const char *directory, const char *name, const void *data, size_t size);

// Makes directory both files of the null host and mounts th08.dat into
// Host_GetFiles with Data_Mount, whose result it returns.
RESULT Th08Data_Mount(const char *directory);

// Makes directory both files of the null host, without mounting.
void Th08Data_OpenFiles(const char *directory);

// Drops the patches of Data_SetPatches and closes the null host's files.
void Th08Data_Unmount(void);

// Returns sht as SHT bytes, which Mem_Free releases, and sets *size. Each
// table's shots follow the table entries, closed by a shot of interval -1.
uint8_t *Th08Data_BuildSht(const TH08_SHT *sht, size_t *size);
