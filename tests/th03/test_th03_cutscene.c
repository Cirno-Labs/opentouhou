#include "tests/test.h"
#include "th03/audio.h"
#include "th03/cutscene.h"
#include "th03/display/palette.h"
#include "th03/display/video.h"
#include "th03/settings.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    CUTSCENE_SCRIPT script;
} FIXTURE;

static bool m_Music;
static uint16_t m_Measure;
static uint32_t m_Sounds;

bool Audio_IsMusicOn(void)
{
    return m_Music;
}

uint16_t Audio_GetSongMeasure(void)
{
    return m_Measure;
}

void Audio_StartSong(void)
{
    m_Sounds++;
}

void Audio_StopSong(void)
{
    m_Sounds++;
}

void Audio_SwitchSong(const MUSIC_ID id)
{
    m_Sounds += 3;
}

void Audio_FadeSong(const uint8_t speed)
{
    m_Sounds++;
}

void Audio_PlayEffectNow(const uint8_t id)
{
    m_Sounds++;
}

static void M_Begin(
    FIXTURE *const fixture, const CUTSCENE_COMMAND *const commands,
    const int32_t count)
{
    memset(fixture, 0, sizeof(*fixture));
    Wait_BeginApplication();
    m_Music = false;
    m_Measure = 0;
    m_Sounds = 0;
    g_Settings.fix_debouncing = false;
    Arena_Init(&fixture->arena, "Cutscene test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Palette_Init();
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
        m_Music = music != 0;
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
            m_Measure = 2;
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
    const SETTINGS saved = g_Settings;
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
            g_Settings.fix_debouncing = fix != 0;
            Cutscene_Begin(&fixture.script);
            m_Music = kind != 0;
            CHECK_EQ_INT(M_Poll(GAME_KEY_SHOT).complete, fix == 0);
            CHECK_EQ_INT(m_Sounds, fix != 0 ? 0 : 2);
            if (fix != 0) {
                for (size_t edge = 0; edge < 10; edge++) {
                    CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
                }
                CHECK_EQ_INT(m_Sounds, 0);
                M_Edge(&fixture, 0);
                CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
                CHECK_EQ_INT(m_Sounds, 1);
                CHECK(!M_Poll(GAME_KEY_SHOT).complete);
                for (size_t edge = 0; edge < 10; edge++) {
                    CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
                }
                CHECK_EQ_INT(m_Sounds, 1);
                M_Edge(&fixture, 0);
                CHECK(M_Edge(&fixture, GAME_KEY_SHOT).complete);
                CHECK_EQ_INT(m_Sounds, 2);
            }
            Arena_Free(&fixture.arena);
        }
    }
    g_Settings = saved;
}

TEST(debouncing_does_not_reuse_a_page_confirmation_for_the_next_wait)
{
    const SETTINGS saved = g_Settings;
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
            g_Settings.fix_debouncing = fix != 0;
            Cutscene_Begin(&fixture.script);
            m_Music = kind != 0;
            CHECK(!M_Poll(0).complete);
            CHECK_EQ_INT(M_Edge(&fixture, GAME_KEY_SHOT).complete, fix == 0);
            CHECK_EQ_INT(m_Sounds, fix != 0 ? 1 : 2);
            if (fix != 0) {
                for (size_t edge = 0; edge < 10; edge++) {
                    CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
                }
                CHECK_EQ_INT(m_Sounds, 1);
                M_Edge(&fixture, 0);
                CHECK(M_Edge(&fixture, GAME_KEY_SHOT).complete);
                CHECK_EQ_INT(m_Sounds, 2);
            }
            Arena_Free(&fixture.arena);
        }
    }
    g_Settings = saved;
}
