#pragma once

// Writes th10 data directories for tests: th10.dat, built in memory as a
// THA1 archive with th10's keys, and loose files.

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *name;
    const char *content;
} TH10_DATA_FILE;

// Writes th10.dat in directory, holding files.
void Th10Data_WriteArchive(
    const char *directory, const TH10_DATA_FILE *files, int32_t count);

// Writes size bytes of data as the loose file name in directory.
void Th10Data_WriteFile(
    const char *directory, const char *name, const void *data, size_t size);

// Makes directory both files of the null host, without th10.dat.
void Th10Data_OpenFiles(const char *directory);

// Makes directory both files of the null host and mounts th10.dat into
// Host_GetFiles with Data_Mount, whose result it returns.
RESULT Th10Data_Mount(const char *directory);

// Closes the null host's files.
void Th10Data_Unmount(void);
