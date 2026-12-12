#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/data.h"
#include "th08/effect_pool.h"
#include "th08/enemy.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/sound.h"

#include "core/archive.h"
#include "core/audio.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/patch.h"
#include "core/vfs.h"
#include "stg/pbgz.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };

static bool M_ReadsAs(READER *const reader, const char *const expected)
{
    const size_t size = Reader_Size(reader);
    char *const buffer = Mem_Alloc(size + 1);
    Reader_ReadBytes(reader, buffer, size);
    buffer[size] = '\0';
    const bool matches = strcmp(buffer, expected) == 0;
    Mem_Free(buffer);
    return matches && Result_Ignore(Reader_Result(reader));
}

// Returns the folder of the retail data that $TH08_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH08_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH08_DATA names no folder of th08 1.00d");
    }
    return dir;
}

TEST(the_data_files_are_th08_dat_and_thbgm_dat)
{
    CHECK_EQ_INT(DATA_ARCHIVE_COUNT, 2);
    CHECK_EQ_STR(g_DataArchives[0], "th08.dat");
    CHECK_EQ_STR(g_DataArchives[1], "thbgm.dat");
}

TEST(loads_an_archive_file_by_its_name_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("loads");
    const TH08_DATA_FILE files[] = {
        m_Version,
        { "text.anm", "from-archive" },
    };
    Th08Data_WriteArchive(directory, files, 2);
    Th08Data_WriteMusic(directory, nullptr, 0);
    Th08Data_WriteFile(directory, "loose.dat", "from-loose", 10);

    CHECK(Result_Log(Th08Data_Mount(directory), LOG_LEVEL_ERROR));

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "data/text.anm", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-archive"));
    Reader_Close(&reader);

    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "loose.dat", VFS_STREAM, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-loose"));
    Reader_Close(&reader);

    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_file_wins_over_a_loose_file_of_the_same_name)
{
    char *const directory = TestDir_Prepare("archive_wins");
    const TH08_DATA_FILE files[] = {
        m_Version,
        { "same.txt", "archive-version" },
    };
    Th08Data_WriteArchive(directory, files, 2);
    Th08Data_WriteMusic(directory, nullptr, 0);
    Th08Data_WriteFile(directory, "same.txt", "loose-version", 13);

    CHECK(Result_Log(Th08Data_Mount(directory), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "same.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "archive-version"));
    Reader_Close(&reader);

    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_archive_fails_naming_it)
{
    char *const directory = TestDir_Prepare("missing_archive");
    const RESULT result = Th08Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th08.dat") != nullptr);
    Result_Ignore(result);
    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_without_the_version_file_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_version");
    const TH08_DATA_FILE file = { "th08_0100c.ver", "0100c" };
    Th08Data_WriteArchive(directory, &file, 1);

    const RESULT result = Th08Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th08_0100d.ver") != nullptr);
    Result_Ignore(result);
    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_thbgm_dat_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_music");
    Th08Data_WriteArchive(directory, &m_Version, 1);
    const RESULT result = Th08Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "thbgm.dat") != nullptr);
    Result_Ignore(result);
    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(a_thbgm_dat_of_another_version_fails)
{
    char *const directory = TestDir_Prepare("other_music");
    Th08Data_WriteArchive(directory, &m_Version, 1);
    const uint8_t headers[][16] = {
        { 'Z', 'W', 'A', 'V', 2, 0, 0, 0, 0, 8, 0, 0 },
        { 'Z', 'W', 'A', 'V', 1, 0, 0, 0, 0, 7, 0, 0 },
        { 'Z', 'W', 'A', 'X', 1, 0, 0, 0, 0, 8, 0, 0 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(headers); i++) {
        Th08Data_WriteFile(directory, "thbgm.dat", headers[i], 16);
        const RESULT result = Th08Data_Mount(directory);
        CHECK(!IS_OK(result));
        CHECK(strstr(result.message, "thbgm.dat") != nullptr);
        Result_Ignore(result);
        Th08Data_Unmount();
    }
    Th08Data_WriteFile(directory, "thbgm.dat", "ZWAV", 4);
    CHECK(!Result_Ignore(Th08Data_Mount(directory)));
    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(files_are_classified_by_their_name)
{
    static const char *const gameplay[] = {
        "data/ecldata1.ecl", "data/stage7.std", "data/ply00a.sht",
        "data/msg8.dat",     "ecldata1.ecl",
    };
    for (size_t i = 0; i < ARRAY_SIZE(gameplay); i++) {
        CHECK_EQ_INT(g_PatchGame.classify(gameplay[i]), PATCH_FILE_GAMEPLAY);
    }
    static const char *const data[] = {
        "data/front.anm",      "data/text.anm",    "data/title01.anm",
        "data/result00.anm",   "data/music00.anm", "data/staff01.anm",
        "data/th08_0100d.ver",
    };
    for (size_t i = 0; i < ARRAY_SIZE(data); i++) {
        CHECK_EQ_INT(g_PatchGame.classify(data[i]), PATCH_FILE_DATA);
    }
    static const char *const ignored[] = {
        "data/eff01.anm",
        "data/etama.anm",
        "data/stg1enm.anm",
    };
    for (size_t i = 0; i < ARRAY_SIZE(ignored); i++) {
        CHECK_EQ_INT(g_PatchGame.classify(ignored[i]), PATCH_FILE_IGNORED);
    }
}

TEST(the_patch_game_is_v1_00d_with_paths)
{
    CHECK_EQ_STR(g_PatchGame.build, "v1.00d");
    CHECK_EQ_INT(g_PatchGame.layout, PATCH_LAYOUT_PATHS);
}

TEST(every_entry_of_the_retail_archive_decodes)
{
    const char *const dir = M_GetRetailDir();
    char path[1024];
    snprintf(path, sizeof(path), "%s/th08.dat", dir);
    READER file;
    CHECK(Result_Log(Reader_OpenFile(&file, path), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_PbgzFormat, &file, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    const int32_t count = Archive_GetCount(archive);
    CHECK(count > 0);
    int32_t encrypted = 0;
    for (int32_t i = 0; i < count; i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const size_t size = ArchiveEntry_GetSize(entry);
        uint8_t *data;
        CHECK(Result_Log(Archive_Read(archive, entry, &data), LOG_LEVEL_ERROR));
        if (size >= 3 && memcmp(data, "edz", 3) == 0) {
            printf("still encrypted: %s\n", ArchiveEntry_GetName(entry));
            encrypted++;
        }
        printf("%8zu %s\n", size, ArchiveEntry_GetName(entry));
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    CHECK_EQ_INT(encrypted, 0);
    Archive_Close(archive);
}

TEST(data_mount_takes_the_retail_files)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "data/text.anm", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(Reader_Size(&reader) > 0);
    Reader_Close(&reader);
    NullHost_CloseFiles();
}

// Lists the names of the archive's entries that end in suffix, allocated
// from the heap, and returns their count.
static int32_t M_ListEntries(
    const char *const dir, const char *const suffix, char ***const names)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/th08.dat", dir);
    READER file;
    CHECK(Result_Log(Reader_OpenFile(&file, path), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_PbgzFormat, &file, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    const int32_t count = Archive_GetCount(archive);
    *names = Mem_AllocArr((size_t)count, sizeof(char *));
    int32_t found = 0;
    const size_t length = strlen(suffix);
    for (int32_t i = 0; i < count; i++) {
        const char *const name =
            ArchiveEntry_GetName(Archive_GetEntry(archive, i));
        const size_t name_length = strlen(name);
        if (name_length >= length
            && strcmp(name + name_length - length, suffix) == 0) {
            (*names)[found++] = Str_Dup(name);
        }
    }
    Archive_Close(archive);
    return found;
}

static void M_FreeNames(char **const names, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Mem_Free(names[i]);
    }
    Mem_Free(names);
}

TEST(every_retail_anm_loads_and_runs_its_scripts)
{
    const char *const dir = M_GetRetailDir();
    char **names;
    const int32_t count = M_ListEntries(dir, ".anm", &names);
    CHECK(count > 0);
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    int32_t most_sprites = 0;
    int32_t most_scripts = 0;
    int32_t most_textures = 0;
    for (int32_t i = 0; i < count; i++) {
        CHECK(Result_Log(Anm_Load(0, names[i], 0), LOG_LEVEL_ERROR));
        int32_t sprites = 0;
        while (sprites < ANM_SPRITE_COUNT
               && Anm_GetSpriteEntry(sprites)->slot == 0) {
            sprites++;
        }
        int32_t scripts = 0;
        while (scripts < ANM_SCRIPT_COUNT
               && Anm_GetScript(scripts) != nullptr) {
            const ANM_SCRIPT *const script = Anm_GetScript(scripts);
            for (int32_t k = 0; k < script->count; k++) {
                const int16_t opcode = script->instrs[k].opcode;
                if (opcode < -1 || opcode > 89) {
                    printf(
                        "%s script %d: unknown opcode %d\n", names[i], scripts,
                        opcode);
                    CHECK(false);
                }
            }
            ANM_VM vm;
            Anm_ClearVm(&vm);
            Anm_StartScript(&vm, scripts);
            for (int32_t step = 0; step < 600; step++) {
                Anm_Step(&vm);
            }
            scripts++;
        }
        int32_t textures = 0;
        while (textures < ANM_SLOT_TEXTURE_COUNT
               && Anm_GetTexture(ANM_SLOT_TEXTURE(0, textures)) != nullptr) {
            textures++;
        }
        most_textures = textures > most_textures ? textures : most_textures;
        most_sprites = sprites > most_sprites ? sprites : most_sprites;
        most_scripts = scripts > most_scripts ? scripts : most_scripts;
        Anm_Free(0);
    }
    printf(
        "%d ANM files, at most %d textures, %d sprites and %d scripts\n", count,
        most_textures, most_sprites, most_scripts);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
    M_FreeNames(names, count);
}

// Counts the loaded scripts from first on, up to the first gap.
static int32_t M_CountScripts(const int32_t first)
{
    int32_t count = 0;
    while (first + count < ANM_SCRIPT_COUNT
           && Anm_GetScript(first + count) != nullptr) {
        count++;
    }
    return count;
}

// Counts the sprites of slot, and checks they lie in [first, end).
static int32_t M_CountSprites(
    const int32_t slot, const int32_t first, const int32_t end)
{
    int32_t count = 0;
    for (int32_t i = 0; i < ANM_SPRITE_COUNT; i++) {
        if (Anm_GetSpriteEntry(i)->slot == slot) {
            CHECK(i >= first && i < end);
            count++;
        }
    }
    return count;
}

// ascii.c numbers capture.anm right after text.anm's 0x24 sprites (and
// its 0x22 scripts) from 0x700, and ascii.anm from 0, below them.
TEST(the_retail_text_anm_fits_between_ascii_and_capture)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(1, "ascii.anm", 0), LOG_LEVEL_ERROR));
    M_CountSprites(1, 0, 0x700);
    CHECK(M_CountScripts(0) <= 0x700);
    Anm_Free(1);
    CHECK(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_CountSprites(0, 0x700, 0x724), 0x24);
    CHECK_EQ_INT(M_CountScripts(0x700), 0x22);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}

// The bullet pool numbers etama.anm's 0x152 sprites and 0x74 scripts from
// EFFECT_FIRST_SCRIPT, between ascii.anm's from 0 and the player's.
TEST(the_retail_etama_anm_fits_between_ascii_and_the_player)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(1, "ascii.anm", 0), LOG_LEVEL_ERROR));
    CHECK(M_CountScripts(0) <= EFFECT_FIRST_SCRIPT);
    const RESULT etama = Anm_Load(6, "etama.anm", EFFECT_FIRST_SCRIPT);
    CHECK(Result_Log(etama, LOG_LEVEL_ERROR));
    M_CountSprites(1, 0, EFFECT_FIRST_SCRIPT);
    const int32_t sprites =
        M_CountSprites(6, EFFECT_FIRST_SCRIPT, PLAYER_FIRST_SCRIPT);
    CHECK_EQ_INT(sprites, 0x152);
    CHECK_EQ_INT(M_CountScripts(EFFECT_FIRST_SCRIPT), 0x74);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}

