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

bool Audio_IsSongFaded(void)
{
    return m_Faded;
}

static void M_Assets(const ALLOCATOR *const allocator, SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->background.width = 640;
    out->background.height = 400;
    out->background.pixels = Allocator_AllocZ(allocator, 640 * 400);
    for (size_t rank = 0; rank < 4; rank++) {
        SPRITE_BANK *const bank = &out->ranks[rank];
        bank->width = 320;
        bank->height = 88;
        bank->count = 1;
        bank->pixels =
            Allocator_AllocZ(allocator, 320 * 88 * sizeof(SPRITE_PIXEL));
    }
    for (size_t bank = 0; bank < 2; bank++) {
        BFNT *const font_bank = &out->alphabet[bank];
        font_bank->width = font_bank->height = 32;
        font_bank->count = 49;
        font_bank->bits_per_pixel = 4;
        font_bank->pixels = Allocator_AllocZ(allocator, 32 * 32 * 49);
    }
}

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    m_EventCount = 0;
    m_Faded = false;
    Arena_Init(&fixture->arena, "TH03 scores test", 4 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    M_Assets(allocator, &fixture->assets);
    memset((uint8_t *)fixture->assets.background.pixels, 2, 640 * 400);
    for (size_t bank = 0; bank < 2; bank++) {
        uint8_t *const glyphs =
            (uint8_t *)fixture->assets.alphabet[bank].pixels;
        for (size_t glyph = 0; glyph < 49; glyph++) {
            glyphs[glyph * 32 * 32] =
                bank == 1 ? 1 + glyph % 15 : 4 + glyph % 3;
        }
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

static void M_Run(FIXTURE *const fixture, const uint32_t score)
{
    fixture->session.stage = 4;
    fixture->session.credits = 3;
    fixture->session.paletted[0] = 1;
    uint32_t digits = score;
    for (size_t digit = 0; digit < 8; digit++) {
        fixture->session.scores[0][digit] = digits % 10;
        digits /= 10;
    }
    for (size_t place = 0; place < 10; place++) {
        fixture->scores.sections[0].records[place].score =
            1000 - (uint32_t)place * 100;
        fixture->scores.sections[0].records[place].leading_digit =
            (uint8_t)place;
    }
}

static void M_Entry(FIXTURE *const fixture)
{
    M_Begin(fixture);
    for (size_t edge = 0; edge < 35; edge++) {
        M_Edge(fixture, 0);
    }
}

static void M_Key(FIXTURE *const fixture, const uint16_t keys)
{
    M_Edge(fixture, keys);
    M_Edge(fixture, 0);
}

TEST(insertion_keeps_equal_score_order_and_copies_complete_records)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(&fixture, 500);
    fixture.session.credits = 0;
    fixture.session.paletted[0] = 5;
    fixture.session.stage = 99;
    fixture.scores.sections[0].records[5].continues = 1;
    const HIGH_SCORE_RECORD displaced = fixture.scores.sections[0].records[6];
    M_Begin(&fixture);
    const HIGH_SCORE_SECTION *const section = &fixture.scores.sections[0];
    CHECK_EQ_INT(section->records[5].score, 500);
    CHECK_EQ_INT(section->records[5].continues, 1);
    CHECK_EQ_STR(section->records[6].name, "        ");
    CHECK_EQ_INT(section->records[6].score, 500);
    CHECK_EQ_INT(section->records[6].continues, 3);
    CHECK_EQ_INT(section->records[6].character, 3);
    CHECK_EQ_INT(section->records[6].stage, 99);
    CHECK_EQ_INT(section->records[6].leading_digit, displaced.leading_digit);
    CHECK(memcmp(&section->records[7], &displaced, sizeof(displaced)) == 0);
    Arena_Free(&fixture.arena);
}

TEST(unqualified_scores_skip_entry_and_keep_the_complete_table)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(&fixture, 100);
    const HIGH_SCORES before = fixture.scores;
    M_Entry(&fixture);
    CHECK(memcmp(&fixture.scores, &before, sizeof(before)) == 0);
    CHECK(M_Edge(&fixture, GAME_KEY_SHOT).sensed);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK(!M_Edge(&fixture, 0).complete);
    }
    CHECK(M_Edge(&fixture, 0).complete);
    Arena_Free(&fixture.arena);
}

TEST(name_confirmation_locks_backspace_and_end_preserve_readable_text)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(&fixture, 2000);
    M_Entry(&fixture);
    HIGH_SCORE_RECORD *const record = &fixture.scores.sections[0].records[0];
    M_Edge(&fixture, GAME_KEY_SHOT);
    M_Edge(&fixture, GAME_KEY_SHOT);
    CHECK_EQ_STR(record->name, "A       ");
    M_Edge(&fixture, 0);
    M_Key(&fixture, GAME_KEY_RIGHT);
    M_Key(&fixture, GAME_KEY_SHOT);
    CHECK_EQ_STR(record->name, "AB      ");
    M_Edge(&fixture, GAME_KEY_BOMB);
    M_Edge(&fixture, GAME_KEY_BOMB);
    CHECK_EQ_STR(record->name, "A       ");
    M_Edge(&fixture, 0);
    M_Key(&fixture, GAME_KEY_RIGHT);
    M_Key(&fixture, GAME_KEY_SHOT);
    CHECK_EQ_STR(record->name, "AC      ");
    M_Key(&fixture, GAME_KEY_UP);
    M_Key(&fixture, GAME_KEY_LEFT);
    M_Key(&fixture, GAME_KEY_LEFT);
    M_Key(&fixture, GAME_KEY_LEFT);
    M_Key(&fixture, GAME_KEY_SHOT);
    CHECK_EQ_STR(record->name, "AC      ");
    CHECK_EQ_INT(record->leading_digit, 0);
    M_Edge(&fixture, GAME_KEY_CANCEL);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK(!M_Edge(&fixture, 0).save_scores);
    }
    CHECK(M_Edge(&fixture, 0).save_scores);
    Arena_Free(&fixture.arena);
}

