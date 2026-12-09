#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/scenes/winner.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    ARENA arena;
    SPRITE_PIXEL logos[5];
    SPRITE_PIXEL final_logo;
    SPRITE_PIXEL faces[9][2];
    TEXT_GLYPH messages[11];
} FIXTURE;

// Checks that every song loaded is the winner's.
static void M_CheckSongs(void)
{
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, MUSIC_WIN),
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, FAKE_AUDIO_ANY));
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
    Arena_Create(&fixture->arena, "Winner test", 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Text_InitRam();
    Palette_Init(Video_SetDac);
    fake_Assets.winner.logo = (SPRITE_BANK) { 1, 1, 5, fixture->logos };
    fake_Assets.winner.final_logo =
        (SPRITE_BANK) { 1, 1, 1, &fixture->final_logo };
    for (size_t cel = 0; cel < 5; cel++) {
        fixture->logos[cel] =
            (SPRITE_PIXEL) { .color = cel + 1, .clear = true, .active = true };
    }
    fixture->final_logo =
        (SPRITE_PIXEL) { .color = 6, .clear = true, .active = true };
    for (size_t message = 0; message < 11; message++) {
        fixture->messages[message].advance = 16;
        fixture->messages[message].rows[message] = 0x8000;
    }
    for (size_t character = 0; character < 9; character++) {
        fake_Assets.select.portraits[character] =
            (SPRITE_BANK) { 1, 1, 2, fixture->faces[character] };
        for (size_t palette = 0; palette < 2; palette++) {
            fixture->faces[character][palette] = (SPRITE_PIXEL) {
                .color = character + palette + 1,
                .clear = true,
                .active = true,
            };
        }
        for (size_t message = 0; message < 11; message++) {
            for (size_t line = 0; line < 3; line++) {
                fake_Assets.winner.messages[character][message][line] =
                    (FONTS_TEXT) { &fixture->messages[message], 1 };
            }
        }
    }
    Session_SelectCharacter(0, 2);
    Session_SelectCharacter(1, 5);
}

static void M_Stage(const uint8_t stage)
{
    for (uint8_t i = 0; i < stage; i++) {
        Session_AdvanceStage();
    }
}

// Starts a story at stage that winner won, keeping the played pair.
static void M_Story(const uint8_t stage, const uint8_t winner)
{
    Session_BeginStory();
    CHECK(Result_Ignore(Session_ChooseOpponents()));
    Session_SelectCharacter(1, 5);
    M_Stage(stage);
    Session_SetWinner(winner);
}

// Shows the winner of a battle.
static void M_Begin(void)
{
    CHECK(Result_Ignore(g_SceneWinner.begin(SCENE_BATTLE)));
    M_CheckSongs();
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
    g_SceneWinner.update();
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

static void M_Advance(const uint16_t edge)
{
    while (g_WaitVSync->edges < edge) {
        CHECK_EQ_INT(M_Edge(0).next, FAKE_SCENE_NO_EVENT);
    }
}

TEST(fallback_orders_logos_flash_caption_and_held_key_exit)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin();
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 1);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 1);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK(!M_Poll(GAME_KEY_OK).sensed);
    M_Advance(35);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Advance(50);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 1);
    for (size_t cel = 1; cel < 5; cel++) {
        M_Advance(51 + (cel - 1) * 6);
        CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], cel + 1);
    }
    M_Advance(138);
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 224], 0);
    M_Advance(139);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 224], 2);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 6);
    M_Advance(161);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Advance(168);
    CHECK_EQ_INT(g_Video->pages[0][274 * 640 + 80], 0);
    CHECK(M_Edge(GAME_KEY_OK).sensed);
    CHECK_EQ_INT(g_Video->pages[0][274 * 640 + 80], 15);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(M_Poll(GAME_KEY_OK).next, FAKE_SCENE_NO_EVENT);
    M_Advance(186);
    CHECK_EQ_INT(M_Edge(0).next, SCENE_EVENT_DONE);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(M_Poll(0).next, SCENE_EVENT_DONE);
    Arena_Free(&fixture.arena);
}

TEST(music_measure_waits_resume_without_another_reference_edge)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fake_Audio.music_on = true;
    M_Begin();
    M_Advance(100);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 1);
    fake_Audio.song_measure = 6;
    M_Poll(0);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 2);
    M_Advance(124);
    CHECK_EQ_INT(g_Palette->tone, 100);
    fake_Audio.song_measure = 10;
    M_Poll(0);
    CHECK_EQ_INT(g_Palette->tone, 200);
    fake_Audio.song_measure = 11;
    M_Poll(0);
    CHECK_EQ_INT(g_Palette->tone, 200);
    M_Advance(150);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->pages[0][274 * 640 + 80], 15);
    Wait_VSync();
    Fake_Reset();
    fake_Input = (INPUT_FRAME) { .players = { GAME_KEY_BOMB, 0 } };
    g_SceneWinner.update();
    M_CheckSongs();
    CHECK_EQ_INT(Fake_CallCount("Input_Keep"), 1);
    M_Advance(168);
    CHECK_EQ_INT(M_Edge(0).next, SCENE_EVENT_DONE);
    Arena_Free(&fixture.arena);
}

