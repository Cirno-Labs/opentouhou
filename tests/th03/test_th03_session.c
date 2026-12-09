#include "tests/test.h"
#include "th03/session.h"

#include <string.h>

TEST(handoffs_preserve_resident_lifetimes)
{
    const SETTINGS settings = { .music = 1, .keys = 2, .difficulty = 3 };
    Settings_Set(&settings);
    Session_Init();
    CHECK_EQ_INT(g_Session->paletted[0], 0);
    CHECK_EQ_INT(g_Session->paletted[1], 0);
    CHECK_EQ_INT(g_Session->lives, 0);
    CHECK_EQ_INT(g_Session->credits, 0);
    Session_UnlockCharacters();
    Session_Reseed(12345);
    Session_SelectCharacter(0, 17);
    CHECK(!Session_FlipFastTitle());
    Session_StoreScore(0, (const uint8_t[8]) { 9 });
    Session_BeginStory();
    CHECK_EQ_INT(g_Session->mode, SESSION_STORY);
    CHECK_EQ_INT(g_Session->lives, 2);
    CHECK_EQ_INT(g_Session->credits, 0);
    CHECK_EQ_INT(g_Session->paletted[1], 255);
    CHECK_EQ_INT(g_Session->scores[0][0], 9);
    CHECK_EQ_INT(g_Session->seed, 12345);
    CHECK(g_Session->characters_unlocked);
    CHECK(g_Session->fast_title);
    CHECK(Result_Ignore(Session_ChooseOpponents()));
    CHECK_EQ_INT(g_Session->seed, 12345);
    CHECK_EQ_INT(g_Session->credits, 3);
    CHECK_EQ_INT(g_Session->skill, 145);
    CHECK_EQ_INT(g_Session->scores[0][0], 0);
    CHECK_EQ_INT(g_Session->opponents[8], 18);
    CHECK(!g_Session->fast_title);
    CHECK(Result_Ignore(Session_BeginVersus(1)));
    CHECK_EQ_INT(g_Session->mode, SESSION_TWO_PLAYER);
    CHECK(!g_Session->cpu[0] && !g_Session->cpu[1]);
    CHECK_EQ_INT(g_Session->paletted[0], 17);
    CHECK_EQ_INT(g_Session->seed, 12345);
    CHECK(g_Session->characters_unlocked);
}

TEST(all_characters_get_unique_early_opponents_and_fixed_final_pairings)
{
    const uint8_t decisive[] = { 1, 0, 0, 2, 0, 3, 5, 4, 6 };
    for (uint8_t paletted = 1; paletted <= 18; paletted++) {
        const SETTINGS settings = { .music = 1 };
        Settings_Set(&settings);
        Session_Init();
        Session_SelectCharacter(0, paletted);
        Session_Reseed(UINT32_MAX);
        CHECK(Result_Ignore(Session_ChooseOpponents()));
        bool seen[7] = {};
        for (size_t stage = 0; stage < 7; stage++) {
            const int32_t character =
                Session_GetCharacter(g_Session->opponents[stage]);
            CHECK(character >= 0 && character < 7);
            CHECK(!seen[character]);
            seen[character] = true;
            if (stage < 6) {
                CHECK(g_Session->opponents[stage] != paletted);
                CHECK(character != decisive[(paletted - 1) / 2]);
            }
        }
        CHECK_EQ_INT(
            g_Session->opponents[6], decisive[(paletted - 1) / 2] * 2 + 1);
        CHECK_EQ_INT(g_Session->opponents[7], paletted == 15 ? 16 : 15);
        CHECK_EQ_INT(g_Session->opponents[8], paletted == 17 ? 18 : 17);
        CHECK_EQ_INT(g_Session->seed, UINT32_MAX);
    }
}

TEST(demos_cycle_without_resetting_options)
{
    const SETTINGS settings = { .music = 2, .difficulty = 2 };
    Settings_Set(&settings);
    Session_Init();
    const uint8_t pairs[4][2] = { { 3, 1 }, { 5, 13 }, { 7, 11 }, { 9, 5 } };
    const uint32_t seeds[] = { 600, 1000, 3200, 500 };
    for (size_t i = 0; i < 9; i++) {
        Session_BeginDemo();
        CHECK_EQ_INT(g_Session->demo, i % 4 + 1);
        CHECK_EQ_INT(g_Session->seed, seeds[i % 4]);
        CHECK_EQ_INT(g_Session->paletted[0], pairs[i % 4][0]);
        CHECK_EQ_INT(g_Session->paletted[1], pairs[i % 4][1]);
        CHECK(g_Session->cpu[0] && g_Session->cpu[1]);
        CHECK_EQ_INT(g_Session->options.difficulty, 2);
        CHECK_EQ_INT(g_Session->options.music, 2);
    }
}

TEST(invalid_versus_choices_do_not_modify_state)
{
    const SETTINGS settings = { .music = 1 };
    Settings_Set(&settings);
    Session_Init();
    const SESSION previous = *g_Session;
    CHECK(!Result_Ignore(Session_BeginVersus(3)));
    CHECK_EQ_INT(memcmp(g_Session, &previous, sizeof(previous)), 0);
    Session_SelectCharacter(0, 255);
    CHECK(!Result_Ignore(Session_ChooseOpponents()));
    CHECK_EQ_INT(Session_GetCharacter(0), -1);
    CHECK_EQ_INT(Session_GetCharacter(19), -1);
}

TEST(the_next_opponent_follows_only_a_story_win)
{
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    Session_BeginStory();
    Session_SelectCharacter(0, 1);
    CHECK(Result_Ignore(Session_ChooseOpponents()));
    for (uint8_t stage = 0; stage <= STAGE_ENDING; stage++) {
        CHECK(Session_ChooseNextOpponent());
        const uint8_t expected = stage == STAGE_ENDING
            ? g_Session->opponent_tail
            : g_Session->opponents[stage];
        CHECK_EQ_INT(g_Session->paletted[1], expected);
        if (stage < STAGE_ENDING) {
            Session_AdvanceStage();
        }
    }
    Session_SetWinner(1);
    const uint8_t opponent = g_Session->paletted[1];
    CHECK(!Session_ChooseNextOpponent());
    CHECK_EQ_INT(g_Session->paletted[1], opponent);
    Session_SetWinner(0);
    CHECK(Result_Ignore(Session_BeginVersus(1)));
    CHECK(!Session_ChooseNextOpponent());
    CHECK_EQ_INT(g_Session->paletted[1], opponent);
}
