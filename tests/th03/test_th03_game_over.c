#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/video.h"
#include "th03/scenes/game_over.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
} FIXTURE;

// Checks that every song loaded is the game over's and every fade runs at
// speed 3.
static void M_CheckSongs(void)
{
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, MUSIC_GAME_OVER),
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, FAKE_AUDIO_ANY));
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_FADE_SONG, 3),
        FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY));
}

static void M_Assets(
    const ALLOCATOR *const allocator, GAME_OVER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->continuing.width = out->over.width = 640;
    out->continuing.height = out->over.height = 400;
    out->continuing.pixels = Allocator_AllocZ(allocator, 640 * 400);
    out->over.pixels = Allocator_AllocZ(allocator, 640 * 400);
    out->choices = (SPRITE_BANK) {
        96,
        41,
        4,
        Allocator_AllocZ(allocator, 96 * 41 * 4 * sizeof(SPRITE_PIXEL)),
    };
    for (size_t digit = 0; digit < 4; digit++) {
        out->digits[digit].advance = 8;
    }
}

// Starts a story at stage 4 with no lives, credits left and sevens in
// player zero's score.
static void M_Session(const uint8_t credits, const SETTINGS *const settings)
{
    Settings_Set(settings);
    Session_Init();
    Session_BeginStory();
    Session_SelectCharacter(0, 1);
    CHECK(Result_Ignore(Session_ChooseOpponents()));
    for (uint8_t used = credits; used < 3; used++) {
        Session_UseCredit();
    }
    for (uint8_t stage = 0; stage < 4; stage++) {
        Session_AdvanceStage();
    }
    const uint8_t sevens[8] = { 7, 7, 7, 7, 7, 7, 7, 7 };
    Session_StoreScore(0, sevens);
    Session_LoseLife();
    Session_LoseLife();
}

static void M_Init(FIXTURE *const fixture, const uint8_t credits)
{
    memset(fixture, 0, sizeof(*fixture));
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Fake_Reset();
    FakeAudio_Reset();
    Arena_Create(&fixture->arena, "Game Over test", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    M_Assets(allocator, &fake_Assets.game_over);
    memset((uint8_t *)fake_Assets.game_over.continuing.pixels, 2, 640 * 400);
    memset((uint8_t *)fake_Assets.game_over.over.pixels, 3, 640 * 400);
    SPRITE_PIXEL *const choices =
        (SPRITE_PIXEL *)fake_Assets.game_over.choices.pixels;
    for (size_t cel = 0; cel < 4; cel++) {
        choices[cel * 96 * 41] =
            (SPRITE_PIXEL) { .color = 4 + cel, .clear = true, .active = true };
    }
    for (size_t digit = 0; digit < 4; digit++) {
        fake_Assets.game_over.digits[digit].advance = 8;
        fake_Assets.game_over.digits[digit].rows[digit] = 0x8000;
    }
    M_Session(credits, &(const SETTINGS) {});
    Video_Init(allocator);
    Palette_Bind(Video_SetDac);
    CHECK(Result_Ignore(g_SceneGameOver.begin(SCENE_HIGH_SCORES)));
    M_CheckSongs();
    CHECK_EQ_INT(g_Session->scores[0][0], 0);
    CHECK_EQ_INT(g_Session->scores[1][7], 0);
}

// What one update did: the event it notified, FAKE_SCENE_NO_EVENT for none, and
// whether it kept its input.
typedef struct {
    SCENE_EVENT next;
    bool sensed;
} STEP;

// Updates the scene with keys held.
static STEP M_Poll(const uint16_t keys)
{
    fake_Input = (INPUT_FRAME) { .single = keys };
    Fake_Reset();
    g_SceneGameOver.update();
    M_CheckSongs();
    return (STEP) {
        .next = Fake_CallCount("Scene_Notify") > 0 //
            ? fake_Scene.event
            : FAKE_SCENE_NO_EVENT,
        .sensed = Fake_CallCount("Input_Keep") > 0,
    };
}

static STEP M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return M_Poll(keys);
}

static void M_Advance(const uint64_t target)
{
    while (g_WaitVSync->edges < target) {
        CHECK_EQ_INT(M_Edge(0).next, FAKE_SCENE_NO_EVENT);
    }
}

