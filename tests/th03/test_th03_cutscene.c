#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "th03/cutscene.h"
#include "th03/display/video.h"
#include "th03/settings.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
    CUTSCENE_SCRIPT script;
} FIXTURE;

// Holds a script of plain glyphs that draws at once and then waits for a
// key, so the text stays on page 0.
typedef struct {
    CUTSCENE_COMMAND commands[160];
    int32_t count;
} M_TEXT_SCRIPT;

static const CUTSCENE_COMMAND m_Letter = {
    .kind = CUTSCENE_GLYPH,
    .data.glyph = { .rows = { 0x8000 }, .advance = 8 },
};

static const CUTSCENE_COMMAND m_Space = {
    .kind = CUTSCENE_GLYPH,
    .data.glyph = { .advance = 8 },
};

static const CUTSCENE_COMMAND m_Kana = {
    .kind = CUTSCENE_GLYPH,
    .data.glyph = { .rows = { 0x8000 }, .advance = 16 },
};

// Returns the music and effect commands sent since M_Begin; a switch
// counts as its stop, load and start.
static size_t M_Sounds(void)
{
    return FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY)
        + FakeAudio_Count(FAKE_AUDIO_STOP_SONG, FAKE_AUDIO_ANY)
        + 3 * FakeAudio_Count(FAKE_AUDIO_SWITCH_SONG, FAKE_AUDIO_ANY)
        + FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY)
        + FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT_NOW, FAKE_AUDIO_ANY);
}

static void M_SetDebouncing(const bool fix)
{
    SETTINGS settings = *g_Settings;
    settings.fix_debouncing = fix;
    Settings_Set(&settings);
}

static void M_Begin(
    FIXTURE *const fixture, const CUTSCENE_COMMAND *const commands,
    const int32_t count)
{
    memset(fixture, 0, sizeof(*fixture));
    Wait_BeginApplication();
    FakeAudio_Reset();
    M_SetDebouncing(false);
    Arena_Create(&fixture->arena, "Cutscene test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Palette_Bind(Video_SetDac);
    fixture->script = (CUTSCENE_SCRIPT) { commands, count };
    Cutscene_Begin(&fixture->script);
}

static CUTSCENE_EVENTS M_Poll(const uint16_t keys)
{
    const INPUT_FRAME input = { .single = keys };
    return Cutscene_Update(&input);
}

static CUTSCENE_EVENTS M_Edge(FIXTURE *const fixture, const uint16_t keys)
{
    Wait_VSync();
    return M_Poll(keys);
}

static void M_BeginText(M_TEXT_SCRIPT *const script)
{
    script->count = 0;
    script->commands[script->count++] =
        (CUTSCENE_COMMAND) { .kind = CUTSCENE_INTERVAL, .value = 0 };
    script->commands[script->count++] =
        (CUTSCENE_COMMAND) { .kind = CUTSCENE_WEIGHT, .value = 0 };
}

static void M_AddText(
    M_TEXT_SCRIPT *const script, const CUTSCENE_COMMAND *const glyph,
    const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        CHECK(script->count < (int32_t)ARRAY_SIZE(script->commands));
        script->commands[script->count++] = *glyph;
    }
}

static void M_RunText(FIXTURE *const fixture, M_TEXT_SCRIPT *const script)
{
    script->commands[script->count++] =
        (CUTSCENE_COMMAND) { .kind = CUTSCENE_KEY };
    script->commands[script->count++] =
        (CUTSCENE_COMMAND) { .kind = CUTSCENE_END };
    M_Begin(fixture, script->commands, script->count);
    CHECK(!M_Poll(0).complete);
}

// Says whether a glyph's leftmost pixel is set at x, y on page 0.
static bool M_Inked(const int32_t x, const int32_t y)
{
    return g_Video->pages[0][y * 640 + x] != 0;
}

