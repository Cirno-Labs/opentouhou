#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/high_scores.h"
#include "th03/scenes/high_scores.h"

#include "core/base/arena.h"
#include "core/host.h"
#include "core/io/file.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
} FIXTURE;

static VFS *m_OriginalFiles;
static char *m_ScoresPath;
static HIGH_SCORES m_Table;

// Writes m_Table as the user's YUME.NEM and loads it into the scene.
static void M_LoadScores(void)
{
    if (m_OriginalFiles == nullptr) {
        char *const original_dir = TestDir_Prepare("original");
        char *const user_dir = TestDir_Prepare("user");
        m_OriginalFiles = Vfs_Create(&g_HeapAllocator);
        fake_ProgramUserFiles = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(
            Vfs_MountDir(m_OriginalFiles, "", original_dir, 0, false)));
        CHECK(Result_Ignore(
            Vfs_MountDir(fake_ProgramUserFiles, "", user_dir, 0, true)));
        m_ScoresPath = TestDir_Join(user_dir, "YUME.NEM");
        Mem_Free(original_dir);
        Mem_Free(user_dir);
    }
    CHECK(Result_Ignore(Saves_SaveHighScores(fake_ProgramUserFiles, &m_Table)));
    fake_ProgramFiles = m_OriginalFiles;
    CHECK(Result_Ignore(g_SceneHighScores.init()));
}

static void M_Assets(
    const ALLOCATOR *const allocator, HIGH_SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->background.width = 640;
    out->background.height = 400;
    out->background.pixels = Allocator_AllocZ(allocator, 640 * 400);
    for (size_t difficulty = 0; difficulty < 4; difficulty++) {
        SPRITE_BANK *const bank = &out->difficulties[difficulty];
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

// Starts the story the scores screen reads: difficulty and debouncing from the
// settings, player zero's character ID, the credits left, the stage and
// player zero's score. STAGE_NONE leaves the stage a view sets.
static void M_Session(
    const SETTINGS *const settings, const uint8_t paletted,
    const uint8_t credits, const uint8_t stage, uint32_t score)
{
    Settings_Set(settings);
    Session_Init();
    Session_BeginStory();
    Session_SelectCharacter(0, paletted);
    CHECK(Result_Ignore(Session_ChooseOpponents()));
    Session_Reseed(0x12345678);
    for (uint8_t used = credits; used < 3; used++) {
        Session_UseCredit();
    }
    if (stage == STAGE_NONE) {
        Session_MarkScoresView(true);
        Session_MarkScoresView(false);
    } else if (stage == STAGE_CLEAR) {
        Session_FinishStory();
    } else {
        for (uint8_t i = 0; i < stage; i++) {
            Session_AdvanceStage();
        }
    }
    uint8_t digits[8];
    for (size_t digit = 0; digit < 8; digit++) {
        digits[digit] = (uint8_t)(score % 10);
        score /= 10;
    }
    Session_StoreScore(0, digits);
}

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Fake_Reset();
    FakeAudio_Reset();
    Arena_Create(&fixture->arena, "TH03 scores test", 4 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    M_Assets(allocator, &fake_Assets.scores);
    memset((uint8_t *)fake_Assets.scores.background.pixels, 2, 640 * 400);
    for (size_t bank = 0; bank < 2; bank++) {
        uint8_t *const glyphs =
            (uint8_t *)fake_Assets.scores.alphabet[bank].pixels;
        for (size_t glyph = 0; glyph < 49; glyph++) {
            glyphs[glyph * 32 * 32] =
                bank == 1 ? 1 + glyph % 15 : 4 + glyph % 3;
        }
    }
    TEXT_GLYPH *const label = Arena_AllocZ(&fixture->arena, sizeof(*label));
    label->advance = 8;
    label->rows[0] = 0x8000;
    for (size_t character = 0; character < 10; character++) {
        fake_Assets.scores.characters[character] = (FONTS_TEXT) { label, 1 };
    }
    for (size_t difficulty = 0; difficulty < 4; difficulty++) {
        SPRITE_PIXEL *const difficulty_pixels =
            (SPRITE_PIXEL *)fake_Assets.scores.difficulties[difficulty].pixels;
        difficulty_pixels[0] = (SPRITE_PIXEL) {
            .color = 4 + difficulty,
            .clear = true,
            .active = true,
        };
        HIGH_SCORE_LIST *const list = &m_Table.lists[difficulty];
        list->clear_marker = 18;
        for (size_t place = 0; place < 10; place++) {
            HIGH_SCORE *const entry = &list->entries[place];
            memcpy(entry->name, "AMNZ09!?", 9);
            entry->score = 12345678;
            entry->continues = 3;
            entry->stage = 99;
        }
    }
    Video_Init(allocator);
    Text_InitRam();
    Palette_Bind(Video_SetDac);
    M_Session(&(const SETTINGS) {}, 1, 0, STAGE_NONE, 0);
    M_LoadScores();
}

// What one update did: the event it notified, FAKE_SCENE_NO_EVENT for none,
// whether it kept its input and whether it asked to save the scores.
typedef struct {
    SCENE_EVENT next;
    bool sensed;
    bool save_scores;
} STEP;

// Checks that every song loaded is the scores' and every fade runs at
// speed 16.
static void M_CheckSongs(void)
{
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, MUSIC_SCORE),
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, FAKE_AUDIO_ANY));
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_FADE_SONG, 16),
        FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY));
}

