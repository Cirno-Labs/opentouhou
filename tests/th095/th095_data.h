#pragma once

// Writes th095 data directories for tests: th095.dat, built in memory as a
// THA1 archive with th095's keys, and loose files.

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *name;
    const char *content;
} TH095_DATA_FILE;

// Writes th095.dat in directory, holding files.
void Th095Data_WriteArchive(
    const char *directory, const TH095_DATA_FILE *files, int32_t count);

// Writes size bytes of data as the loose file name in directory.
void Th095Data_WriteFile(
    const char *directory, const char *name, const void *data, size_t size);

// Makes directory both files of the null host, without th095.dat.
void Th095Data_OpenFiles(const char *directory);

// Makes directory both files of the null host and mounts th095.dat into
// Host_GetFiles with Data_Mount, whose result it returns.
RESULT Th095Data_Mount(const char *directory);

// Closes the null host's files.
void Th095Data_Unmount(void);