TEST(caption_uses_played_pair_and_special_next_stage_messages)
{
    for (uint8_t winner = 0; winner < 2; winner++) {
        for (uint8_t stage = 5; stage <= 7; stage++) {
            FIXTURE fixture;
            M_Init(&fixture);
            Session_SetWinner(winner);
            M_Stage(stage);
            M_Begin();
            M_Advance(169);
            const uint8_t message = winner == 0 && stage == 6 //
                ? 9
                : winner == 0 && stage == 7 //
                    ? 10
                    : winner == 0 //
                        ? 2
                        : 0;
            for (size_t row = 0; row < 11; row++) {
                CHECK_EQ_INT(
                    g_Video->pages[0][(272 + row) * 640 + 80],
                    row == message ? 15 : 0);
            }
            CHECK_EQ_INT(
                g_Video->pages[0][64 * 640 + 224], winner == 0 ? 2 : 3);
            Arena_Free(&fixture.arena);
        }
    }
}

TEST(the_caption_and_the_first_input_share_one_update)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin();
    M_Advance(168);
    const STEP caption = M_Edge(GAME_KEY_OK);
    CHECK(caption.sensed);
    CHECK_EQ_INT(caption.next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Video->pages[0][274 * 640 + 80], 15);
    for (size_t edge = 0; edge < 17; edge++) {
        CHECK_EQ_INT(M_Edge(0).next, FAKE_SCENE_NO_EVENT);
    }
    CHECK_EQ_INT(M_Edge(0).next, SCENE_EVENT_DONE);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_ignores_the_battle_key_until_release_and_a_fresh_press)
{
    for (size_t fix = 0; fix < 2; fix++) {
        FIXTURE fixture;
        M_Init(&fixture);
        Settings_Set(&(const SETTINGS) { .fix_debouncing = fix != 0 });
        Session_Init();
        Session_SelectCharacter(0, 2);
        Session_SelectCharacter(1, 5);
        M_Begin();
        bool complete = false;
        for (size_t edge = 0; edge < 250; edge++) {
            complete |= M_Edge(GAME_KEY_SHOT).next != FAKE_SCENE_NO_EVENT;
        }
        CHECK_EQ_INT(complete, fix == 0);
        if (fix != 0) {
            CHECK_EQ_INT(M_Edge(0).next, FAKE_SCENE_NO_EVENT);
            CHECK_EQ_INT(M_Edge(GAME_KEY_SHOT).next, FAKE_SCENE_NO_EVENT);
            for (size_t edge = 0; edge < 18; edge++) {
                complete |= M_Edge(GAME_KEY_SHOT).next != FAKE_SCENE_NO_EVENT;
            }
            CHECK(complete);
        }
        Arena_Free(&fixture.arena);
    }
}

// Runs the winner screen to its end, pressing OK after the caption;
// returns the event it notifies.
static SCENE_EVENT M_Finish(void)
{
    for (uint16_t edge = 0; edge < 400; edge++) {
        const STEP step =
            M_Edge(edge >= 170 && edge % 2 != 0 ? GAME_KEY_OK : 0);
        if (step.next != FAKE_SCENE_NO_EVENT) {
            return step.next;
        }
    }
    return FAKE_SCENE_NO_EVENT;
}

TEST(a_story_moves_on_to_its_next_opponent_dialogue_or_ending)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Story(STAGE_4, 1);
    M_Begin();
    CHECK_EQ_INT(M_Finish(), SCENE_EVENT_ENTER_SCORE);
    Arena_Free(&fixture.arena);
    M_Init(&fixture);
    M_Story(STAGE_8, 0);
    CHECK_EQ_INT(g_Session->opponents[STAGE_8], 15);
    M_Begin();
    CHECK_EQ_INT(g_Session->paletted[1], 15);
    CHECK_EQ_INT(M_Finish(), SCENE_EVENT_OPEN_DIALOGUE);
    Arena_Free(&fixture.arena);
    for (uint8_t stage = STAGE_9; stage <= STAGE_ENDING; stage++) {
        M_Init(&fixture);
        M_Story(stage, 0);
        M_Begin();
        CHECK_EQ_INT(Fake_CallCount("Scene_Notify"), 1);
        CHECK_EQ_INT(
            fake_Scene.event,
            stage == STAGE_9 //
                ? SCENE_EVENT_OPEN_DIALOGUE
                : SCENE_EVENT_GAME_CLEAR);
        CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 0);
        Arena_Free(&fixture.arena);
    }
}
