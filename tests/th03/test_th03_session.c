#include "tests/test.h"
#include "th03/session.h"

TEST(handoffs_preserve_resident_lifetimes)
{
    SESSION session;
    const SETTINGS settings = { .music = 1, .keys = 2, .rank = 3 };
    Session_Init(&session, &settings);
    CHECK_EQ_INT(session.paletted[0], 0);
    CHECK_EQ_INT(session.paletted[1], 0);
    CHECK_EQ_INT(session.lives, 0);
    CHECK_EQ_INT(session.credits, 0);
    session.characters_unlocked = true;
    session.seed = 12345;
    session.paletted[0] = 17;
    session.opponent_tail = 87;
    session.fast_title = true;
    session.scores[0][0] = 9;
    Session_BeginStory(&session);
    CHECK_EQ_INT(session.mode, SESSION_STORY);
    CHECK_EQ_INT(session.lives, 2);
    CHECK_EQ_INT(session.credits, 0);
    CHECK_EQ_INT(session.paletted[1], 255);
    CHECK_EQ_INT(session.scores[0][0], 9);
    CHECK_EQ_INT(session.seed, 12345);
    CHECK_EQ_INT(session.opponent_tail, 87);
    CHECK(session.characters_unlocked);
    CHECK(session.fast_title);
    CHECK(Result_Ignore(Session_ChooseOpponents(&session)));
    CHECK_EQ_INT(session.seed, 12345);
    CHECK_EQ_INT(session.credits, 3);
    CHECK_EQ_INT(session.skill, 145);
    CHECK_EQ_INT(session.scores[0][0], 0);
    CHECK_EQ_INT(session.opponents[8], 18);
    CHECK(!session.fast_title);
    CHECK(Result_Ignore(Session_BeginVersus(&session, 1)));
    CHECK_EQ_INT(session.mode, SESSION_TWO_PLAYER);
    CHECK(!session.cpu[0] && !session.cpu[1]);
    CHECK_EQ_INT(session.paletted[0], 17);
    CHECK_EQ_INT(session.seed, 12345);
    CHECK_EQ_INT(session.opponent_tail, 87);
    CHECK(session.characters_unlocked);
}

TEST(all_characters_get_unique_early_opponents_and_fixed_final_pairings)
{
    const uint8_t decisive[] = { 1, 0, 0, 2, 0, 3, 5, 4, 6 };
    for (uint8_t paletted = 1; paletted <= 18; paletted++) {
        SESSION session;
        const SETTINGS settings = { .music = 1 };
        Session_Init(&session, &settings);
        session.paletted[0] = paletted;
        session.seed = UINT32_MAX;
        CHECK(Result_Ignore(Session_ChooseOpponents(&session)));
        bool seen[7] = {};
        for (size_t stage = 0; stage < 7; stage++) {
            const int32_t character =
                Session_GetCharacter(session.opponents[stage]);
            CHECK(character >= 0 && character < 7);
            CHECK(!seen[character]);
            seen[character] = true;
            if (stage < 6) {
                CHECK(session.opponents[stage] != paletted);
                CHECK(character != decisive[(paletted - 1) / 2]);
            }
        }
        CHECK_EQ_INT(
            session.opponents[6], decisive[(paletted - 1) / 2] * 2 + 1);
        CHECK_EQ_INT(session.opponents[7], paletted == 15 ? 16 : 15);
        CHECK_EQ_INT(session.opponents[8], paletted == 17 ? 18 : 17);
        CHECK_EQ_INT(session.seed, UINT32_MAX);
    }
}

TEST(demos_cycle_without_resetting_options)
{
    SESSION session;
    const SETTINGS settings = { .music = 2, .rank = 2 };
    Session_Init(&session, &settings);
    const uint8_t pairs[4][2] = { { 3, 1 }, { 5, 13 }, { 7, 11 }, { 9, 5 } };
    const uint32_t seeds[] = { 600, 1000, 3200, 500 };
    for (size_t i = 0; i < 9; i++) {
        Session_BeginDemo(&session);
        CHECK_EQ_INT(session.demo, i % 4 + 1);
        CHECK_EQ_INT(session.seed, seeds[i % 4]);
        CHECK_EQ_INT(session.paletted[0], pairs[i % 4][0]);
        CHECK_EQ_INT(session.paletted[1], pairs[i % 4][1]);
        CHECK(session.cpu[0] && session.cpu[1]);
        CHECK_EQ_INT(session.options.rank, 2);
        CHECK_EQ_INT(session.options.music, 2);
    }
}

TEST(invalid_versus_choices_do_not_modify_state)
{
    SESSION session;
    const SETTINGS settings = { .music = 1 };
    Session_Init(&session, &settings);
    const SESSION previous = session;
    CHECK(!Result_Ignore(Session_BeginVersus(&session, 3)));
    CHECK_EQ_INT(memcmp(&session, &previous, sizeof(session)), 0);
    session.paletted[0] = 255;
    CHECK(!Result_Ignore(Session_ChooseOpponents(&session)));
    CHECK_EQ_INT(Session_GetCharacter(0), -1);
    CHECK_EQ_INT(Session_GetCharacter(19), -1);
}

TEST(post_match_routes_advance_only_the_story_winners_opponent)
{
    SESSION session = { .mode = SESSION_STORY, .opponent_tail = 42 };
    for (size_t stage = 0; stage < 9; stage++) {
        session.opponents[stage] = (uint8_t)(stage * 2 + 1);
    }
    const SESSION_ROUTE routes[10] = {
        SESSION_NEXT_BATTLE, SESSION_NEXT_BATTLE, SESSION_NEXT_BATTLE,
        SESSION_NEXT_BATTLE, SESSION_NEXT_BATTLE, SESSION_NEXT_BATTLE,
        SESSION_NEXT_BATTLE, SESSION_DIALOGUE,    SESSION_FINAL_DIALOGUE,
        SESSION_ENDING,
    };
    for (uint8_t stage = 0; stage <= 9; stage++) {
        session.stage = stage;
        CHECK_EQ_INT(Session_NextScene(&session), routes[stage]);
        CHECK_EQ_INT(session.paletted[1], stage == 9 ? 42 : stage * 2 + 1);
    }
    session.stage = 2;
    session.opponents[2] = 18;
    CHECK_EQ_INT(Session_NextScene(&session), SESSION_NEXT_BATTLE);
    CHECK_EQ_INT(session.paletted[1], 1);
    session.winner = 1;
    CHECK_EQ_INT(Session_NextScene(&session), SESSION_MATCH_OVER);
    CHECK_EQ_INT(session.paletted[1], 1);
    session.winner = 0;
    session.mode = SESSION_TWO_PLAYER;
    CHECK_EQ_INT(Session_NextScene(&session), SESSION_MATCH_OVER);
    CHECK_EQ_INT(session.paletted[1], 1);
}