// Enters the scores from from, after the music stops; the event log
// starts after that stop.
static void M_Begin(const SCENE from)
{
    CHECK(Result_Ignore(g_SceneHighScores.begin(from)));
    M_CheckSongs();
    CHECK(fake_Audio.count >= 1);
    CHECK_EQ_INT(fake_Audio.calls[0].kind, FAKE_AUDIO_STOP_SONG);
    CHECK_EQ_INT(Fake_CallCount("Host_RequestSaveSettings"), 1);
    fake_Audio.count--;
    memmove(
        fake_Audio.calls, fake_Audio.calls + 1,
        fake_Audio.count * sizeof(fake_Audio.calls[0]));
}

// Updates the scores with keys held.
static STEP M_Poll(const uint16_t keys)
{
    fake_Input = (INPUT_FRAME) { .single = keys };
    Fake_Reset();
    Result_Ignore(File_Remove(m_ScoresPath));
    g_SceneHighScores.update();
    M_CheckSongs();
    CHECK(Result_Ignore(HighScores_FlushSaves()));
    return (STEP) {
        .next = Fake_CallCount("Scene_Notify") > 0 //
            ? fake_Scene.event
            : FAKE_SCENE_NO_EVENT,
        .sensed = Fake_CallCount("Input_Keep") > 0,
        .save_scores = File_Exists(m_ScoresPath),
    };
}

static STEP M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return M_Poll(keys);
}

// Sets the counters through the wait verbs, as the VSyncs would.
static void M_SetCounters(const uint16_t count1, const uint16_t count2)
{
    Wait_BeginProgram();
    for (uint16_t edge = count1; edge < count2; edge++) {
        Wait_VSync();
    }
    Wait_ResetFrame();
    for (uint16_t edge = 0; edge < count1; edge++) {
        Wait_VSync();
    }
}

TEST(a_cleared_difficulty_unlocks_the_characters)
{
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK(!g_Session->characters_unlocked);
    m_Table.lists[2].clear_marker = 99;
    M_LoadScores();
    CHECK(g_Session->characters_unlocked);
}

TEST(invalid_scores_fail_the_scene_init)
{
    FIXTURE fixture;
    M_Init(&fixture);
    FILE *const file = fopen(m_ScoresPath, "wb");
    CHECK(file != nullptr);
    fputs("not a score file", file);
    fclose(file);
    CHECK(!Result_Ignore(g_SceneHighScores.init()));
}