TEST(page_wait_releases_held_input_and_times_out_before_redrawing)
{
    const CUTSCENE_COMMAND commands[] = {
        { .kind = CUTSCENE_COLOR, .value = 4 },
        {
            .kind = CUTSCENE_GLYPH,
            .data.glyph = { .rows = { 0x8000 }, .advance = 16 },
        },
        { .kind = CUTSCENE_PAGE, .value = 3 },
        { .kind = CUTSCENE_COLOR, .value = 10 },
        {
            .kind = CUTSCENE_GLYPH,
            .data.glyph = { .rows = { 0x8000 }, .advance = 16 },
        },
        { .kind = CUTSCENE_END },
    };
    FIXTURE fixture;
    M_Begin(&fixture, commands, ARRAY_SIZE(commands));
    CHECK(!M_Poll(0).complete);
    CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 4);
    CHECK_EQ_INT(g_Video->pages[1][320 * 640 + 80], 4);
    M_Edge(&fixture, GAME_KEY_OK);
    for (size_t poll = 0; poll < 10; poll++) {
        CHECK(!M_Poll(0).complete);
    }
    M_Edge(&fixture, 0);
    M_Edge(&fixture, 0);
    M_Edge(&fixture, 0);
    CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 4);
    M_Edge(&fixture, 0);
    CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 10);
    CHECK(M_Edge(&fixture, 0).complete);
    CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 0);
    Arena_Free(&fixture.arena);
}

TEST(cancel_skips_text_key_and_shake_waits_but_keeps_palette_fades)
{
    const CUTSCENE_COMMAND commands[] = {
        { .kind = CUTSCENE_INTERVAL, .value = 9 },
        {
            .kind = CUTSCENE_GLYPH,
            .data.glyph = { .rows = { 0x8000 }, .advance = 16 },
        },
        { .kind = CUTSCENE_KEY },
        { .kind = CUTSCENE_SHAKE, .value = 8 },
        { .kind = CUTSCENE_TONE, .value = 80 },
        { .kind = CUTSCENE_BLACK_IN, .value = 1 },
        { .kind = CUTSCENE_END },
    };
    FIXTURE fixture;
    M_Begin(&fixture, commands, ARRAY_SIZE(commands));
    CHECK(!M_Poll(GAME_KEY_CANCEL).complete);
    CHECK_EQ_INT(g_Video->scroll, 0);
    for (size_t edge = 0; edge < 17; edge++) {
        CHECK(!M_Edge(&fixture, GAME_KEY_CANCEL).complete);
    }
    CHECK(M_Edge(&fixture, GAME_KEY_CANCEL).complete);
    CHECK_EQ_INT(g_Palette->tone, 100);
    Arena_Free(&fixture.arena);
}

TEST(measure_wait_uses_music_or_fallback_without_changing_the_wrong_counter)
{
    const CUTSCENE_COMMAND commands[] = {
        { .kind = CUTSCENE_MEASURE, .value = 2, .second = 6 },
        {
            .kind = CUTSCENE_GLYPH,
            .data.glyph = { .rows = { 0x8000 }, .advance = 16 },
        },
        { .kind = CUTSCENE_END },
    };
    for (size_t music = 0; music < 2; music++) {
        FIXTURE fixture;
        M_Begin(&fixture, commands, ARRAY_SIZE(commands));
        fake_Audio.music_on = music != 0;
        for (size_t edge = 0; edge < 17; edge++) {
            Wait_VSync();
        }
        M_Poll(0);
        CHECK_EQ_INT(g_WaitVSync->count1, music != 0 ? 17 : 0);
        for (size_t edge = 0; edge < 5; edge++) {
            M_Edge(&fixture, 0);
        }
        CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 0);
        if (music != 0) {
            fake_Audio.song_measure = 2;
            M_Poll(0);
        } else {
            M_Edge(&fixture, 0);
        }
        CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 15);
        CHECK(M_Edge(&fixture, 0).complete);
        Arena_Free(&fixture.arena);
    }
}

