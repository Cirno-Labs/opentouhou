#include "tests/gfx_recorder.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_engine_file.h"
#include "tests/test_fonts.h"
#include "tests/th06/anm_builder.h"
#include "tests/th06/th06_data.h"
#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/data.h"
#include "th06/engine_config.h"
#include "th06/scene.h"
#include "th06/scenes/music_room.h"
#include "th06/sound.h"
#include "th06/strings.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"

#include <string.h>

#define M_KOUMA "\x8d\x67\x96\x82" // 紅魔 in CP932

static MUSIC_ROOM_TUNE m_Tunes[MUSIC_ROOM_TUNE_COUNT];
static char *m_Directory;
static BUTTONS_SAMPLE m_Input;

static int32_t M_Parse(const char *const text)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    int32_t count = -1;
    memset(m_Tunes, 0xcc, sizeof(m_Tunes));
    CHECK(Result_Log(
        MusicRoom_ReadComments(&reader, m_Tunes, &count), LOG_LEVEL_ERROR));
    return count;
}

TEST(the_first_comment_row_is_the_break_after_the_title)
{
    const int32_t count = M_Parse(
        "@bgm/"
        "th06_01.mid\r\nTitle\r\n1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].path, "bgm/th06_01.mid");
    CHECK_EQ_STR(m_Tunes[0].title, "Title");
    CHECK_EQ_STR(m_Tunes[0].comment[0][0], "");
    CHECK_EQ_STR(m_Tunes[0].comment[1][0], "1");
    CHECK_EQ_STR(m_Tunes[0].comment[7][0], "7");
}

TEST(an_at_sign_starts_the_next_tune)
{
    const int32_t count = M_Parse("junk\n@a.mid\nA\n\nx\n@b.mid\nB\n\ny\nz\n");
    CHECK_EQ_INT(count, 2);
    CHECK_EQ_STR(m_Tunes[0].comment[1][0], "x");
    CHECK_EQ_STR(m_Tunes[0].comment[2][0], "");
    CHECK_EQ_STR(m_Tunes[1].path, "b.mid");
    CHECK_EQ_STR(m_Tunes[1].comment[1][0], "y");
    CHECK_EQ_STR(m_Tunes[1].comment[2][0], "z");
}

TEST(a_row_shows_its_second_half_past_32_bytes)
{
    const int32_t count = M_Parse(
        "@a.mid\nA\n\n"
        "0123456789abcdef0123456789abcdef\n"
        "0123456789abcdef0123456789abcdefXY\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].comment[1][0], "0123456789abcdef0123456789abcdef");
    CHECK_EQ_STR(m_Tunes[0].comment[1][1], "");
    CHECK_EQ_STR(m_Tunes[0].comment[2][0], "0123456789abcdef0123456789abcdef");
    CHECK_EQ_STR(m_Tunes[0].comment[2][1], "XY");
}

TEST(text_converts_from_cp932_by_halves)
{
    const int32_t count = M_Parse(
        "@a.mid\n" M_KOUMA
        "\n\n"
        "0123456789abcdef0123456789abcd" M_KOUMA
        "\n"
        "0123456789abcdef0123456789abc" M_KOUMA "\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].title, "紅魔");
    CHECK_EQ_STR(m_Tunes[0].comment[1][0], "0123456789abcdef0123456789abcd紅");
    CHECK_EQ_STR(m_Tunes[0].comment[1][1], "魔");
    CHECK_EQ_STR(m_Tunes[0].comment[2][0], "");
    CHECK_EQ_STR(m_Tunes[0].comment[2][1], "");
}

TEST(text_that_is_utf8_loads_as_utf8)
{
    const int32_t count = M_Parse("@a.mid\nTitle ♪\n\nComment ♪\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].title, "Title ♪");
    CHECK_EQ_STR(m_Tunes[0].comment[1][0], "Comment ♪");
}

TEST(a_tune_cut_by_the_end_of_the_data_counts)
{
    CHECK_EQ_INT(M_Parse("@a.mid\nTit"), 1);
    CHECK_EQ_STR(m_Tunes[0].title, "Tit");
    CHECK_EQ_INT(M_Parse("no tunes\n"), 0);
}

TEST(the_list_holds_32_tunes_and_cuts_long_fields)
{
    char *text = Str_Dup("");
    for (int32_t i = 0; i < 33; i++) {
        char *const next = Str_Format("%s@%d.mid\nT\n\nx\n", text, i);
        Mem_Free(text);
        text = next;
    }
    CHECK_EQ_INT(M_Parse(text), 32);
    CHECK_EQ_STR(m_Tunes[31].path, "31.mid");
    Mem_Free(text);
    char long_title[64];
    memset(long_title, 'T', sizeof(long_title) - 1);
    long_title[63] = 0;
    char *const tune = Str_Format("@a.mid\n%s\n", long_title);
    CHECK_EQ_INT(M_Parse(tune), 1);
    CHECK_EQ_INT(strlen(m_Tunes[0].title), MUSIC_ROOM_TITLE_BYTES - 1);
    Mem_Free(tune);
}

static void M_WriteData(const char *const case_name, const int32_t tunes)
{
    m_Directory = TestDir_Prepare(case_name);
    Th06Data_WriteArchives(m_Directory, -1);
    char *const result = TestDir_Join(m_Directory, "data/result");
    CHECK(Result_Log(File_MakeDir(result), LOG_LEVEL_ERROR));
    Mem_Free(result);
    const char *const anms[] = {
        "data/music00.anm",
        "data/music01.anm",
        "data/music02.anm",
    };
    for (size_t i = 0; i < 3; i++) {
        ANM_BUILDER builder;
        AnmBuilder_Init(&builder, i == 2 ? 512 : 32, i == 2 ? 256 : 32);
        builder.blank_texture = true;
        AnmBuilder_AddSprite(&builder, 0, 0.0f, 0.0f, 16.0f, 16.0f);
        if (i == 2) {
            for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS * 2; row++) {
                AnmBuilder_AddSprite(
                    &builder, 0x708 - 0x111 + row, 0.0f, (float)(row * 16),
                    512.0f, 16.0f);
            }
        }
        const uint32_t sprite = 0;
        const int32_t script = AnmBuilder_BeginScript(&builder, 0);
        AnmBuilder_Instr(&builder, script, 0, 1, &sprite, 1);
        AnmBuilder_Instr(&builder, script, 10000, 15, nullptr, 0);
        uint8_t bytes[ANM_BUILDER_MAX_SIZE];
        const size_t size = AnmBuilder_Build(&builder, bytes);
        Th06Data_WriteFile(m_Directory, anms[i], bytes, size);
    }
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th06Data_WriteFile(m_Directory, "data/result/music.jpg", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
    char *text = Str_Dup("");
    for (int32_t i = 0; i < tunes; i++) {
        char *const next = Str_Format(
            "%s@bgm/th06_%.2d.mid\r\nTune %d\r\n\r\nComment\r\n", text, i, i);
        Mem_Free(text);
        text = next;
    }
    Th06Data_WriteFile(m_Directory, "data/musiccmt.txt", text, strlen(text));
    Mem_Free(text);
}

static void M_Setup(const char *const case_name, const int32_t tunes)
{
    M_WriteData(case_name, tunes);
    CHECK(Result_Log(Th06Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Buttons_Clear();
    memset(&m_Input, 0, sizeof(m_Input));
    Sound_Reset();
    // The first tick begins the music room and runs its first calc.
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_MUSIC_ROOM);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Ascii_Reset();
    Anm_Shutdown();
    GfxRecorder_Stop();
    Th06Data_Unmount();
    Sound_Reset();
    Mem_Free(m_Directory);
}

// Runs one tick and keeps its sound events until the next tick.
static void M_Tick(const BUTTONS_SAMPLE input)
{
    Sound_Reset();
    m_Input = input;
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
    Buttons_Latch(&m_Input);
    Chain_RunCalc();
}

static void M_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        M_Tick((BUTTONS_SAMPLE) {});
    }
}

static void M_Press(const BUTTONS_SAMPLE input)
{
    M_Tick(input);
    M_Tick((BUTTONS_SAMPLE) {});
}

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };

static bool M_Plays(const char *const path)
{
    return g_SoundEvents->music == SOUND_MUSIC_PLAY
        && strcmp(g_SoundEvents->music_path, path) == 0;
}

TEST(the_list_takes_input_from_the_tenth_calc)
{
    M_Setup("intro", 3);
    M_Run(8);
    M_Tick(m_Shoot);
    CHECK(g_SoundEvents->music == SOUND_MUSIC_KEEP);
    M_Tick((BUTTONS_SAMPLE) {});
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th06_00.mid"));
    M_Teardown();
}

TEST(up_from_the_first_tune_plays_the_last)
{
    M_Setup("wrap", 12);
    M_Run(9);
    M_Press((BUTTONS_SAMPLE) { .up = true });
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th06_11.mid"));
    M_Teardown();
}

TEST(down_and_up_count_presses_only)
{
    M_Setup("presses", 12);
    M_Run(9);
    for (int32_t i = 0; i < 40; i++) {
        M_Tick((BUTTONS_SAMPLE) { .down = true });
    }
    M_Tick((BUTTONS_SAMPLE) {});
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th06_01.mid"));
    M_Teardown();
}

TEST(the_list_scrolls_ten_rows_and_wraps_down)
{
    M_Setup("scroll", 12);
    M_Run(9);
    for (int32_t i = 0; i < 11; i++) {
        M_Press((BUTTONS_SAMPLE) { .down = true });
    }
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th06_11.mid"));
    M_Tick((BUTTONS_SAMPLE) {});
    M_Press((BUTTONS_SAMPLE) { .down = true });
    M_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th06_00.mid"));
    M_Teardown();
}

TEST(cancel_returns_to_the_title_after_a_confirm_in_the_same_calc)
{
    M_Setup("cancel", 3);
    M_Run(9);
    GFX_TEXTURE *const background = Anm_GetTexture(0x29);
    CHECK(background != nullptr);
    M_Tick((BUTTONS_SAMPLE) { .shoot = true, .bomb = true });
    CHECK(M_Plays("bgm/th06_00.mid"));
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_MUSIC_ROOM);
    CHECK(Anm_GetTexture(0x29) == background);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    bool drew_background = false;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        drew_background |= GfxRecorder_Quad(i)->texture == background;
    }
    CHECK(drew_background);
    M_Tick((BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(Anm_GetTexture(0x29) == nullptr);
    M_Teardown();
}

TEST(the_screen_draws_every_quad_once)
{
    M_Setup("draw", 12);
    M_Run(9);
    M_Press(m_Shoot);
    M_Tick((BUTTONS_SAMPLE) {});
    CHECK(GfxRecorder_QuadCount() >= 2);
    M_Teardown();
}

TEST(an_untranslated_comment_row_keeps_its_halves)
{
    TestEngineFile_Load(
        EngineConfig_Load,
        "{text_layout: {"
        "  byte_grid_advance: false, surface_width: 1024, source_trim: 0,"
        "  source_height: 32, shade_surface_width: true,"
        "}, draw_layout: {scale_3d_quads_by_texture_size: false},"
        "music_comments: {'0': ["
        "  'Translated', null, null, null, null, null, null, null,"
        "]}}");
    M_Setup("untranslated_comment", 3);
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Anm_InitText(nullptr), LOG_LEVEL_ERROR));
    M_Run(9);
    M_Press(m_Shoot);
    const IMAGE *const image = GfxRecorder_TextureImage(Anm_GetTexture(0x2b));
    // Row 1 is "Comment" from the original data: its first half draws, and
    // its second half, which has no text, draws nothing.
    int32_t first = 0;
    int32_t second = 0;
    for (int32_t y = 0; y < 16; y++) {
        for (int32_t x = 0; x < 512; x++) {
            first += image->pixels[((size_t)(y + 32) * 512 + (size_t)x) * 4 + 3]
                != 0;
            second +=
                image->pixels[((size_t)(y + 48) * 512 + (size_t)x) * 4 + 3]
                != 0;
        }
    }
    CHECK(first > 20);
    CHECK_EQ_INT(second, 0);
    M_Teardown();
    Anm_ShutdownText();
    EngineConfig_Free();
}

