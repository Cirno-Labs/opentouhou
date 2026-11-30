#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/cutscene.h"

#include "core/base/arena.h"
#include "core/base/cp932.h"

#include <stdio.h>
#include <string.h>

static size_t m_Glyphs;

RESULT Fonts_LoadGlyph(
    const TEXT_FONT *const font, const char *const text, TEXT_GLYPH *const out)
{
    CHECK(strcmp(text, "日") == 0 || strcmp(text, "本") == 0);
    memset(out, 0, sizeof(*out));
    out->advance = 16;
    out->rows[0] = strcmp(text, "日") == 0 ? 0x8000 : 0x4000;
    m_Glyphs++;
    return OK;
}

static void M_Files(const char *const directory, const char *const script)
{
    char *bytes;
    CHECK(Result_Ignore(Cp932_Encode(script, strlen(script), &bytes)));
    for (size_t character = 0; character < 10; character++) {
        for (size_t part = 0; part < (character == 9 ? 1 : 3); part++) {
            char name[16];
            if (character == 9) {
                snprintf(name, sizeof(name), "@99ED.TXT");
            } else if (part == 2) {
                snprintf(name, sizeof(name), "@%02zuED.TXT", character);
            } else {
                snprintf(
                    name, sizeof(name), "@%02zuDM%zu.TXT", character, part);
            }
            char *const path = TestDir_Join(directory, name);
            TestDir_Write(path, bytes, strlen(bytes));
            Mem_Free(path);
        }
    }
    Mem_Free(bytes);
}

TEST(loads_campaign_text_as_glyphs_and_resolves_commands_before_playback)
{
    char *const directory = TestDir_Prepare("complete");
    M_Files(directory, "\\v0\\c7日本\\ga26\\wm2,4\\m,DEMO1.M \\fm3\\$");
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    ARENA arena;
    Arena_Init(&arena, "Cutscene assets test", 1024 * 1024);
    TEXT_GLYPH gaiji[256] = {};
    CUTSCENE_ASSETS assets;
    m_Glyphs = 0;
    CHECK(Result_Ignore(Cutscene_LoadAssets(
        files, nullptr, gaiji, Arena_Allocator(&arena), &assets)));
    Vfs_Destroy(files);
    CHECK_EQ_INT(m_Glyphs, 56);
    const CUTSCENE_SCRIPT *const script = &assets.endings[8];
    CHECK_EQ_INT(script->count, 9);
    CHECK_EQ_INT(script->commands[2].kind, CUTSCENE_GLYPH);
    CHECK_EQ_INT(script->commands[2].data.glyph.rows[0], 0x8000);
    CHECK_EQ_INT(script->commands[3].data.glyph.rows[0], 0x4000);
    CHECK(script->commands[4].data.gaiji[0] == &gaiji[26]);
    CHECK(script->commands[4].data.gaiji[1] == &gaiji[26]);
    CHECK_EQ_INT(script->commands[5].kind, CUTSCENE_MEASURE);
    CHECK_EQ_INT(script->commands[5].value, 2);
    CHECK_EQ_INT(script->commands[5].second, 4);
    CHECK_EQ_INT(script->commands[6].data.song, MUSIC_DEMO1);
    CHECK_EQ_INT(assets.bonus.commands[8].kind, CUTSCENE_END);
    Arena_Free(&arena);
    Mem_Free(directory);
}

TEST(rejects_missing_stops_unknown_music_and_out_of_range_gaiji)
{
    const char *const scripts[] = {
        "\\v0日本",
        "\\m,unknown.m \\$",
        "\\ga999\\$",
        "\\q\\$",
    };
    for (size_t invalid = 0; invalid < ARRAY_SIZE(scripts); invalid++) {
        char *const directory = TestDir_Prepare("invalid");
        M_Files(directory, scripts[invalid]);
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
        ARENA arena;
        Arena_Init(&arena, "Invalid cutscene test", 1024 * 1024);
        TEXT_GLYPH gaiji[256] = {};
        CUTSCENE_ASSETS assets;
        CHECK(!Result_Ignore(Cutscene_LoadAssets(
            files, nullptr, gaiji, Arena_Allocator(&arena), &assets)));
        Vfs_Destroy(files);
        Arena_Free(&arena);
        Mem_Free(directory);
    }
}
