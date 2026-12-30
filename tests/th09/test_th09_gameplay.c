#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/playfield.h"
#include "th09/scene.h"
#include "th09/scenes/game_over.h"
#include "th09/scenes/gameplay.h"
#include "th09/screen_effect.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/color.h"
#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "stg/random.h"

#include <string.h>

// Starts a story game of Reimu on Normal from the title.
static void M_StartStory(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_Run(1);
    Session_SetMode(SESSION_MODE_STORY);
    Session_SetCharacter(SIDE_P1, CHARACTER_REIMU);
    Session_SetDifficulty(DIFFICULTY_NORMAL);
    Session_SetRound(0);
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
}

TEST(a_new_game_starts_the_story_lives_and_the_rank)
{
    M_StartStory("new_game");
    CHECK(g_Session->run.playing);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives, 2);
    CHECK_EQ_INT(g_Session->rank.value, 1);
    CHECK_EQ_INT(g_Session->rank.interval, 1200);
    CHECK_EQ_INT(g_Session->story.opponent->round, 0);
    MenuSetup_Stop();
}

// Keeps the path of the first music request since it was emptied.
static char m_FirstMusic[SOUND_PATH_SIZE];

static void M_KeepFirstMusic(void *const arg, void *const data)
{
    const char *const *const path = data;
    if (m_FirstMusic[0] == '\0' && *path != nullptr) {
        strncpy(m_FirstMusic, *path, sizeof(m_FirstMusic) - 1);
    }
}

TEST(the_match_asks_for_the_title_piece_as_it_starts)
{
    M_StartStory("title_piece");
    m_FirstMusic[0] = '\0';
    CHECK(Result_Log(
        Hook_Subscribe(SOUND_EVENT_MUSIC, M_KeepFirstMusic, nullptr),
        LOG_LEVEL_ERROR));
    Scene_Notify(SCENE_EVENT_RESTART);
    MenuSetup_Run(1);
    Hook_Unsubscribe(SOUND_EVENT_MUSIC, M_KeepFirstMusic, nullptr);
    CHECK_EQ_STR(m_FirstMusic, Sound_FindPiece(0)->path);
    MenuSetup_Stop();
}

TEST(the_next_stage_keeps_the_game_and_draws_the_next_opponent)
{
    M_StartStory("next_stage");
    const int32_t first = g_Session->run.characters[SIDE_P2];
    Session_AddScore(SIDE_P2, 1000);
    Ascii_AddPopup(SIDE_P1, (VEC3) {}, 42, COLOR_WHITE);
    Ascii_AddPopup(SIDE_P2, (VEC3) {}, 5530, COLOR_WHITE);
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Session->story.round, 1);
    CHECK(g_Session->story.met[first]);
    CHECK_EQ_INT(g_Session->story.opponent->round, 1);
    CHECK_EQ_INT(g_Session->sides[SIDE_P2].score.value, 0);
    CHECK_EQ_INT(g_Session->rank.value, 2);
    CHECK(!g_AsciiText->popups[SIDE_P1][0].active);
    CHECK(!g_AsciiText->popups[SIDE_P2][1].active);
    MenuSetup_Stop();
}

TEST(a_restart_loads_a_new_game)
{
    M_StartStory("restart");
    Session_AddScore(SIDE_P1, 1000);
    Scene_Notify(SCENE_EVENT_RESTART);
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_Session->story.round, 0);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].score.value, 0);
    MenuSetup_Stop();
}

TEST(the_next_stage_ends_old_shakes_without_changing_the_rng)
{
    RANDOM_STATE expected[3];
    for (int32_t pass = 0; pass < 2; pass++) {
        M_StartStory(pass == 0 ? "next_stage_rng" : "next_stage_shakes");
        MenuSetup_Run(2);
        if (pass != 0) {
            ScreenEffect_Shake(SIDE_P1, 120, 8, 0);
            ScreenEffect_Shake(SIDE_P2, 120, 8, 0);
        }
        Random_Seed(1234);
        Scene_Notify(SCENE_EVENT_NEXT_STAGE);
        for (int32_t frame = 0; frame < 3; frame++) {
            if (frame == 2 && pass != 0) {
                ScreenEffect_Shake(SIDE_P1, 120, 8, 0);
            }
            MenuSetup_Run(1);
            if (pass == 0) {
                expected[frame] = *g_Random;
            } else if (frame < 2) {
                CHECK_EQ_INT(g_Random->seed, expected[frame].seed);
                CHECK_EQ_INT(g_Random->generated, expected[frame].generated);
            } else {
                RANDOM_STATE shaken = expected[frame];
                for (int32_t draw = 0; draw < 4; draw++) {
                    RandomState_U16(&shaken);
                }
                CHECK_EQ_INT(g_Random->seed, shaken.seed);
                // Recording resets the draw count after the shake's update.
                CHECK_EQ_INT(g_Random->generated, expected[frame].generated);
            }
        }
        MenuSetup_Stop();
    }
}

TEST(the_match_counts_its_frames_and_the_shown_score)
{
    M_StartStory("frames");
    // The match runs its first calc in the calc that it begins.
    CHECK_EQ_INT(g_Session->run.frames, 1);
    Session_AddScore(SIDE_P1, 1500);
    MenuSetup_Run(3);
    CHECK_EQ_INT(g_Session->run.frames, 4);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].score.shown, 30);
    Scene_Notify(SCENE_EVENT_DONE);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(!g_Session->run.playing);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].score.shown, 150);
    MenuSetup_Stop();
}

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

