#include "th02/assets/loaders/data.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "midi/mmd.h"
#include "pc98/midi_override.h"
#include "pc98/zun/pf.h"

#include <stdio.h>
#include <string.h>

static const char *const m_SongPaths[MUSIC_SONG_COUNT] = {
    "stage0.m", "stage1.m", "stage2.m", "stage3.m", "stage4.m",
    "stage5.m", "boss1.m",  "boss2.m",  "boss3.m",  "boss4.m",
    "boss5.m",  "mima.m",   "op.m",     "end1.m",   "ending.m",
};

static const char *const m_DemoPaths[] = {
    "demo1.rec",
    "demo2.rec",
    "demo3.rec",
};

static RESULT M_ReadDemo(READER *const reader, DEMO_RECORD *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Reader_Result(reader));
    FAIL_IF(
        Reader_Remaining(reader) != DEMO_INPUT_COUNT * 2,
        "Invalid demo recording size");
    for (size_t i = 0; i < DEMO_INPUT_COUNT; i++) {
        out->keys[i] = Reader_ReadU16(reader);
    }
    const RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out));
    }
    return result;
}

RESULT Data_MountArchive(VFS *const files)
{
    READER reader;
    MUST(Vfs_Open(files, DATA_ARCHIVE, VFS_STREAM, &reader));
    VFS_SOURCE *source;
    MUST(Pf_Open(&reader, PF_KEY_12, DATA_ARCHIVE, &g_HeapAllocator, &source));
    Vfs_MountSource(files, "", source, 10);
    return OK;
}

RESULT Data_LoadDemos(VFS *const files, DEMO_RECORD out[3])
{
    memset(out, 0, sizeof(*out) * 3);
    RESULT result = OK;
    for (size_t i = 0; i < ARRAY_SIZE(m_DemoPaths); i++) {
        READER reader;
        result = Vfs_Open(files, m_DemoPaths[i], VFS_IN_MEMORY, &reader);
        if (!IS_OK(result)) {
            break;
        }
        result = M_ReadDemo(&reader, &out[i]);
        Reader_Close(&reader);
        if (!IS_OK(result)) {
            break;
        }
    }
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out) * 3);
    }
    return result;
}

RESULT Data_LoadMusic(
    VFS *const files, const ALLOCATOR *const allocator, MUSIC_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUSIC_ASSETS assets = {};
    for (size_t i = 0; i < MUSIC_SONG_COUNT; i++) {
        READER reader;
        RESULT result = Vfs_Open(files, m_SongPaths[i], VFS_STREAM, &reader);
        if (IS_OK(result)) {
            result = PmdData_LoadSong(&reader, allocator, &assets.songs[i]);
            Reader_Close(&reader);
        }
        if (!IS_OK(result)) {
            return Result_Prefix(result, "%s", m_SongPaths[i]);
        }
    }
    *out = assets;
    return OK;
}

// Loads path + "md", the name under which MMD finds a song's MIDI version.
static RESULT M_LoadMmd(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    MIDI_SONG **const out)
{
    char name[16];
    snprintf(name, sizeof(name), "%smd", path);
    READER reader;
    MUST(Vfs_Open(files, name, VFS_IN_MEMORY, &reader));
    const size_t size = Reader_Size(&reader);
    const uint8_t *const data = Reader_Borrow(&reader, size);
    RESULT result = Reader_Result(&reader);
    if (IS_OK(result)) {
        result = MidiMmd_Load(data, size, allocator, out);
    }
    Reader_Close(&reader);
    return Result_Prefix(result, "%s", name);
}

RESULT Data_LoadMidi(
    VFS *const files, const ALLOCATOR *const allocator, MIDI_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    RESULT result = M_LoadMmd(files, "gminit.m", allocator, &out->init);
    for (size_t i = 0; IS_OK(result) && i < MUSIC_SONG_COUNT; i++) {
        // A mod's midi/<song>.mid takes the place of the MMD song.
        result = MidiOverride_LoadSong(
            files, m_SongPaths[i], allocator, &out->songs[i]);
        if (IS_OK(result) && out->songs[i] == nullptr) {
            result =
                M_LoadMmd(files, m_SongPaths[i], allocator, &out->songs[i]);
        }
    }
    if (!IS_OK(result)) {
        Data_FreeMidi(out);
    }
    return result;
}

void Data_FreeMidi(MIDI_ASSETS *const assets)
{
    for (size_t i = 0; i < MUSIC_SONG_COUNT; i++) {
        MidiSong_Free(assets->songs[i]);
    }
    MidiSong_Free(assets->init);
    memset(assets, 0, sizeof(*assets));
}

RESULT Data_LoadEffects(
    VFS *const files, const ALLOCATOR *const allocator, PMD_EFFECTS **const out)
{
    READER reader;
    MUST(Vfs_Open(files, "huuma.efc", VFS_STREAM, &reader));
    const RESULT loaded = PmdData_LoadEffects(&reader, allocator, out);
    Reader_Close(&reader);
    return loaded;
}
