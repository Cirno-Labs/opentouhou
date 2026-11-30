#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/screens/scores.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    SCORES_ASSETS assets;
    HIGH_SCORES scores;
    SESSION session;
    WAIT_CLOCK clock;
} FIXTURE;

static uint8_t m_Events[16];
static size_t m_EventCount;
static bool m_Faded;

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_SCORE);
    m_Events[m_EventCount++] = 0;
}

void Audio_StartSong(void)
{
    m_Events[m_EventCount++] = 1;
}

void Audio_StopSong(void)
{
    m_Events[m_EventCount++] = 2;
}

void Audio_FadeSong(const uint8_t speed)
{
    CHECK_EQ_INT(speed, 16);
    m_Events[m_EventCount++] = 3;
}

bool Audio_SongFaded(void)
{
    return m_Faded;
}

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    m_EventCount = 0;
    m_Faded = false;
    Arena_Init(&fixture->arena, "TH03 scores test", 4 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    CHECK(Result_Ignore(
        Scores_LoadAssets(nullptr, nullptr, allocator, &fixture->assets)));
    memset((uint8_t *)fixture->assets.background.pixels, 2, 640 * 400);
    uint8_t *const glyphs = (uint8_t *)fixture->assets.alphabet[1].pixels;
    for (size_t glyph = 0; glyph < 49; glyph++) {
        glyphs[glyph * 32 * 32] = 1 + glyph % 15;
    }
    TEXT_GLYPH *const label = Arena_AllocZ(&fixture->arena, sizeof(*label));
    label->advance = 8;
    label->rows[0] = 0x8000;
    for (size_t character = 0; character < 10; character++) {
        fixture->assets.characters[character] = (FONTS_TEXT) { label, 1 };
    }
    for (size_t rank = 0; rank < 4; rank++) {
        SPRITE_PIXEL *const rank_pixels =
            (SPRITE_PIXEL *)fixture->assets.ranks[rank].pixels;
        rank_pixels[0] =
            (SPRITE_PIXEL) { .color = 4 + rank, .clear = true, .active = true };
        HIGH_SCORE_SECTION *const section = &fixture->scores.sections[rank];
        section->cleared = 18;
        for (size_t place = 0; place < 10; place++) {
            HIGH_SCORE_RECORD *const record = &section->records[place];
            memcpy(record->name, "AMNZ09!?", 9);
            record->score = 12345678;
            record->continues = 3;
            record->stage = 99;
        }
    }
    Video_Init(allocator);
    Text_InitRam();
    Palette_Init();
    fixture->session.seed = 0x12345678;
    fixture->session.stage = 255;
}

static void M_Begin(FIXTURE *const fixture)
{
    Scores_Begin(
        &fixture->assets, &fixture->scores, &fixture->session, &fixture->clock);
}

static SCORES_EVENTS M_Edge(FIXTURE *const fixture, uint16_t keys)
{
    Wait_VSync(&fixture->clock);
    const INPUT_FRAME input = { .single = keys };
    return Scores_Update(&input);
}

TEST(rows_draw_readable_names_numbers_and_labels_over_the_clean_back_page)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fixture.session.options.rank = 3;
    M_Begin(&fixture);
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(m_EventCount, 2);
    CHECK_EQ_INT(m_Events[0], 0);
    CHECK_EQ_INT(m_Events[1], 1);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 24], 4);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 72], 1);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 96], 13);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 120], 2);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 280], 2);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 296], 4);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 424], 6);
    CHECK_EQ_INT(g_Video->pages[0][112 * 640 + 456], 15);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 568], 4);
    CHECK_EQ_INT(g_Video->pages[1][104 * 640 + 72], 2);
    CHECK_EQ_INT(g_Video->pages[0][312 * 640 + 320], 7);
    Arena_Free(&fixture.arena);
}

TEST(held_entry_key_requires_release_then_press_and_saves_once_after_fade)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin(&fixture);
    const INPUT_FRAME held = { .single = GAME_KEY_SHOT };
    for (size_t poll = 0; poll < 10; poll++) {
        CHECK(!Scores_Update(&held).sensed);
    }
    for (size_t edge = 0; edge < 35; edge++) {
        CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
    }
    CHECK_EQ_INT(m_EventCount, 2);
    CHECK(M_Edge(&fixture, 0).sensed);
    CHECK(M_Edge(&fixture, GAME_KEY_CANCEL).sensed);
    CHECK_EQ_INT(m_EventCount, 3);
    CHECK_EQ_INT(m_Events[2], 3);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK(!M_Edge(&fixture, 0).save_scores);
    }
    const SCORES_EVENTS save = M_Edge(&fixture, 0);
    CHECK(save.save_scores);
    CHECK(!save.complete);
    CHECK_EQ_INT(fixture.scores.sections[0].keys[0], 0x5e);
    CHECK_EQ_INT(fixture.scores.sections[0].keys[1], 0x0e);
    CHECK_EQ_INT(fixture.scores.sections[0].reserved, 0x10);
    CHECK_EQ_INT(fixture.session.seed, 0x12345678);
    CHECK(!Scores_Update(&held).save_scores);
    m_Faded = true;
    CHECK(Scores_Update(&held).complete);
    CHECK_EQ_INT(m_Events[3], 2);
    CHECK(Scores_Update(&held).complete);
    CHECK_EQ_INT(m_EventCount, 4);
    Arena_Free(&fixture.arena);
}

TEST(existing_credits_skip_the_music_fade_and_all_ranks_keep_their_clear_state)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fixture.session.credits = 3;
    fixture.session.options.rank = 2;
    M_Begin(&fixture);
    for (size_t edge = 0; edge < 35; edge++) {
        M_Edge(&fixture, 0);
    }
    M_Edge(&fixture, GAME_KEY_OK);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK(!M_Edge(&fixture, 0).complete);
    }
    const SCORES_EVENTS events = M_Edge(&fixture, 0);
    CHECK(events.save_scores);
    CHECK(events.complete);
    CHECK_EQ_INT(m_EventCount, 2);
    for (size_t rank = 0; rank < 4; rank++) {
        CHECK_EQ_INT(fixture.scores.sections[rank].cleared, 18);
        CHECK_EQ_INT(
            fixture.scores.sections[rank].keys[0], rank == 2 ? 0x5e : 0);
    }
    Arena_Free(&fixture.arena);
}
