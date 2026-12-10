#pragma once

#include "core/vfs.h"

typedef enum {
    TEST_SOUND_VALID,
    TEST_SOUND_BAD_SONG,
    TEST_SOUND_BAD_BEEP,
    TEST_SOUND_NO_MAIN_EFFECTS,
} TEST_SOUND_DATA;

VFS *TestSound_CreateFiles(TEST_SOUND_DATA data);
void TestSound_MountFiles(VFS *files, TEST_SOUND_DATA data);
