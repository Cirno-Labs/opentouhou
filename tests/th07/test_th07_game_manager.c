#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/th07/fakes/fake.h"
#include "th07/game_manager.h"
#include "th07/gui.h"
#include "th07/player.h"
#include "th07/session.h"

#include "stg/random.h"

#include <math.h>
#include <string.h>

#define M_CHERRY_OFFSET 54321

static void M_Setup(void)
{
    GameManager_Reset(&g_GameManager);
    Session_Reset();
    memset(&g_Player, 0, sizeof(g_Player));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Player, 0, sizeof(fake_Player));
}

static void M_SetCaptures(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        g_GameManager.records.spell_cards[i].captures[SCORE_ALL_SHOTS] = 1;
    }
}

TEST(create_zeroes_and_sets_the_starting_values)
{
    Session_SetLives(3.0f);
    g_GameManager.mode.demo_index = 0;
    GameManager_Reset(&g_GameManager);
    Session_Reset();
    CHECK(g_Session->player.lives == 0.0f);
    CHECK(g_GameManager.play_area.x == 32.0f);
    CHECK(g_GameManager.play_area.y == 16.0f);
    CHECK(g_GameManager.play_area.width == 384.0f);
    CHECK(g_GameManager.play_area.height == 448.0f);
    CHECK_EQ_INT(g_GameManager.mode.demo_index, 2);
    CHECK_EQ_INT(g_GameManager.mode.replay_fps, 60);
    CHECK(g_GameManager.records.phantasm_was_open);
}

TEST(a_box_touching_an_edge_is_in_the_play_area)
{
    M_Setup();
    CHECK(GameManager_IsInPlayArea(-4.0f, 100.0f, 8.0f, 8.0f));
    CHECK(GameManager_IsInPlayArea(388.0f, 100.0f, 8.0f, 8.0f));
    CHECK(GameManager_IsInPlayArea(100.0f, 452.0f, 8.0f, 8.0f));
    CHECK(!GameManager_IsInPlayArea(-4.5f, 100.0f, 8.0f, 8.0f));
    CHECK(!GameManager_IsInPlayArea(388.5f, 100.0f, 8.0f, 8.0f));
    CHECK(!GameManager_IsInPlayArea(100.0f, -4.5f, 8.0f, 8.0f));
    CHECK(!GameManager_IsInPlayArea(100.0f, 452.5f, 8.0f, 8.0f));
}

TEST(the_play_area_check_ignores_the_play_area_size)
{
    M_Setup();
    g_GameManager.play_area.width = 100.0f;
    g_GameManager.play_area.height = 100.0f;
    CHECK(GameManager_IsInPlayArea(300.0f, 400.0f, 8.0f, 8.0f));
}

TEST(a_nan_coordinate_is_in_the_play_area)
{
    M_Setup();
    CHECK(GameManager_IsInPlayArea(NAN, NAN, 8.0f, 8.0f));
}

TEST(extra_opens_with_a_main_clear_without_continues)
{
    for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
        M_Setup();
        g_GameManager.records.clears[3].no_continues[difficulty] = 99;
        CHECK(GameManager_IsExtraUnlocked(3));
        CHECK(!GameManager_IsExtraUnlocked(2));
        CHECK(GameManager_IsAnyExtraUnlocked());
    }
    M_Setup();
    g_GameManager.records.clears[3].no_continues[4] = 99;
    g_GameManager.records.clears[3].with_continues[2] = 99;
    g_GameManager.records.clears[3].no_continues[1] = 6;
    CHECK(!GameManager_IsExtraUnlocked(3));
    CHECK(!GameManager_IsAnyExtraUnlocked());
}

TEST(any_shot_checks_all_six_shots)
{
    M_Setup();
    g_GameManager.records.clears[5].no_continues[0] = 99;
    CHECK(GameManager_IsAnyExtraUnlocked());
}

