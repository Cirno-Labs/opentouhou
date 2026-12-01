#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/screens/ending.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    ENDING_ASSETS assets;
    SESSION session;
    WAIT_CLOCK clock;
    CUTSCENE_COMMAND stop;
    CUTSCENE_SCRIPT story;
} FIXTURE;

static bool m_Faded;
static bool m_Music;
static uint16_t m_Measure;
static uint8_t m_Fades[4];
static size_t m_FadeCount;
static uint8_t m_Starts;

void Audio_FadeSong(const uint8_t speed)
{
    CHECK(m_FadeCount < ARRAY_SIZE(m_Fades));
    m_Fades[m_FadeCount++] = speed;
}

bool Audio_IsSongFaded(void)
{
    return m_Faded;
}

void Audio_StopSong(void)
{
}

void Audio_StartSong(void)
{
    m_Starts++;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_ENDING);
}

bool Audio_IsMusicOn(void)
{
    return m_Music;
}

uint16_t Audio_GetSongMeasure(void)
{
    return m_Measure;
}

void Audio_SwitchSong(const MUSIC_ID song)
{
}

void Audio_PlayEffectNow(const uint8_t id)
{
}

static void M_Assets(const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const SPRITE_PIXEL *const pixels =
        Allocator_AllocZ(allocator, 16 * 16 * sizeof(SPRITE_PIXEL));
    for (size_t i = 0; i < 12; i++) {
        out->pictures[i] = (SPRITE_BANK) { 16, 16, 1, pixels };
    }
    for (size_t i = 0; i < 10; i++) {
        out->digits[i].advance = 16;
    }
    out->unit.advance = 16;
}

static void M_Begin(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    m_Faded = true;
    m_Music = false;
    m_Measure = 0;
    m_FadeCount = m_Starts = 0;
    Arena_Init(&fixture->arena, "Ending test", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    M_Assets(allocator, &fixture->assets);
    fixture->session.paletted[0] = 1;
    fixture->session.credits = 3;
    fixture->session.seed = 2000;
    fixture->session.skill = 70;
    fixture->stop.kind = CUTSCENE_END;
    fixture->story.commands = &fixture->stop;
    fixture->story.count = 1;
    Video_Init(allocator);
    Text_InitRam();
    Palette_Init();
    Ending_Begin(
        &fixture->assets, &fixture->story, &fixture->session, &fixture->clock);
}

static ENDING_EVENTS M_Poll(const uint16_t keys)
{
    const INPUT_FRAME input = { .single = keys };
    return Ending_Update(&input);
}

static ENDING_EVENTS M_Edge(FIXTURE *const fixture, const uint16_t keys)
{
    Wait_VSync(&fixture->clock);
    return M_Poll(keys);
}

TEST(story_delay_fade_and_volume_wait_precede_the_first_page_flip)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    m_Faded = false;
    for (size_t edge = 0; edge < 95; edge++) {
        CHECK(!M_Edge(&fixture, GAME_KEY_OK).complete);
    }
    CHECK_EQ_INT(m_FadeCount, 0);
    M_Edge(&fixture, 0);
    CHECK_EQ_INT(m_FadeCount, 1);
    CHECK_EQ_INT(m_Fades[0], 16);
    for (size_t edge = 0; edge < 69; edge++) {
        M_Edge(&fixture, 0);
    }
    CHECK_EQ_INT(m_Starts, 0);
    m_Faded = true;
    M_Poll(0);
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->pages[0][0], 8);
    CHECK_EQ_INT(g_Video->pages[1][0], 8);
    M_Edge(&fixture, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    uint8_t *const before = Arena_Alloc(&fixture.arena, VIDEO_VISIBLE_SIZE);
    memcpy(before, g_Video->pages[0], VIDEO_VISIBLE_SIZE);
    for (size_t poll = 0; poll < 5; poll++) {
        CHECK(!M_Poll(0).sensed);
        CHECK_EQ_INT(memcmp(before, g_Video->pages[0], VIDEO_VISIBLE_SIZE), 0);
    }
    M_Edge(&fixture, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Arena_Free(&fixture.arena);
}

TEST(held_input_obeys_verdict_lockout_and_the_original_fade_length)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    for (size_t edge = 1; edge < 5778; edge++) {
        CHECK(!M_Edge(&fixture, GAME_KEY_OK).complete);
        if (edge == 5578) {
            CHECK_EQ_INT(m_FadeCount, 1);
        }
        if (edge == 5579) {
            CHECK_EQ_INT(m_FadeCount, 2);
            CHECK_EQ_INT(m_Fades[1], 8);
        }
    }
    CHECK(M_Edge(&fixture, GAME_KEY_OK).complete);
    CHECK_EQ_INT(g_Palette->tone, 1);
    CHECK_EQ_INT(fixture.session.seed, 2000);
    CHECK_EQ_INT(fixture.session.skill, 70);
    CHECK_EQ_INT(fixture.session.credits, 3);
    CHECK(M_Poll(0).complete);
    Arena_Free(&fixture.arena);
}

TEST(battle_mode_entry_clears_all_four_hundred_rows_before_the_story_snapshot)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    Video_SetMode(VIDEO_200_LINES);
    Video_AccessPage(0);
    Video_WritePixel(350 * 640 + 100, 0, 15);
    Video_AccessPage(1);
    Video_WritePixel(350 * 640 + 100, 0, 14);
    Ending_Begin(
        &fixture.assets, &fixture.story, &fixture.session, &fixture.clock);
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(g_Video->pages[0][350 * 640 + 100], 15);
    for (size_t edge = 0; edge < 96; edge++) {
        M_Edge(&fixture, 0);
    }
    CHECK_EQ_INT(g_Video->pages[0][350 * 640 + 100], 0);
    CHECK_EQ_INT(g_Video->pages[1][350 * 640 + 100], 14);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_does_not_queue_a_verdict_key_held_across_the_lockout)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    fixture.session.options.fix_debouncing = true;
    for (size_t edge = 1; edge < 5350; edge++) {
        CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
    }
    CHECK(!M_Edge(&fixture, 0).complete);
    for (size_t edge = 5351; edge < 6000; edge++) {
        CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
    }
    CHECK_EQ_INT(m_FadeCount, 1);
    M_Edge(&fixture, 0);
    bool complete = false;
    for (size_t edge = 0; edge < 210; edge++) {
        complete |= M_Edge(&fixture, GAME_KEY_SHOT).complete;
    }
    CHECK(complete);
    CHECK_EQ_INT(m_FadeCount, 2);
    CHECK_EQ_INT(m_Fades[1], 8);
    Arena_Free(&fixture.arena);
}