TEST(pause_holds_the_match_until_resume_finishes)
{
    M_StartStory("pause_resume");
    const uint32_t frames = g_Session->run.frames;
    MenuSetup_Press((BUTTONS_SAMPLE) { .menu = true });
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(g_Session->run.paused);
    MenuSetup_Run(10);
    CHECK_EQ_INT((int32_t)g_Session->run.frames, (int32_t)frames);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(18);
    CHECK(g_Session->run.paused);
    CHECK_EQ_INT((int32_t)g_Session->run.frames, (int32_t)frames);
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(!g_Session->run.paused);
    CHECK_EQ_INT((int32_t)g_Session->run.frames, (int32_t)frames + 1);
    MenuSetup_Stop();
}

TEST(the_pause_quit_key_leaves_the_match)
{
    M_StartStory("pause_quit");
    Ascii_AddPopup(SIDE_P1, (VEC3) {}, 42, COLOR_WHITE);
    Ascii_AddPopup(SIDE_P2, (VEC3) {}, 5530, COLOR_WHITE);
    CHECK(g_AsciiText->popups[SIDE_P1][0].active);
    CHECK(g_AsciiText->popups[SIDE_P2][1].active);
    MenuSetup_Press((BUTTONS_SAMPLE) { .menu = true });
    MenuSetup_Run(5);
    MenuSetup_Press((BUTTONS_SAMPLE) { .quit = true });
    MenuSetup_Run(30);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(!g_Session->run.paused);
    CHECK(!g_Session->run.playing);
    CHECK(!g_AsciiText->popups[SIDE_P1][0].active);
    CHECK(!g_AsciiText->popups[SIDE_P2][1].active);
    MenuSetup_Stop();
}

// Supplies the continue scripts that the scene-only setup does not load.
static void M_LoadContinueSprites(void)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 16, 16, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    for (int32_t id = 0; id <= 0x13; id++) {
        const int32_t script = AnmBuilder_BeginScript(anm, id);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, script, 20, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    size_t size;
    uint8_t *const bytes = AnmBuilder_Build(&builder, &size);
    MenuSetup_WriteFile("ascii.anm", bytes, size);
    Mem_Free(bytes);
    MenuSetup_Remount();
    CHECK(
        Result_Log(Anm_Load(ANM_SLOT_ASCII, "ascii.anm", 0), LOG_LEVEL_ERROR));
}

static void M_CheckContinueDraw(const int32_t quads)
{
    Gfx_BeginTick((GFX_COLOR) {});
    g_SceneGameOver.draw();
    Gfx_EndTick();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), quads);
}

TEST(extra_retry_keeps_the_menu_sprites_until_its_next_calc)
{
    MenuSetup_Start("extra_retry_sprites");
    Playfield_Reset();
    M_LoadContinueSprites();
    MenuSetup_Run(1);
    Session_SetMode(SESSION_MODE_EXTRA);
    CHECK(Result_Log(g_SceneGameOver.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    M_CheckContinueDraw(0);
    g_SceneGameOver.update();
    M_CheckContinueDraw(3);
    g_SceneGameOver.end(SCENE_GAMEPLAY);
    CHECK(Result_Log(g_SceneGameOver.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    M_CheckContinueDraw(3);
    g_SceneGameOver.update();
    M_CheckContinueDraw(3);
    g_SceneGameOver.end(SCENE_TITLE);
    MenuSetup_Stop();
}

// Opens the continue menu, as the gui does once P1 loses the story.
static void M_LoseStory(void)
{
    Session_SetOutOfLives(true);
    Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
}

TEST(the_continue_menu_holds_the_match_and_yes_continues)
{
    M_StartStory("continue");
    Session_AddScore(SIDE_P1, 1000);
    M_LoseStory();
    const uint32_t frames = g_Session->run.frames;
    // The menu opens on no and takes input after 4 calcs.
    MenuSetup_Run(5);
    CHECK_EQ_INT((int32_t)g_Session->run.frames, (int32_t)frames);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    // The menu closes on its 20th calc after the choice, which the match
    // still holds.
    MenuSetup_Run(19);
    CHECK(!Scene_IsOpen(SCENE_GAME_OVER));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT((int32_t)g_Session->run.frames, 0);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].continues_used, 1);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].score.value, 0);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives, 2);
    CHECK(g_Session->run.continued_this_stage);
    // The stage music stops and plays on from where it stopped.
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_STOP);
    CHECK_EQ_INT(g_SoundEvents->pause, SOUND_RESUME_MUSIC);
    // The round starts again.
    MenuSetup_Run(1);
    CHECK_EQ_INT((int32_t)g_Session->run.frames, 1);
    MenuSetup_Stop();
}

TEST(no_on_the_continue_menu_leaves_for_the_title)
{
    M_StartStory("give_up");
    M_LoseStory();
    MenuSetup_Run(5);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(20);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(!Scene_IsOpen(SCENE_GAME_OVER));
    CHECK(!g_Session->run.out_of_lives);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].continues_used, 0);
    MenuSetup_Stop();
}

TEST(a_replay_leaves_for_the_title_where_the_continue_menu_opens)
{
    M_StartStory("replay_lost");
    Session_SetReplay(true);
    M_LoseStory();
    MenuSetup_Run(2);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    MenuSetup_Stop();
}