TEST(rows_draw_readable_names_numbers_and_labels_over_the_clean_back_page)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Session(&(const SETTINGS) { .difficulty = 3 }, 1, 0, STAGE_NONE, 0);
    M_Begin(SCENE_ENDING);
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(fake_Audio.count, 2);
    CHECK_EQ_INT(fake_Audio.calls[0].kind, FAKE_AUDIO_LOAD_SONG);
    CHECK_EQ_INT(fake_Audio.calls[1].kind, FAKE_AUDIO_START_SONG);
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
    M_Begin(SCENE_ENDING);
    for (size_t poll = 0; poll < 10; poll++) {
        CHECK(!M_Poll(GAME_KEY_SHOT).sensed);
    }
    for (size_t edge = 0; edge < 35; edge++) {
        CHECK_EQ_INT(M_Edge(GAME_KEY_SHOT).next, FAKE_SCENE_NO_EVENT);
    }
    CHECK_EQ_INT(fake_Audio.count, 2);
    CHECK(M_Edge(0).sensed);
    CHECK(M_Edge(GAME_KEY_CANCEL).sensed);
    CHECK_EQ_INT(fake_Audio.count, 3);
    CHECK_EQ_INT(fake_Audio.calls[2].kind, FAKE_AUDIO_FADE_SONG);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK(!M_Edge(0).save_scores);
    }
    const STEP save = M_Edge(0);
    CHECK(save.save_scores);
    CHECK_EQ_INT(save.next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_HighScores->lists[0].keys[0], 0x5e);
    CHECK_EQ_INT(g_HighScores->lists[0].keys[1], 0x0e);
    CHECK_EQ_INT(g_HighScores->lists[0].reserved, 0x10);
    CHECK_EQ_INT(g_Session->seed, 0x12345678);
    CHECK(!M_Poll(GAME_KEY_SHOT).save_scores);
    fake_Audio.song_faded = true;
    CHECK(M_Poll(GAME_KEY_SHOT).next != FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(fake_Audio.calls[3].kind, FAKE_AUDIO_STOP_SONG);
    CHECK(M_Poll(GAME_KEY_SHOT).next != FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(fake_Audio.count, 4);
    Arena_Free(&fixture.arena);
}

TEST(
    existing_credits_skip_the_music_fade_and_all_difficulties_keep_their_clear_state)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Session(&(const SETTINGS) { .difficulty = 2 }, 1, 3, STAGE_NONE, 0);
    M_Begin(SCENE_ENDING);
    for (size_t edge = 0; edge < 35; edge++) {
        M_Edge(0);
    }
    M_Edge(GAME_KEY_OK);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK_EQ_INT(M_Edge(0).next, FAKE_SCENE_NO_EVENT);
    }
    const STEP events = M_Edge(0);
    CHECK(events.save_scores);
    CHECK(events.next != FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(fake_Audio.count, 2);
    for (size_t difficulty = 0; difficulty < 4; difficulty++) {
        CHECK_EQ_INT(g_HighScores->lists[difficulty].clear_marker, 18);
        CHECK_EQ_INT(
            g_HighScores->lists[difficulty].keys[0],
            difficulty == 2 ? 0x5e : 0);
    }
    Arena_Free(&fixture.arena);
}

static void M_Run(const uint32_t score)
{
    M_Session(&(const SETTINGS) {}, 1, 3, 4, score);
    for (size_t place = 0; place < 10; place++) {
        m_Table.lists[0].entries[place].score = 1000 - (uint32_t)place * 100;
        m_Table.lists[0].entries[place].leading_digit = (uint8_t)place;
    }
    M_LoadScores();
}

static void M_Entry(void)
{
    M_Begin(SCENE_ENDING);
    for (size_t edge = 0; edge < 35; edge++) {
        M_Edge(0);
    }
}

static void M_Key(const uint16_t keys)
{
    M_Edge(keys);
    M_Edge(0);
}

TEST(insertion_keeps_equal_score_order_and_copies_complete_records)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(500);
    M_Session(&(const SETTINGS) {}, 5, 0, STAGE_CLEAR, 500);
    m_Table.lists[0].entries[5].continues = 1;
    M_LoadScores();
    const HIGH_SCORE displaced = g_HighScores->lists[0].entries[6];
    M_Begin(SCENE_ENDING);
    const HIGH_SCORE_LIST *const list = &g_HighScores->lists[0];
    CHECK_EQ_INT(list->entries[5].score, 500);
    CHECK_EQ_INT(list->entries[5].continues, 1);
    CHECK_EQ_STR(list->entries[6].name, "        ");
    CHECK_EQ_INT(list->entries[6].score, 500);
    CHECK_EQ_INT(list->entries[6].continues, 3);
    CHECK_EQ_INT(list->entries[6].character, 3);
    CHECK_EQ_INT(list->entries[6].stage, 99);
    CHECK_EQ_INT(list->entries[6].leading_digit, displaced.leading_digit);
    CHECK(memcmp(&list->entries[7], &displaced, sizeof(displaced)) == 0);
    Arena_Free(&fixture.arena);
}

