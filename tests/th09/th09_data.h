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

// Writes th09.dat in directory, holding files.
void Th09Data_WriteArchive(
    const char *directory, const TH09_DATA_FILE *files, int32_t count);

// Writes thbgm.dat in directory: the header of th09 and then size bytes
// of pcm.
void Th09Data_WriteMusic(const char *directory, const void *pcm, size_t size);

// Writes size bytes of data as the loose file name in directory.
void Th09Data_WriteFile(
    const char *directory, const char *name, const void *data, size_t size);

// Makes directory both files of the null host and mounts th09.dat into
// Host_GetFiles with Data_Mount, whose result it returns.
RESULT Th09Data_Mount(const char *directory);

// Makes directory both files of the null host, without mounting.
void Th09Data_OpenFiles(const char *directory);

// Drops the patches of Data_SetPatches and closes the null host's files.
void Th09Data_Unmount(void);
