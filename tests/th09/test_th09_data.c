#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/data.h"
#include "th09/effect_pool.h"
#include "th09/enemy.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "stg/chain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const TH09_DATA_FILE m_Version = { "th09_0150a.ver", "0150a" };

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

// Returns the folder of the retail data that $TH09_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH09_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH09_DATA names no folder of th09 1.50a");
    }
    return dir;
}

TEST(the_data_files_are_th09_dat_and_thbgm_dat)
{
    CHECK_EQ_INT(DATA_ARCHIVE_COUNT, 2);
    CHECK_EQ_STR(g_DataArchives[0], "th09.dat");
    CHECK_EQ_STR(g_DataArchives[1], "thbgm.dat");
}

TEST(loads_an_archive_file_by_its_name_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("loads");
    const TH09_DATA_FILE files[] = {
        m_Version,
        { "title00.png", "from-archive" },
    };
    Th09Data_WriteArchive(directory, files, 2);
    Th09Data_WriteMusic(directory, nullptr, 0);
    Th09Data_WriteFile(directory, "loose.dat", "from-loose", 10);

    CHECK(Result_Log(Th09Data_Mount(directory), LOG_LEVEL_ERROR));

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "title/title00.png", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-archive"));
    Reader_Close(&reader);

    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "loose.dat", VFS_STREAM, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-loose"));
    Reader_Close(&reader);

    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_file_wins_over_a_loose_file_of_the_same_name)
{
    char *const directory = TestDir_Prepare("archive_wins");
    const TH09_DATA_FILE files[] = {
        m_Version,
        { "same.txt", "archive-version" },
    };
    Th09Data_WriteArchive(directory, files, 2);
    Th09Data_WriteMusic(directory, nullptr, 0);
    Th09Data_WriteFile(directory, "same.txt", "loose-version", 13);

    CHECK(Result_Log(Th09Data_Mount(directory), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "same.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "archive-version"));
    Reader_Close(&reader);

    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_archive_fails_naming_it)
{
    char *const directory = TestDir_Prepare("missing_archive");
    const RESULT result = Th09Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th09.dat") != nullptr);
    Result_Ignore(result);
    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_without_the_version_file_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_version");
    const TH09_DATA_FILE file = { "th09_0100a.ver", "0100a" };
    Th09Data_WriteArchive(directory, &file, 1);

    const RESULT result = Th09Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th09_0150a.ver") != nullptr);
    Result_Ignore(result);
    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_thbgm_dat_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_music");
    Th09Data_WriteArchive(directory, &m_Version, 1);
    const RESULT result = Th09Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "thbgm.dat") != nullptr);
    Result_Ignore(result);
    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(a_thbgm_dat_of_another_game_fails)
{
    char *const directory = TestDir_Prepare("other_music");
    Th09Data_WriteArchive(directory, &m_Version, 1);
    const uint8_t headers[][16] = {
        { 'Z', 'W', 'A', 'V', 2, 0, 0, 0, 0, 9, 0, 0 },
        { 'Z', 'W', 'A', 'V', 1, 0, 0, 0, 0, 8, 0, 0 },
        { 'Z', 'W', 'A', 'X', 1, 0, 0, 0, 0, 9, 0, 0 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(headers); i++) {
        Th09Data_WriteFile(directory, "thbgm.dat", headers[i], 16);
        const RESULT result = Th09Data_Mount(directory);
        CHECK(!IS_OK(result));
        CHECK(strstr(result.message, "thbgm.dat") != nullptr);
        Result_Ignore(result);
        Th09Data_Unmount();
    }
    Th09Data_WriteFile(directory, "thbgm.dat", "ZWAV", 4);
    CHECK(!Result_Ignore(Th09Data_Mount(directory)));
    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(every_entry_of_the_retail_archive_decodes)
{
    const char *const dir = M_GetRetailDir();
    char path[1024];
    snprintf(path, sizeof(path), "%s/th09.dat", dir);
    READER file;
    CHECK(Result_Log(Reader_OpenFile(&file, path), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &file, &g_HeapAllocator, &archive),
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
        Vfs_Open(Host_GetFiles(), "text.anm", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(Reader_Size(&reader) > 0);
    Reader_Close(&reader);
    NullHost_CloseFiles();
}

static int32_t M_ListEntries(
    const char *const dir, const char *const suffix, char ***const names)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/th09.dat", dir);
    READER file;
    CHECK(Result_Log(Reader_OpenFile(&file, path), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &file, &g_HeapAllocator, &archive),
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
        printf(
            "%s: %d textures, %d sprites, %d scripts\n", names[i], textures,
            sprites, scripts);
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
// its 0x1e scripts) from 0x700, and ascii.anm from 0, below them.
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
    CHECK_EQ_INT(M_CountSprites(0, 0x700, ASCII_CAPTURE_SPRITE), 0x24);
    CHECK_EQ_INT(M_CountScripts(0x700), 0x1e);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}

// stage.c numbers the world files from 0x400, below text.anm's 0x700.
TEST(every_retail_world_anm_fits_below_the_text)
{
    const char *const dir = M_GetRetailDir();
    char **names;
    const int32_t count = M_ListEntries(dir, ".anm", &names);
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    int32_t worlds = 0;
    for (int32_t i = 0; i < count; i++) {
        if (strncmp(names[i], "world", 5) != 0) {
            continue;
        }
        CHECK(Result_Log(Anm_Load(4, names[i], 0x400), LOG_LEVEL_ERROR));
        const int32_t sprites = M_CountSprites(4, 0x400, 0x700);
        const int32_t scripts = M_CountScripts(0x400);
        printf("%s: %d sprites, %d scripts\n", names[i], sprites, scripts);
        CHECK(scripts <= 0x300);
        Anm_Free(4);
        worlds++;
    }
    CHECK(worlds > 0);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
    M_FreeNames(names, count);
}

// enemy/pool.c numbers each enemy file from ENEMY_FIRST_SCRIPT, after
// etama.anm's sprites from EFFECT_FIRST_SCRIPT.
TEST(every_retail_enemy_anm_fits_between_etama_and_the_worlds)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    const int32_t etama = ANM_SLOT_BULLET;
    CHECK(Result_Log(
        Anm_Load(etama, "etama.anm", EFFECT_FIRST_SCRIPT), LOG_LEVEL_ERROR));
    M_CountSprites(etama, EFFECT_FIRST_SCRIPT, ENEMY_FIRST_SCRIPT);
    CHECK(M_CountScripts(EFFECT_FIRST_SCRIPT) <= 0x180);
    const char *const names[] = { "enemy.anm", "enemy1.anm", "enemy13.anm" };
    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        const int32_t slot = ANM_SLOT_ENEMY;
        const int32_t first = ENEMY_FIRST_SCRIPT;
        CHECK(Result_Log(Anm_Load(slot, names[i], first), LOG_LEVEL_ERROR));
        M_CountSprites(slot, first, 0x400);
        CHECK(M_CountScripts(first) <= 0x100);
        Anm_Free(slot);
    }
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}

// player/character.c numbers each side's character file from
// PLAYER_FIRST_SPRITE.
TEST(every_retail_player_anm_fits_in_its_side_range)
{
    const char *const dir = M_GetRetailDir();
    char **names;
    const int32_t count = M_ListEntries(dir, ".anm", &names);
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    int32_t players = 0;
    for (int32_t i = 0; i < count; i++) {
        if (strncmp(names[i], "pl", 2) != 0) {
            continue;
        }
        for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
            const int32_t slot = ANM_SLOT_PLAYER(side);
            const int32_t first = PLAYER_FIRST_SPRITE(side);
            CHECK(Result_Log(Anm_Load(slot, names[i], first), LOG_LEVEL_ERROR));
            const int32_t sprites = M_CountSprites(slot, first, first + 0x100);
            const int32_t scripts = M_CountScripts(first);
            printf("%s: %d sprites, %d scripts\n", names[i], sprites, scripts);
            CHECK(scripts <= 0x100);
            Anm_Free(slot);
        }
        players++;
    }
    CHECK(players > 0);
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
    M_FreeNames(names, count);
}

// player/character.c reads each character's sprites and shot type as a
// side registers.
TEST(every_retail_sht_loads_as_a_player_registers)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    Playfield_Reset();
    Session_Reset();
    Chain_Init();
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        Session_SetCharacter(SIDE_P2, character);
        CHECK(Result_Log(
            Player_Register(SIDE_P2, &g_PlayerHuman), LOG_LEVEL_ERROR));
        const SHOT_TYPE *const sht = g_Players[SIDE_P2].shot_type;
        printf(
            "pl%02d.sht: %d tables, %d and %d shots, hitbox %g\n", character,
            sht->table_count, sht->tables[0].count, sht->tables[1].count,
            (double)sht->hitbox_size);
        CHECK(sht->hitbox_size > 0.0f);
        Player_Remove(SIDE_P2);
    }
    Chain_Shutdown();
    Anm_Shutdown();
    GfxRecorder_Stop();
    NullHost_CloseFiles();
}
