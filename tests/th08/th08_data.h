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