TEST(phantasm_opens_for_an_extra_clear_with_60_captures)
{
    M_Setup();
    g_GameManager.records.clears[1].no_continues[4] = 99;
    M_SetCaptures(59);
    CHECK(!GameManager_IsPhantasmUnlocked(1));
    CHECK_EQ_INT(g_GameManager.records.clears[1].no_continues[5], 0);
    M_SetCaptures(60);
    CHECK(!GameManager_IsPhantasmUnlocked(0));
    CHECK(GameManager_IsPhantasmUnlocked(1));
    CHECK_EQ_INT(g_GameManager.records.clears[1].no_continues[5], 99);
    for (int32_t i = 0; i < 60; i++) {
        g_GameManager.records.spell_cards[i].captures[SCORE_ALL_SHOTS] = 0;
    }
    CHECK(GameManager_IsPhantasmUnlocked(1));
}

TEST(phantasm_open_marks_every_shot_that_cleared_extra)
{
    M_Setup();
    g_GameManager.records.clears[2].no_continues[4] = 99;
    g_GameManager.records.clears[4].no_continues[4] = 99;
    CHECK(!GameManager_IsAnyPhantasmUnlocked());
    M_SetCaptures(60);
    CHECK(GameManager_IsAnyPhantasmUnlocked());
    CHECK_EQ_INT(g_GameManager.records.clears[2].no_continues[5], 99);
    CHECK_EQ_INT(g_GameManager.records.clears[4].no_continues[5], 99);
    CHECK_EQ_INT(g_GameManager.records.clears[3].no_continues[5], 0);
    M_Setup();
    g_GameManager.records.clears[5].no_continues[5] = 99;
    CHECK(GameManager_IsAnyPhantasmUnlocked());
}

TEST(score_counts_tens_and_drops_the_remainder)
{
    M_Setup();
    Session_AddScore(1239);
    CHECK_EQ_INT(g_Session->score.value, 123);
    Session_AddScore(-15);
    CHECK_EQ_INT(g_Session->score.value, 122);
}

TEST(each_add_takes_two_checksum_numbers)
{
    void (*const adds[])(int32_t) = {
        Session_AddLives,  Session_AddBombs,     Session_AddPower,
        Session_AddDeaths, Session_AddBombsUsed,
    };
    for (size_t i = 0; i < sizeof(adds) / sizeof(adds[0]); i++) {
        M_Setup();
        Random_SetSeed(0x1234);
        RANDOM expected = *g_Random;
        RandomReference_U32InRange(&expected, 100000);
        RandomReference_U32InRange(&expected, 100000);
        adds[i](3);
        CHECK_EQ_INT(g_Random->seed, expected.seed);
        CHECK_EQ_INT(g_Random->generated, 4);
    }
    M_Setup();
    Session_AddLives(2);
    Session_AddBombs(-1);
    Session_AddPower(16);
    Session_AddDeaths(1);
    Session_AddBombsUsed(1);
    CHECK(g_Session->player.lives == 2.0f);
    CHECK(g_Session->player.bombs == -1.0f);
    CHECK(g_Session->player.power == 16.0f);
    CHECK(g_Session->stats.deaths == 1.0f);
    CHECK(g_Session->stats.bombs_used == 1.0f);
}

TEST(rank_moves_in_hundredths_within_its_bounds)
{
    M_Setup();
    Session_SetRank(16);
    SESSION session = *g_Session;
    session.rank.min = 10;
    session.rank.max = 18;
    Session_Restore(&session);
    Session_AddRank(250);
    CHECK_EQ_INT(g_Session->rank.value, 18);
    CHECK_EQ_INT(g_Session->rank.sub, 50);
    Session_AddRank(500);
    CHECK_EQ_INT(g_Session->rank.value, 18);
    Session_SubRank(160);
    CHECK_EQ_INT(g_Session->rank.value, 16);
    CHECK_EQ_INT(g_Session->rank.sub, 90);
    Session_SubRank(2000);
    CHECK_EQ_INT(g_Session->rank.value, 10);
}

