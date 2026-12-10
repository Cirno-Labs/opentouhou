#include "tests/th05/sound.h"

#include "core/base/string.h"
#include "pc98/pmd/data.h"

#include <string.h>

typedef struct {
    VFS_SOURCE base;
    uint8_t songs[3][83];
    uint8_t effects[291];
    TEST_SOUND_DATA data;
} SOUND_SOURCE;

// The opening song in both arrangements and a logo song in FM26 only.
static const char *const m_Names[] = {
    "op.m", "op.m2", "logo.m", "miko.efc", "miko.efs",
};

static void M_Word(uint8_t *const bytes, const uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    const SOUND_SOURCE *const sound = (const SOUND_SOURCE *)source;
    const bool main = Str_StartsWith(path, "main/");
    if (!main && !Str_StartsWith(path, "op/")) {
        return false;
    }
    const char *const name = strchr(path, '/') + 1;
    if (main && sound->data == TEST_SOUND_NO_MAIN_EFFECTS
        && Str_EqualIgnoreCase(name, "miko.efc")) {
        return false;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Names); i++) {
        if (Str_EqualIgnoreCase(name, m_Names[i])) {
            return true;
        }
    }
    return false;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    SOUND_SOURCE *const sound = (SOUND_SOURCE *)source;
    const char *const name = strchr(path, '/') + 1;
    if (Str_EqualIgnoreCase(name, "miko.efs")) {
        const char *const beep =
            sound->data == TEST_SOUND_BAD_BEEP ? "440" : "440 880 0 220 0 ";
        Reader_OpenBuffer(out, beep, strlen(beep), path);
    } else if (Str_EqualIgnoreCase(name, "miko.efc")) {
        Reader_OpenBuffer(out, sound->effects, sizeof(sound->effects), path);
    } else {
        const size_t index = Str_StartsWith(path, "main/") //
            ? 2
            : Str_EqualIgnoreCase(name, "op.m2") //
                ? 1
                : 0;
        Reader_OpenBuffer(
            out, sound->songs[index],
            sound->data == TEST_SOUND_BAD_SONG //
                ? 1
                : sizeof(sound->songs[index]),
            path);
    }
    return OK;
}

static void M_List(
    const VFS_SOURCE *const source, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    if (strcmp(dir, "op") != 0 && strcmp(dir, "main") != 0) {
        return;
    }
    const SOUND_SOURCE *const sound = (const SOUND_SOURCE *)source;
    for (size_t i = 0; i < ARRAY_SIZE(m_Names); i++) {
        if (strcmp(dir, "main") == 0
            && sound->data == TEST_SOUND_NO_MAIN_EFFECTS
            && strcmp(m_Names[i], "miko.efc") == 0) {
            continue;
        }
        visit(user, m_Names[i]);
    }
}

static void M_Close(VFS_SOURCE *const source)
{
    Mem_Free(source);
}

static const VFS_SOURCE_FUNCS m_Functions = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

void TestSound_MountFiles(VFS *const files, const TEST_SOUND_DATA data)
{
    SOUND_SOURCE *const sound = Mem_AllocZ(sizeof(*sound));
    sound->base.funcs = &m_Functions;
    sound->base.name = "authored sound fixtures";
    sound->data = data;
    for (size_t i = 0; i < ARRAY_SIZE(sound->songs); i++) {
        uint8_t *const song = sound->songs[i];
        for (size_t part = 0; part < 11; part++) {
            M_Word(song + 1 + part * 2, part == 6 ? 32 : 26);
        }
        M_Word(song + 23, 66);
        M_Word(song + 25, 78);
        song[27] = 0x80;
        const uint8_t code[] = {
            0xdf, 1, 0xfc, 250, 0xfd, 15, 0xf6, (uint8_t)(0x40 + i), 1, 0x80,
        };
        memcpy(song + 33, code, sizeof(code));
        M_Word(song + 75, 80);
        M_Word(song + 77, 0xfe48);
        M_Word(song + 79, 0xff00);
    }
    for (size_t id = 0; id < PMD_EFFECT_COUNT; id++) {
        M_Word(sound->effects + id * 2, 256);
    }
    const uint8_t effect[] = { 0xff, 0, 0xfd, 127, 0x40, 255, 0x80 };
    memcpy(sound->effects + 256, effect, sizeof(effect));
    M_Word(sound->effects + 254, 263);
    memset(sound->effects + 264, 1, 4);
    memset(sound->effects + 272, 31, 4);
    memset(sound->effects + 284, 15, 4);
    sound->effects[288] = 7;
    M_Word(sound->effects + 289, 0xff00);
    Vfs_MountSource(files, "", &sound->base, 0);
}

VFS *TestSound_CreateFiles(const TEST_SOUND_DATA data)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    TestSound_MountFiles(files, data);
    return files;
}