TEST(masked_quarters_keep_both_pages_and_the_text_background)
{
    FIXTURE fixture;
    CUTSCENE_COMMAND commands[] = {
        { .kind = CUTSCENE_PICTURE_SELECT },
        { .kind = CUTSCENE_PICTURE_SHOW },
        { .kind = CUTSCENE_MASKED_QUARTER, .value = 2, .second = 2 },
        { .kind = CUTSCENE_INTERVAL, .value = 3 },
        { .kind = CUTSCENE_KEY },
        {
            .kind = CUTSCENE_GLYPH,
            .data.glyph = { .rows = { 0x8000 }, .advance = 16 },
        },
        { .kind = CUTSCENE_END },
    };
    M_Begin(&fixture, commands, ARRAY_SIZE(commands));
    PI_IMAGE picture = { .width = 640, .height = 400 };
    picture.pixels = Arena_Alloc(&fixture.arena, 640 * 400);
    for (size_t y = 0; y < 400; y++) {
        for (size_t x = 0; x < 640; x++) {
            picture.pixels[y * 640 + x] = 1 + x / 320 + y / 200 * 2;
        }
    }
    commands[0].data.picture = &picture;
    M_Poll(0);
    for (size_t edge = 0; edge < 8; edge++) {
        M_Edge(&fixture, 0);
    }
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 160], 3);
    CHECK_EQ_INT(g_Video->pages[1][64 * 640 + 160], 3);
    M_Edge(&fixture, GAME_KEY_OK);
    CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 15);
    CHECK(M_Edge(&fixture, 0).complete);
    CHECK_EQ_INT(g_Video->pages[0][320 * 640 + 80], 3);
    Arena_Free(&fixture.arena);
}

TEST(zero_delays_and_immediate_ok_reset_the_shared_counter)
{
    const CUTSCENE_COMMAND commands[] = {
        { .kind = CUTSCENE_WAIT_OK, .value = 0 },
        { .kind = CUTSCENE_DELAY, .value = 0 },
        { .kind = CUTSCENE_END },
    };
    FIXTURE fixture;
    M_Begin(&fixture, commands, ARRAY_SIZE(commands));
    for (size_t edge = 0; edge < 42; edge++) {
        Wait_VSync();
    }
    CHECK(M_Poll(GAME_KEY_OK).complete);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_consumes_one_confirmation_per_dialogue_wait)
{
    const SETTINGS saved = *g_Settings;
    for (size_t kind = 0; kind < 2; kind++) {
        for (size_t fix = 0; fix < 2; fix++) {
            const CUTSCENE_COMMAND_KIND wait =
                kind == 0 ? CUTSCENE_WAIT_OK : CUTSCENE_MEASURE_OK;
            const CUTSCENE_COMMAND commands[] = {
                { .kind = wait, .value = 100, .second = 100 },
                { .kind = CUTSCENE_EFFECT, .value = 1 },
                { .kind = wait, .value = 100, .second = 100 },
                { .kind = CUTSCENE_EFFECT, .value = 2 },
                { .kind = CUTSCENE_END },
            };
            FIXTURE fixture;
            M_Begin(&fixture, commands, ARRAY_SIZE(commands));
            M_SetDebouncing(fix != 0);
            Cutscene_Begin(&fixture.script);
            fake_Audio.music_on = kind != 0;
            CHECK_EQ_INT(M_Poll(GAME_KEY_SHOT).complete, fix == 0);
            CHECK_EQ_INT(M_Sounds(), fix != 0 ? 0 : 2);
            if (fix != 0) {
                for (size_t edge = 0; edge < 10; edge++) {
                    CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
                }
                CHECK_EQ_INT(M_Sounds(), 0);
                M_Edge(&fixture, 0);
                CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
                CHECK_EQ_INT(M_Sounds(), 1);
                CHECK(!M_Poll(GAME_KEY_SHOT).complete);
                for (size_t edge = 0; edge < 10; edge++) {
                    CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
                }
                CHECK_EQ_INT(M_Sounds(), 1);
                M_Edge(&fixture, 0);
                CHECK(M_Edge(&fixture, GAME_KEY_SHOT).complete);
                CHECK_EQ_INT(M_Sounds(), 2);
            }
            Arena_Free(&fixture.arena);
        }
    }
    Settings_Set(&saved);
}