// Starts the cherry counters at the offset that a new game draws.
static void M_SetUpCherry(const int32_t max)
{
    SESSION session = *g_Session;
    session.cherry.offset = M_CHERRY_OFFSET;
    session.cherry.value = M_CHERRY_OFFSET;
    session.cherry.max = M_CHERRY_OFFSET + max;
    session.cherry.plus = M_CHERRY_OFFSET;
    Session_Restore(&session);
}

TEST(cherry_adds_up_to_its_maximum_and_fills_the_plus)
{
    M_Setup();
    M_SetUpCherry(1000);
    GameManager_AddCherry(400);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 400);
    CHECK_EQ_INT(g_Session->cherry.plus, M_CHERRY_OFFSET + 400);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 0);
    GameManager_AddCherry(700);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 1000);
    CHECK_EQ_INT(g_Session->cherry.plus, M_CHERRY_OFFSET + 1100);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 1);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup, 1000);
    GameManager_AddCherry(10);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 1);
    CHECK_EQ_INT(g_Session->cherry.plus, M_CHERRY_OFFSET + 1110);
}

TEST(a_full_plus_starts_the_border_once)
{
    M_Setup();
    M_SetUpCherry(100000);
    GameManager_AddCherry(49999);
    CHECK_EQ_INT(fake_Player.border_starts, 0);
    GameManager_AddCherry(5);
    CHECK_EQ_INT(g_Session->cherry.plus, M_CHERRY_OFFSET + 50000);
    CHECK_EQ_INT(fake_Player.border_starts, 1);
    g_Player.border_state = PLAYER_BORDER_RUNNING;
    GameManager_AddCherry(5);
    CHECK_EQ_INT(g_Session->cherry.plus, M_CHERRY_OFFSET + 50000);
    CHECK_EQ_INT(fake_Player.border_starts, 1);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 50009);
}

TEST(a_cherry_loss_leaves_the_plus)
{
    M_Setup();
    M_SetUpCherry(1000);
    SESSION session = *g_Session;
    session.cherry.value += 500;
    session.cherry.plus += 300;
    Session_Restore(&session);
    GameManager_AddCherry(-100);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 400);
    CHECK_EQ_INT(g_Session->cherry.plus, M_CHERRY_OFFSET + 300);
}

TEST(cherry_without_plus_still_shows_the_full_popup)
{
    M_Setup();
    M_SetUpCherry(1000);
    GameManager_AddCherryNoPlus(1000);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 1000);
    CHECK_EQ_INT(g_Session->cherry.plus, M_CHERRY_OFFSET);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 1);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup, 1000);
    M_Setup();
    M_SetUpCherry(1000);
    Session_AddCherry(2000);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 1000);
    CHECK_EQ_INT(g_Session->cherry.plus, M_CHERRY_OFFSET);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 0);
}

TEST(cherry_max_rises_up_to_its_limit)
{
    M_Setup();
    M_SetUpCherry(9999000);
    Session_RaiseCherryMax(980);
    CHECK_EQ_INT(g_Session->cherry.max, M_CHERRY_OFFSET + 9999980);
    Session_RaiseCherryMax(10);
    CHECK_EQ_INT(g_Session->cherry.max, M_CHERRY_OFFSET + 9999990);
    Session_RaiseCherryMax(10000);
    CHECK_EQ_INT(g_Session->cherry.max, M_CHERRY_OFFSET + 9999990);
}

TEST(cherry_falls_down_to_its_offset)
{
    M_Setup();
    M_SetUpCherry(1000);
    SESSION session = *g_Session;
    session.cherry.value += 500;
    Session_Restore(&session);
    Session_SubCherry(500);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET);
    session = *g_Session;
    session.cherry.value += 500;
    Session_Restore(&session);
    Session_SubCherry(501);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET);
    session = *g_Session;
    session.cherry.value += 500;
    Session_Restore(&session);
    Session_SubCherry(100);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 400);
}