TEST(unqualified_scores_skip_entry_and_keep_the_complete_table)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(100);
    const HIGH_SCORES before = *g_HighScores;
    M_Entry();
    CHECK(memcmp(g_HighScores, &before, sizeof(before)) == 0);
    CHECK(M_Edge(GAME_KEY_SHOT).sensed);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK_EQ_INT(M_Edge(0).next, FAKE_SCENE_NO_EVENT);
    }
    CHECK(M_Edge(0).next != FAKE_SCENE_NO_EVENT);
    Arena_Free(&fixture.arena);
}

TEST(name_confirmation_locks_backspace_and_end_preserve_readable_text)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(2000);
    M_Entry();
    const HIGH_SCORE *const entry = &g_HighScores->lists[0].entries[0];
    M_Edge(GAME_KEY_SHOT);
    M_Edge(GAME_KEY_SHOT);
    CHECK_EQ_STR(entry->name, "A       ");
    M_Edge(0);
    M_Key(GAME_KEY_RIGHT);
    M_Key(GAME_KEY_SHOT);
    CHECK_EQ_STR(entry->name, "AB      ");
    M_Edge(GAME_KEY_BOMB);
    M_Edge(GAME_KEY_BOMB);
    CHECK_EQ_STR(entry->name, "A       ");
    M_Edge(0);
    M_Key(GAME_KEY_RIGHT);
    M_Key(GAME_KEY_SHOT);
    CHECK_EQ_STR(entry->name, "AC      ");
    M_Key(GAME_KEY_UP);
    M_Key(GAME_KEY_LEFT);
    M_Key(GAME_KEY_LEFT);
    M_Key(GAME_KEY_LEFT);
    M_Key(GAME_KEY_SHOT);
    CHECK_EQ_STR(entry->name, "AC      ");
    CHECK_EQ_INT(entry->leading_digit, 0);
    M_Edge(GAME_KEY_CANCEL);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK(!M_Edge(0).save_scores);
    }
    CHECK(M_Edge(0).save_scores);
    Arena_Free(&fixture.arena);
}

TEST(eighth_byte_and_simultaneous_backspace_keep_all_eight_letters)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(2000);
    M_Entry();
    for (size_t letter = 0; letter < 8; letter++) {
        if (letter != 0) {
            M_Key((letter & 1) != 0 ? GAME_KEY_RIGHT : GAME_KEY_LEFT);
        }
        M_Key(GAME_KEY_SHOT | (letter == 7 ? GAME_KEY_BOMB : 0));
    }
    CHECK_EQ_STR(g_HighScores->lists[0].entries[0].name, "ABABABAB");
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
        M_Run(2000);
        M_Session(&(const SETTINGS) {}, character * 2 + 1, 3, 4, 2000);
        M_Entry();
        for (size_t letter = 0; letter < 8; letter++) {
            M_Key(GAME_KEY_SHOT);
        }
        CHECK_EQ_STR(
            g_HighScores->lists[0].entries[0].name,
            m_CharacterNames[character]);
        Arena_Free(&fixture.arena);
    }
}

TEST(direction_repeat_begins_at_32_and_question_blocks_vertical_moves)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Run(2000);
    M_Entry();
    for (size_t held = 0; held < 32; held++) {
        M_Edge(GAME_KEY_RIGHT);
    }
    M_Edge(GAME_KEY_RIGHT);
    M_Key(GAME_KEY_SHOT);
    CHECK_EQ_STR(g_HighScores->lists[0].entries[0].name, "C       ");
    M_Key(GAME_KEY_DOWN);
    M_Key(GAME_KEY_DOWN);
    for (size_t right = 0; right < 11; right++) {
        M_Key(GAME_KEY_RIGHT);
    }
    M_Key(GAME_KEY_UP | GAME_KEY_DOWN);
    M_Key(GAME_KEY_SHOT);
    CHECK_EQ_STR(g_HighScores->lists[0].entries[0].name, "C?      ");
    Arena_Free(&fixture.arena);
}