TEST(a_translated_comment_overlaps_both_halves_of_its_row)
{
    TestEngineFile_Load(
        EngineConfig_Load,
        "{text_layout: {"
        "  byte_grid_advance: false, surface_width: 1024, source_trim: 0,"
        "  source_height: 32, shade_surface_width: true,"
        "}, draw_layout: {scale_3d_quads_by_texture_size: false},"
        "music_comments: {'0': ["
        "  'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
        "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',"
        "  '', '', '', '', '', '', '',"
        "]}}");
    M_Setup("translated_comment", 3);
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Anm_InitText(nullptr), LOG_LEVEL_ERROR));
    M_Run(9);
    M_Press(m_Shoot);
    const IMAGE *const image = GfxRecorder_TextureImage(Anm_GetTexture(0x2b));
    int32_t visible = 0;
    for (int32_t y = 0; y < 16; y++) {
        for (int32_t x = 1; x < 200; x++) {
            const size_t first = ((size_t)y * 512 + (size_t)x + 247) * 4 + 3;
            const size_t second = ((size_t)(y + 16) * 512 + (size_t)x) * 4 + 3;
            CHECK_EQ_INT(image->pixels[first], image->pixels[second]);
            visible += image->pixels[second] != 0;
        }
    }
    CHECK(visible > 100);
    M_Teardown();
    Anm_ShutdownText();
    EngineConfig_Free();
}
