#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/scenes/ending.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
    CUTSCENE_COMMAND stop;
} FIXTURE;

// What one update did: requested the next scene, or kept its input.
typedef struct {
    bool complete;
    bool sensed;
} STEP;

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

// Starts a story cleared with player zero's character ID 1, three credits
// and seed 2000.
static void M_Session(const SETTINGS *const settings)
{
    Settings_Set(settings);
    Session_Init();
    Session_SelectCharacter(0, 1);
    Session_Reseed(2000);
    CHECK(Result_Ignore(Session_ChooseOpponents()));
}

// Checks that every song loaded is the ending's.
static void M_CheckSongs(void)
{
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, MUSIC_ENDING),
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, FAKE_AUDIO_ANY));
}

static void M_Begin(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    M_Session(&(const SETTINGS) {});
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Fake_Reset();
    FakeAudio_Reset();
    fake_Audio.song_faded = true;
    Arena_Create(&fixture->arena, "Ending test", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    M_Assets(allocator, &fake_Assets.ending);
    fixture->stop.kind = CUTSCENE_END;
    fake_Assets.cutscenes.endings[0] = (CUTSCENE_SCRIPT) {
        .commands = &fixture->stop,
        .count = 1,
    };
    Video_Init(allocator);
    Text_InitRam();
    Palette_Bind(Video_SetDac);
    CHECK(Result_Ignore(g_SceneEnding.begin(SCENE_WINNER)));
    M_CheckSongs();
}

static STEP M_Poll(const uint16_t keys)
{
    fake_Input = (INPUT_FRAME) { .single = keys };
    Fake_Reset();
    g_SceneEnding.update();
    M_CheckSongs();
    const bool complete = Fake_CallCount("Scene_Notify") > 0;
    CHECK(!complete || fake_Scene.event == SCENE_EVENT_ENTER_SCORE);
    return (STEP) {
        .complete = complete,
        .sensed = Fake_CallCount("Input_Keep") > 0,
    };
}

static STEP M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return M_Poll(keys);
}

TEST(story_delay_fade_and_volume_wait_precede_the_first_page_flip)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    fake_Audio.song_faded = false;
    for (size_t edge = 0; edge < 95; edge++) {
        CHECK(!M_Edge(GAME_KEY_OK).complete);
    }
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY), 0);
    M_Edge(0);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY), 1);
    CHECK_EQ_INT(FakeAudio_GetValue(FAKE_AUDIO_FADE_SONG, 0), 16);
    for (size_t edge = 0; edge < 69; edge++) {
        M_Edge(0);
    }
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 0);
    fake_Audio.song_faded = true;
    M_Poll(0);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->pages[0][0], 8);
    CHECK_EQ_INT(g_Video->pages[1][0], 8);
    M_Edge(0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    uint8_t *const before = Arena_Alloc(&fixture.arena, VIDEO_VISIBLE_SIZE);
    memcpy(before, g_Video->pages[0], VIDEO_VISIBLE_SIZE);
    for (size_t poll = 0; poll < 5; poll++) {
        CHECK(!M_Poll(0).sensed);
        CHECK_EQ_INT(memcmp(before, g_Video->pages[0], VIDEO_VISIBLE_SIZE), 0);
    }
    M_Edge(0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    Arena_Free(&fixture.arena);
}

TEST(held_input_obeys_verdict_lockout_and_the_original_fade_length)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    for (size_t edge = 1; edge < 5778; edge++) {
        CHECK(!M_Edge(GAME_KEY_OK).complete);
        if (edge == 5578) {
            CHECK_EQ_INT(
                FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY), 1);
        }
        if (edge == 5579) {
            CHECK_EQ_INT(
                FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY), 2);
            CHECK_EQ_INT(FakeAudio_GetValue(FAKE_AUDIO_FADE_SONG, 1), 8);
        }
    }
    CHECK(M_Edge(GAME_KEY_OK).complete);
    CHECK_EQ_INT(g_Palette->tone, 1);
    CHECK_EQ_INT(g_Session->seed, 2000);
    CHECK_EQ_INT(g_Session->skill, 70);
    CHECK_EQ_INT(g_Session->credits, 3);
    CHECK_EQ_INT(g_Session->stage, STAGE_CLEAR);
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
    CHECK(Result_Ignore(g_SceneEnding.begin(SCENE_WINNER)));
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(g_Video->pages[0][350 * 640 + 100], 15);
    for (size_t edge = 0; edge < 96; edge++) {
        M_Edge(0);
    }
    CHECK_EQ_INT(g_Video->pages[0][350 * 640 + 100], 0);
    CHECK_EQ_INT(g_Video->pages[1][350 * 640 + 100], 14);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_does_not_queue_a_verdict_key_held_across_the_lockout)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    M_Session(&(const SETTINGS) { .fix_debouncing = true });
    for (size_t edge = 1; edge < 5350; edge++) {
        CHECK(!M_Edge(GAME_KEY_SHOT).complete);
    }
    CHECK(!M_Edge(0).complete);
    for (size_t edge = 5351; edge < 6000; edge++) {
        CHECK(!M_Edge(GAME_KEY_SHOT).complete);
    }
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY), 1);
    M_Edge(0);
    bool complete = false;
    for (size_t edge = 0; edge < 210; edge++) {
        complete |= M_Edge(GAME_KEY_SHOT).complete;
    }
    CHECK(complete);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY), 2);
    CHECK_EQ_INT(FakeAudio_GetValue(FAKE_AUDIO_FADE_SONG, 1), 8);
    Arena_Free(&fixture.arena);
}