TEST(debouncing_does_not_reuse_a_page_confirmation_for_the_next_wait)
{
    const SETTINGS saved = *g_Settings;
    for (size_t kind = 0; kind < 2; kind++) {
        for (size_t fix = 0; fix < 2; fix++) {
            const CUTSCENE_COMMAND commands[] = {
                { .kind = CUTSCENE_PAGE },
                { .kind = CUTSCENE_EFFECT, .value = 1 },
                {
                    .kind = kind == 0 ? CUTSCENE_WAIT_OK : CUTSCENE_MEASURE_OK,
                    .value = 100,
                    .second = 100,
                },
                { .kind = CUTSCENE_EFFECT, .value = 2 },
                { .kind = CUTSCENE_END },
            };
            FIXTURE fixture;
            M_Begin(&fixture, commands, ARRAY_SIZE(commands));
            M_SetDebouncing(fix != 0);
            Cutscene_Begin(&fixture.script);
            fake_Audio.music_on = kind != 0;
            CHECK(!M_Poll(0).complete);
            CHECK_EQ_INT(M_Edge(&fixture, GAME_KEY_SHOT).complete, fix == 0);
            CHECK_EQ_INT(M_Sounds(), fix != 0 ? 1 : 2);
            if (fix != 0) {
                for (size_t edge = 0; edge < 10; edge++) {
                    CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
                }
                CHECK_EQ_INT(M_Sounds(), 1);
                M_Edge(&fixture, 0);
                CHECK(M_Edge(&fixture, GAME_KEY_SHOT).complete);
                CHECK_EQ_INT(M_Sounds(), 2);
            }
            Arena_Free(&fixture.arena);
        }
    }
    Settings_Set(&saved);
}

TEST(halfwidth_glyphs_move_the_pen_eight_pixels_and_others_sixteen)
{
    M_TEXT_SCRIPT script;
    M_BeginText(&script);
    M_AddText(&script, &m_Letter, 2);
    M_AddText(&script, &m_Kana, 1);
    M_AddText(&script, &m_Letter, 1);
    FIXTURE fixture;
    M_RunText(&fixture, &script);
    CHECK(M_Inked(80, 320));
    CHECK(M_Inked(88, 320));
    CHECK(M_Inked(96, 320));
    CHECK(!M_Inked(104, 320));
    CHECK(M_Inked(112, 320));
    Arena_Free(&fixture.arena);
}

TEST(a_word_that_crosses_the_edge_moves_to_the_next_row)
{
    M_TEXT_SCRIPT script;
    M_BeginText(&script);
    M_AddText(&script, &m_Letter, 58);
    M_AddText(&script, &m_Space, 1);
    M_AddText(&script, &m_Letter, 3);
    FIXTURE fixture;
    M_RunText(&fixture, &script);
    CHECK(M_Inked(536, 320));
    CHECK(!M_Inked(552, 320));
    CHECK(M_Inked(144, 336));
    CHECK(M_Inked(160, 336));
    Arena_Free(&fixture.arena);
}

TEST(a_word_after_japanese_text_moves_to_the_next_row)
{
    M_TEXT_SCRIPT script;
    M_BeginText(&script);
    M_AddText(&script, &m_Kana, 29);
    M_AddText(&script, &m_Letter, 3);
    FIXTURE fixture;
    M_RunText(&fixture, &script);
    CHECK(M_Inked(528, 320));
    CHECK(!M_Inked(544, 320));
    CHECK(M_Inked(144, 336));
    Arena_Free(&fixture.arena);
}

TEST(a_word_longer_than_a_row_breaks_at_the_edge)
{
    M_TEXT_SCRIPT script;
    M_BeginText(&script);
    M_AddText(&script, &m_Space, 1);
    M_AddText(&script, &m_Letter, 70);
    FIXTURE fixture;
    M_RunText(&fixture, &script);
    CHECK(M_Inked(88, 320));
    CHECK(M_Inked(552, 320));
    CHECK(M_Inked(144, 336));
    Arena_Free(&fixture.arena);
}

TEST(japanese_text_wraps_glyph_by_glyph_at_the_edge)
{
    M_TEXT_SCRIPT script;
    M_BeginText(&script);
    M_AddText(&script, &m_Kana, 31);
    FIXTURE fixture;
    M_RunText(&fixture, &script);
    CHECK(M_Inked(544, 320));
    CHECK(M_Inked(144, 336));
    CHECK(!M_Inked(160, 336));
    Arena_Free(&fixture.arena);
}