TEST(held_confirm_precedes_cancel_and_accepts_the_last_credit)
{
    FIXTURE fixture;
    M_Init(&fixture, 1);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 192], 4);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 352], 7);
    for (size_t edge = 0; edge < 17; edge++) {
        CHECK(!M_Edge(GAME_KEY_OK | GAME_KEY_CANCEL).sensed);
    }
    CHECK(M_Edge(GAME_KEY_OK | GAME_KEY_CANCEL).sensed);
    CHECK_EQ_INT(g_Session->credits, 0);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY), 1);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 0);
    CHECK_EQ_INT(g_Video->pages[0][371 * 640 + 576], 15);
    M_Advance(35);
    CHECK_EQ_INT(M_Edge(0).next, SCENE_EVENT_CONTINUE);
    CHECK_EQ_INT(g_Session->stage, 3);
    CHECK_EQ_INT(g_Session->lives, 2);
    CHECK_EQ_INT(g_Video->pages[0][0], 3);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_STOP_SONG, FAKE_AUDIO_ANY), 1);
    CHECK_EQ_INT(M_Poll(0).next, SCENE_EVENT_CONTINUE);
    Arena_Free(&fixture.arena);
}

TEST(direction_locks_until_release_and_declining_restores_stage_and_lives)
{
    FIXTURE fixture;
    M_Init(&fixture, 3);
    M_Advance(18);
    CHECK(M_Edge(GAME_KEY_LEFT).sensed);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 192], 6);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 352], 5);
    M_Poll(0);
    M_Poll(GAME_KEY_RIGHT);
    M_Edge(GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 192], 6);
    M_Edge(0);
    M_Edge(GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 192], 4);
    CHECK(M_Edge(GAME_KEY_CANCEL).sensed);
    M_Advance(41);
    CHECK_EQ_INT(g_Session->credits, 3);
    CHECK_EQ_INT(g_Session->stage, 3);
    CHECK_EQ_INT(g_Session->lives, 2);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 1);
    M_Advance(140);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).next, SCENE_EVENT_DONE);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_STOP_SONG, FAKE_AUDIO_ANY), 3);
    Arena_Free(&fixture.arena);
}

TEST(no_credits_skips_choices_and_keeps_the_advanced_stage)
{
    FIXTURE fixture;
    M_Init(&fixture, 0);
    CHECK_EQ_INT(g_Video->pages[0][0], 3);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 1);
    for (size_t edge = 0; edge < 99; edge++) {
        const STEP events = M_Edge(GAME_KEY_OK);
        CHECK(!events.sensed);
        CHECK_EQ_INT(events.next, FAKE_SCENE_NO_EVENT);
    }
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).next, SCENE_EVENT_DONE);
    CHECK_EQ_INT(g_Session->stage, 4);
    CHECK_EQ_INT(g_Session->lives, 0);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_FADE_SONG, FAKE_AUDIO_ANY), 0);
    Arena_Free(&fixture.arena);
}

TEST(game_over_measure_wait_resumes_on_a_busy_poll)
{
    FIXTURE fixture;
    M_Init(&fixture, 0);
    fake_Audio.music_on = true;
    M_Advance(18);
    M_Advance(120);
    CHECK_EQ_INT(g_Palette->tone, 100);
    fake_Audio.song_measure = 3;
    CHECK_EQ_INT(M_Poll(0).next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Advance(137);
    CHECK_EQ_INT(M_Edge(0).next, SCENE_EVENT_DONE);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_keeps_credits_until_a_new_confirm_after_the_entry_fade)
{
    for (size_t fix = 0; fix < 2; fix++) {
        FIXTURE fixture;
        M_Init(&fixture, 3);
        M_Session(3, &(const SETTINGS) { .fix_debouncing = fix != 0 });
        CHECK(Result_Ignore(g_SceneGameOver.begin(SCENE_HIGH_SCORES)));
        M_CheckSongs();
        for (size_t edge = 0; edge < 100; edge++) {
            M_Edge(GAME_KEY_SHOT);
        }
        CHECK_EQ_INT(g_Session->credits, fix != 0 ? 3 : 2);
        if (fix != 0) {
            M_Edge(0);
            M_Edge(GAME_KEY_SHOT);
            CHECK_EQ_INT(g_Session->credits, 2);
            for (size_t edge = 0; edge < 18; edge++) {
                M_Edge(GAME_KEY_SHOT);
            }
            CHECK_EQ_INT(M_Poll(GAME_KEY_SHOT).next, SCENE_EVENT_CONTINUE);
            CHECK_EQ_INT(g_Session->credits, 2);
        }
        Arena_Free(&fixture.arena);
    }
}
