#pragma once

// Writes th09 data directories for tests: th09.dat, built in memory as a
// PBGZ archive, thbgm.dat and loose files.

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *name;
    const char *content;
} TH09_DATA_FILE;

// Holds a dialogue script's instruction bytes, as the file stores them,
// and its weight. A script of size 0 is left out of the file.
typedef struct {
    const uint8_t *bytes;
    size_t size;
    int32_t weight;
} TH09_DATA_MSG_SCRIPT;

// Writes th09.dat in directory, holding files.
void Th09Data_WriteArchive(
    const char *directory, const TH09_DATA_FILE *files, int32_t count);

// Writes thbgm.dat in directory: the header of th09 and then size bytes
// of pcm.
void Th09Data_WriteMusic(const char *directory, const void *pcm, size_t size);

// Writes size bytes of data as the loose file name in directory.
void Th09Data_WriteFile(
    const char *directory, const char *name, const void *data, size_t size);

// Holds the values of the SHT file that Th09Data_WriteSht writes.
#define TH09_DATA_SHT_HITBOX 4.0f
#define TH09_DATA_SHT_GRAZE 40.0f
#define TH09_DATA_SHT_NEAR 64.0f
#define TH09_DATA_SHT_SPEED 4.0f
#define TH09_DATA_SHT_SPEED_FOCUSED 2.0f
#define TH09_DATA_SHT_DAMAGE 10

// Writes the loose SHT file name in directory: two tables, each of one
// shot from the player on frame 0, straight up at 8 per frame, 8 by 8 and
// of TH09_DATA_SHT_DAMAGE.
void Th09Data_WriteSht(const char *directory, const char *name);

// Writes the loose MSG file name in directory, holding count scripts.
void Th09Data_WriteMsg(
    const char *directory, const char *name,
    const TH09_DATA_MSG_SCRIPT *scripts, int32_t count);

// Makes directory both files of the null host and mounts th09.dat into
// Host_GetFiles with Data_Mount, whose result it returns.
RESULT Th09Data_Mount(const char *directory);

// Writes the loose MSG file name in directory, holding count scripts.
void Th09Data_WriteMsg(
    const char *directory, const char *name,
    const TH09_DATA_MSG_SCRIPT *scripts, int32_t count);

// Makes directory both files of the null host, without mounting.
void Th09Data_OpenFiles(const char *directory);

// Closes the null host's files.
void Th09Data_Unmount(void);