// The enemy pool numbers enemy.anm's 0x9d sprites and 0x65 scripts from
// ENEMY_FIRST_SCRIPT, and each enemy ANM of a stage or a Last Word, at
// most 0x1d sprites, from ENEMY_STAGE_FIRST_SCRIPT on.
TEST(the_retail_enemy_anms_fit_after_each_other)
{
    static const char *const stages[] = {
        "stg1enm.anm",   "stg2enm.anm",   "stg3enm.anm",   "stg4aenm.anm",
        "stg4benm.anm",  "stg5enm.anm",   "stg6enm.anm",   "stg7enm.anm",
        "stg8enm.anm",   "stgenm_sk.anm", "stgenm_ym.anm", "stgenm_al.anm",
        "stgenm_rm.anm", "stgenm_yy.anm", "stgenm_yk.anm",
    };
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(
        Anm_Load(7, "enemy.anm", ENEMY_FIRST_SCRIPT), LOG_LEVEL_ERROR));
    const int32_t sprites =
        M_CountSprites(7, ENEMY_FIRST_SCRIPT, ENEMY_STAGE_FIRST_SCRIPT);
    CHECK_EQ_INT(sprites, 0x9d);
    CHECK_EQ_INT(M_CountScripts(ENEMY_FIRST_SCRIPT), 0x65);
    for (size_t i = 0; i < ARRAY_SIZE(stages); i++) {
        const RESULT loaded = Anm_Load(8, stages[i], ENEMY_STAGE_FIRST_SCRIPT);
        CHECK(Result_Log(loaded, LOG_LEVEL_ERROR));
        M_CountSprites(8, ENEMY_STAGE_FIRST_SCRIPT, ANM_SPRITE_COUNT);
        Anm_Free(8);
    }
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}

