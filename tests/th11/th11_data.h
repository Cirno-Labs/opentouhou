#pragma once

// Writes th11 data directories for tests: th11.dat, built in memory as a
// THA1 archive with th11's keys, and loose files.

#include "core/base/result.h"
#include "core/io/reader.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *name;
    const char *content;
} TH11_DATA_FILE;

// Writes th11.dat in directory, holding files.
void Th11Data_WriteArchive(
    const char *directory, const TH11_DATA_FILE *files, int32_t count);

// Writes size bytes of data as the loose file name in directory.
void Th11Data_WriteFile(
    const char *directory, const char *name, const void *data, size_t size);

// Makes directory both files of the null host, without th11.dat.
void Th11Data_OpenFiles(const char *directory);

// Makes directory both files of the null host and mounts th11.dat into
// Host_GetFiles with Data_Mount, whose result it returns.
RESULT Th11Data_Mount(const char *directory);

// Closes the null host's files.
void Th11Data_Unmount(void);

// Opens the retail archive from TH11_DATA or RAM-only stdin, skipping
// the case when neither source is supplied.
RESULT Th11Data_OpenRetailArchive(READER *reader);

// Mounts the same retail source on the null host without writing files.
RESULT Th11Data_MountRetail(void);