TEST(eighth_character_and_simultaneous_backspace_keep_all_eight_letters)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(&fixture, 2000);
    M_Entry(&fixture);
    for (size_t letter = 0; letter < 8; letter++) {
        if (letter != 0) {
            M_Key(&fixture, (letter & 1) != 0 ? GAME_KEY_RIGHT : GAME_KEY_LEFT);
        }
        M_Key(&fixture, GAME_KEY_SHOT | (letter == 7 ? GAME_KEY_BOMB : 0));
    }
    CHECK_EQ_STR(fixture.scores.sections[0].records[0].name, "ABABABAB");
    Arena_Free(&fixture.arena);
}

// clang-format off
static const char *const m_CharacterNames[] = {
    "REIMU   ",
    "MIMA    ",
    "MARISA  ",
    "ELEN    ",
    "KOTOHIME",
    "KANA    ",
    "RIKAKO  ",
    "CHIYURI ",
    "YUMEMI  ",
};
// clang-format on

TEST(eight_identical_letters_use_the_compiled_character_name)
{
    for (uint8_t character = 0; character < 9; character++) {
        FIXTURE fixture;
        M_Init(&fixture);
        M_Run(&fixture, 2000);
        fixture.session.paletted[0] = character * 2 + 1;
        M_Entry(&fixture);
        for (size_t letter = 0; letter < 8; letter++) {
            M_Key(&fixture, GAME_KEY_SHOT);
        }
        CHECK_EQ_STR(
            fixture.scores.sections[0].records[0].name,
            m_CharacterNames[character]);
        Arena_Free(&fixture.arena);
    }
}

TEST(direction_repeat_begins_at_32_and_question_blocks_vertical_moves)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(&fixture, 2000);
    M_Entry(&fixture);
    for (size_t held = 0; held < 32; held++) {
        M_Edge(&fixture, GAME_KEY_RIGHT);
    }
    M_Edge(&fixture, GAME_KEY_RIGHT);
    M_Key(&fixture, GAME_KEY_SHOT);
    CHECK_EQ_STR(fixture.scores.sections[0].records[0].name, "C       ");
    M_Key(&fixture, GAME_KEY_DOWN);
    M_Key(&fixture, GAME_KEY_DOWN);
    for (size_t right = 0; right < 11; right++) {
        M_Key(&fixture, GAME_KEY_RIGHT);
    }
    M_Key(&fixture, GAME_KEY_UP | GAME_KEY_DOWN);
    M_Key(&fixture, GAME_KEY_SHOT);
    CHECK_EQ_STR(fixture.scores.sections[0].records[0].name, "C?      ");
    Arena_Free(&fixture.arena);
}

TEST(registration_preserves_process_counters_and_resets_only_delay_loops)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fixture.clock.count1 = 900;
    fixture.clock.count2 = 1200;
    M_Begin(&fixture);
    CHECK_EQ_INT(fixture.clock.count1, 900);
    CHECK_EQ_INT(fixture.clock.count2, 1200);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).sensed);
    }
    CHECK_EQ_INT(fixture.clock.count1, 934);
    CHECK(M_Edge(&fixture, GAME_KEY_SHOT).sensed);
    CHECK_EQ_INT(fixture.clock.count1, 0);
    CHECK_EQ_INT(fixture.clock.count2, 1235);
    CHECK(M_Edge(&fixture, 0).sensed);
    CHECK_EQ_INT(fixture.clock.count1, 0);
    CHECK_EQ_INT(fixture.clock.count2, 1236);
    CHECK(M_Edge(&fixture, GAME_KEY_CANCEL).sensed);
    CHECK_EQ_INT(fixture.clock.count1, 1);
    CHECK_EQ_INT(fixture.clock.count2, 1237);
    CHECK(!M_Edge(&fixture, 0).sensed);
    CHECK_EQ_INT(fixture.clock.count1, 2);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_does_not_enter_a_name_letter_with_the_previous_scene_key)
{
    for (size_t fix = 0; fix < 2; fix++) {
        FIXTURE fixture;
        M_Init(&fixture);
        M_Run(&fixture, 5000);
        fixture.session.options.fix_debouncing = fix != 0;
        M_Begin(&fixture);
        for (size_t edge = 0; edge < 60; edge++) {
            M_Edge(&fixture, GAME_KEY_SHOT);
        }
        HIGH_SCORE_RECORD *const entry = &fixture.scores.sections[0].records[0];
        CHECK_EQ_INT(entry->name[0], fix != 0 ? ' ' : 'A');
        CHECK_EQ_INT(entry->name[1], ' ');
        if (fix != 0) {
            M_Edge(&fixture, 0);
            M_Edge(&fixture, GAME_KEY_SHOT);
            for (size_t edge = 0; edge < 20; edge++) {
                M_Edge(&fixture, GAME_KEY_SHOT);
            }
            CHECK_EQ_INT(entry->name[0], 'A');
            CHECK_EQ_INT(entry->name[1], ' ');
        }
        Arena_Free(&fixture.arena);
    }
}
