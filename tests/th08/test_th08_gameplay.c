#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_play_setup.h"
#include "th08/buttons.h"
#include "th08/progress.h"
#include "th08/scene.h"
#include "th08/session.h"
#include "th08/stage.h"

#include "core/base/utils.h"
#include "stg/random.h"

#define M_MENU 0x8

TEST(a_new_game_starts_with_its_lives_and_counts_the_stage_calcs)
{
    Th08Play_SetUp();
    Th08Play_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(g_Session->run.playing);
    CHECK_EQ_INT((int32_t)g_Session->player.lives, g_Session->run.start_lives);
    CHECK_EQ_INT((int32_t)g_Session->player.bombs, 3);
    CHECK_EQ_INT(g_Session->score.high, 100000);
    const int32_t frames = g_Session->run.stage_frames;
    Th08Play_Run(5);
    CHECK_EQ_INT(g_Session->run.stage_frames, frames + 5);
    Th08Play_TearDown();
}

TEST(the_stage_seed_follows_the_new_game_draws)
{
    Th08Play_SetUp();
    Random_Seed(0x1234);
    Th08Play_Run(1);
    CHECK(g_Session->run.rng_seed != 0x1234);
    CHECK_EQ_INT(g_Session->run.rng_seed, g_Random->seed);
    Th08Play_TearDown();
}

TEST(the_screen_effects_hold_through_the_first_stage_calc)
{
    Th08Play_SetUp();
    Th08Play_Run(1);
    CHECK_EQ_INT(fake_ScreenEffect.stop_frames, 1);
    Th08Play_Run(1);
    CHECK_EQ_INT(fake_ScreenEffect.stop_frames, 0);
    Th08Play_TearDown();
}

TEST(a_game_records_the_buttons_that_gameplay_acts_on)
{
    Th08Play_SetUp();
    Th08Play_Run(1);
    Th08Play_Tick(0x11);
    CHECK_EQ_INT(g_Buttons->play_word, 0x11);
    // The recording restarts the count of random numbers on every calc.
    CHECK_EQ_INT(g_Random->generated, 0);
    Th08Play_TearDown();
}

TEST(the_menu_button_pauses_and_holds_the_stage)
{
    Th08Play_SetUp();
    Th08Play_Run(1);
    Th08Play_Tick(M_MENU);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(!g_Session->run.playing);
    CHECK_EQ_INT(g_Progress->entry.pauses, 1);
    const int32_t frames = g_Session->run.stage_frames;
    Th08Play_Run(3);
    CHECK_EQ_INT(g_Session->run.stage_frames, frames);
    Th08Play_TearDown();
}

TEST(a_practice_starts_its_stage_with_the_power_of_that_stage)
{
    const float powers[] = { 0.0f, 112.0f, 128.0f };
    for (int32_t stage = 0; stage < 3; stage++) {
        Th08Play_SetUp();
        Session_SetPractice(true);
        Session_SetStage(stage);
        Th08Play_Run(1);
        CHECK(g_Session->player.power == powers[stage]);
        Th08Play_TearDown();
    }
}

TEST(the_end_of_the_stage_opens_the_stage_end)
{
    Th08Play_SetUp();
    Th08Play_Run(1);
    fake_Gui.result.stage_ended = true;
    fake_Gui.calc(nullptr);
    CHECK(Scene_IsOpen(SCENE_BONUS));
    Th08Play_TearDown();
}

TEST(no_life_left_opens_the_continue_menu)
{
    Th08Play_SetUp();
    Th08Play_Run(1);
    Session_SetOutOfLives(true);
    Th08Play_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    CHECK(!g_Session->run.playing);
    Th08Play_TearDown();
}

TEST(a_retry_goes_back_to_stage_1_but_keeps_the_stage_of_a_practice)
{
    for (int32_t practice = 0; practice < 2; practice++) {
        Th08Play_SetUp();
        Session_SetPractice(practice != 0);
        Session_SetStage(STAGE_3);
        Th08Play_Run(1);
        Scene_Notify(SCENE_EVENT_RETRY);
        Th08Play_Run(1);
        CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
        CHECK(g_Session->run.retried);
        CHECK_EQ_INT(g_Session->run.stage, practice != 0 ? STAGE_3 : STAGE_1);
        Th08Play_TearDown();
    }
}

TEST(a_retry_plays_the_buttons_held_as_the_stage_starts)
{
    Th08Play_SetUp();
    Th08Play_Run(1);
    Scene_Notify(SCENE_EVENT_RETRY);
    Th08Play_Tick(0x1);
    CHECK(g_Session->run.retried);
    // The original reads the buttons again in the calc after the one that
    // starts the stage's load, with none held before.
    CHECK_EQ_INT(g_Buttons->word, 0x1);
    CHECK_EQ_INT(g_Buttons->previous_word, 0);
    CHECK_EQ_INT(g_Buttons->play_word, 0x1);
    Th08Play_TearDown();
}

TEST(a_card_practice_on_a_final_stage_picks_the_spell_backgrounds)
{
    const struct {
        int32_t stage;
        int16_t card;
        int32_t offset;
    } cases[] = {
        { STAGE_6A, 0x77, 0 },    { STAGE_6A, 0x7b, 2 },
        { STAGE_6B, 0x96, 0 },    { STAGE_6B, 0x97, 2 },
        { STAGE_EXTRA, 0xd5, 0 }, { STAGE_EXTRA, 0xc2, 2 },
        { STAGE_5, 0x60, 0 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        Th08Play_SetUp();
        Session_SetSpellCardPractice(true);
        Session_SetPracticeSpellCard(cases[i].card);
        Session_SetStage(cases[i].stage);
        Th08Play_Run(1);
        CHECK_EQ_INT(g_Stage->spell_background.offset, cases[i].offset);
        Th08Play_TearDown();
    }
}