TEST(name_entry_preserves_process_counters_and_resets_only_delay_loops)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_SetCounters(900, 1200);
    M_Begin(SCENE_ENDING);
    CHECK_EQ_INT(g_WaitVSync->count1, 900);
    CHECK_EQ_INT(g_WaitVSync->count2, 1200);
    for (size_t edge = 0; edge < 34; edge++) {
        CHECK(!M_Edge(GAME_KEY_SHOT).sensed);
    }
    CHECK_EQ_INT(g_WaitVSync->count1, 934);
    CHECK(M_Edge(GAME_KEY_SHOT).sensed);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 1235);
    CHECK(M_Edge(0).sensed);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 1236);
    CHECK(M_Edge(GAME_KEY_CANCEL).sensed);
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    CHECK_EQ_INT(g_WaitVSync->count2, 1237);
    CHECK(!M_Edge(0).sensed);
    CHECK_EQ_INT(g_WaitVSync->count1, 2);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_does_not_enter_a_name_letter_with_the_previous_scene_key)
{
    for (size_t fix = 0; fix < 2; fix++) {
        FIXTURE fixture;
        M_Init(&fixture);
        M_Run(5000);
        M_Session(
            &(const SETTINGS) { .fix_debouncing = fix != 0 }, 1, 3, 4, 5000);
        M_Begin(SCENE_ENDING);
        for (size_t edge = 0; edge < 60; edge++) {
            M_Edge(GAME_KEY_SHOT);
        }
        const HIGH_SCORE *const entry = &g_HighScores->lists[0].entries[0];
        CHECK_EQ_INT(entry->name[0], fix != 0 ? ' ' : 'A');
        CHECK_EQ_INT(entry->name[1], ' ');
        if (fix != 0) {
            M_Edge(0);
            M_Edge(GAME_KEY_SHOT);
            for (size_t edge = 0; edge < 20; edge++) {
                M_Edge(GAME_KEY_SHOT);
            }
            CHECK_EQ_INT(entry->name[0], 'A');
            CHECK_EQ_INT(entry->name[1], ' ');
        }
        Arena_Free(&fixture.arena);
    }
}

// Runs the scores from from to their end with OK pressed once the table
// shows; returns the scene they request.
static SCENE_EVENT M_Finish(const SCENE from)
{
    M_Begin(from);
    fake_Audio.song_faded = true;
    for (size_t edge = 0; edge < 200; edge++) {
        const STEP step = M_Edge(edge == 35 ? GAME_KEY_OK : 0);
        if (step.next != FAKE_SCENE_NO_EVENT) {
            return step.next;
        }
    }
    return FAKE_SCENE_NO_EVENT;
}

TEST(a_clear_on_all_credits_before_the_extras_leads_to_the_bonus)
{
    for (uint8_t character = 0; character < 9; character++) {
        for (uint8_t credits = 0; credits <= 3; credits++) {
            FIXTURE fixture;
            M_Init(&fixture);
            M_Session(
                &(const SETTINGS) {}, character * 2 + 1, credits, STAGE_CLEAR,
                0);
            CHECK_EQ_INT(
                M_Finish(SCENE_ENDING),
                credits == 3 && character < 7 //
                    ? SCENE_EVENT_OPEN_BONUS_STORY
                    : SCENE_EVENT_DONE);
            Arena_Free(&fixture.arena);
        }
    }
}

TEST(a_lost_story_continues_and_a_view_returns_to_the_opening)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Session(&(const SETTINGS) {}, 1, 0, 4, 0);
    CHECK_EQ_INT(M_Finish(SCENE_WINNER), SCENE_EVENT_CONTINUE_PROMPT);
    Arena_Free(&fixture.arena);
    M_Init(&fixture);
    M_Session(&(const SETTINGS) {}, 1, 0, 4, 0);
    CHECK_EQ_INT(M_Finish(SCENE_TITLE), SCENE_EVENT_DONE);
    CHECK(g_Session->show_scores);
    Arena_Free(&fixture.arena);
}