// The title numbers title01.anm's sprites and scripts from 0x900 and
// resulttext.anm's from 0x9a0, after them.
TEST(the_retail_title_anms_fit_after_each_other)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(0x14, "title01.anm", 0x900), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(0x16, "resulttext.anm", 0x9a0), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_CountSprites(0x14, 0x900, 0x9a0), 157);
    CHECK_EQ_INT(M_CountScripts(0x900), 142);
    CHECK_EQ_INT(M_CountSprites(0x16, 0x9a0, ANM_SPRITE_COUNT), 31);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}

// The result screen numbers result00.anm's 41 sprites and 72 scripts from
// 0x900 and resulttext.anm's from 0x9a0, after them.
TEST(the_retail_result_anms_fit_after_each_other)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(0x15, "result00.anm", 0x900), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_CountScripts(0x900), 72);
    CHECK(Result_Log(Anm_Load(0x16, "resulttext.anm", 0x9a0), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_CountSprites(0x15, 0x900, 0x9a0), 41);
    CHECK_EQ_INT(M_CountSprites(0x16, 0x9a0, ANM_SPRITE_COUNT), 31);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}

// Loads name from first and checks that its sprites and scripts fit in
// the size entries the interface leaves it.
static void M_CheckFits(
    const char *const name, const int32_t first, const int32_t size)
{
    CHECK(Result_Log(Anm_Load(0, name, first), LOG_LEVEL_ERROR));
    M_CountSprites(0, first, first + size);
    const int32_t scripts = M_CountScripts(first);
    if (scripts > size) {
        printf("%s: %d scripts\n", name, scripts);
    }
    CHECK(scripts <= size);
    Anm_Free(0);
}

// The interface numbers front.anm from 0x600, times.anm from 0x630, the
// loading ANMs from 0x640, the stage texts from 0x800 and the four faces
// from 0x840, 0x10 apart (each face checks at the first).
TEST(the_retail_interface_anms_fit_their_ranges)
{
    const char *const dir = M_GetRetailDir();
    char **names;
    const int32_t count = M_ListEntries(dir, ".anm", &names);
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    M_CheckFits("front.anm", 0x600, 0x30);
    M_CheckFits("times.anm", 0x630, 0x10);
    int32_t loadings = 0;
    int32_t texts = 0;
    int32_t faces = 0;
    for (int32_t i = 0; i < count; i++) {
        const char *const name = names[i];
        const size_t length = strlen(name);
        if (strncmp(name, "loading", 7) == 0) {
            M_CheckFits(name, 0x640, 0xc0);
            loadings++;
        } else if (
            length > 7 && strcmp(name + length - 7, "txt.anm") == 0
            && strncmp(name, "stg", 3) == 0) {
            M_CheckFits(name, 0x800, 0x40);
            texts++;
        } else if (strcmp(name, "face_cdbg.anm") == 0) {
            M_CheckFits(name, 0x8c0, 0x40);
        } else if (
            strncmp(name, "face_", 5) == 0
            && strcmp(name + length - 6, "sp.anm") == 0) {
            M_CheckFits(name, 0x860, 0x60);
        } else if (strncmp(name, "face_", 5) == 0) {
            M_CheckFits(name, 0x840, 0x10);
            faces++;
        }
    }
    CHECK_EQ_INT(loadings, 12);
    CHECK_EQ_INT(texts, 9);
    CHECK(faces > 0);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
    M_FreeNames(names, count);
}

TEST(every_retail_sound_effect_and_track_loads)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Sound_Init(), LOG_LEVEL_ERROR));
    Sound_Shutdown();
    Audio_Shutdown();
    READER music;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "thbgm.dat", VFS_STREAM, &music),
        LOG_LEVEL_ERROR));
    const size_t size = Reader_Size(&music);
    Reader_Close(&music);
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "bgm/thbgm.fmt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    SOUND_BGM_LIST list;
    CHECK(Result_Log(
        Sound_LoadBgmList(&reader, &g_HeapAllocator, &list), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    for (int32_t i = 0; i < list.count; i++) {
        const SOUND_BGM_TRACK *const track = &list.tracks[i];
        CHECK_EQ_INT(track->format_tag, 1);
        CHECK_EQ_INT(track->bits_per_sample, 16);
        CHECK(track->loop_start < track->loop_end);
        CHECK((size_t)track->offset + (size_t)track->loop_end <= size);
    }
    printf("%d tracks\n", list.count);
    Sound_FreeBgmList(&list);
    NullHost_CloseFiles();
}
