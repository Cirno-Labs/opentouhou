#include "tests/random_reference.h"
#include "tests/test.h"
#include "th09/progress.h"
#include "th09/session.h"
#include "th09/settings.h"

#include "stg/random.h"

// Starts a new game of mode on difficulty, P1 playing character, with
// the gameplay RNG at seed.
static void M_Setup(
    const SESSION_MODE mode, const int32_t character, const int32_t difficulty,
    const uint16_t seed)
{
    Progress_Reset();
    Session_Reset();
    Session_SetMode(mode);
    Session_SetCharacter(SIDE_P1, character);
    Session_SetDifficulty(difficulty);
    Session_StartStage(true);
    Session_StartGame(0);
    Random_Seed(seed);
}

TEST(the_story_draws_an_opponent_of_the_round_by_weight)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1234);
    RANDOM_STATE expected = {};
    RandomReference_SetSeed(&expected, 1234);
    // Reimu's first round: Cirno weighs 128, Mystia 96.
    const uint32_t weight = RandomReference_U32InRange(&expected, 224);
    Session_PickOpponent();
    const int32_t opponent = weight < 128 ? CHARACTER_CIRNO : CHARACTER_MYSTIA;
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P2], opponent);
    CHECK_EQ_INT(g_Session->match.stage, weight < 128 ? 4 : 6);
    CHECK(g_Session->story.met[opponent]);
    CHECK_EQ_INT(
        g_Progress->play_stats.clears[opponent][PLAY_STATS_MATCHES_MET], 1);
    // P1 has its lives and no continue: the first level of Normal's
    // first round.
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P2], 5);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
}

TEST(the_story_never_draws_an_opponent_met_in_the_game)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_NORMAL, 99);
    Session_PickOpponent();
    const int32_t first = g_Session->run.characters[SIDE_P2];
    Session_PickOpponent();
    CHECK(g_Session->run.characters[SIDE_P2] != first);
    // A new game forgets them.
    Session_StartStage(true);
    CHECK(!g_Session->story.met[first]);
}

TEST(the_next_stage_moves_the_story_round_on)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_MARISA, DIFFICULTY_EASY, 7);
    Session_PickOpponent();
    const int32_t first = g_Session->run.characters[SIDE_P2];
    Session_StartStage(false);
    CHECK_EQ_INT(g_Session->story.round, 1);
    CHECK(g_Session->story.met[first]);
    Session_PickOpponent();
    CHECK_EQ_INT(g_Session->story.opponent->round, 1);
    CHECK_EQ_INT(g_Session->match.wins_needed, 1);
}

TEST(a_match_plays_the_stage_chosen_or_draws_a_side)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_YOUMU, DIFFICULTY_HARD, 4321);
    Session_SetCharacter(SIDE_P2, CHARACTER_AYA);
    Session_SetStageChoice(CHARACTER_AYA);
    Session_PickOpponent();
    CHECK_EQ_INT(g_Session->story.round, SESSION_MATCH_ROUND);
    CHECK_EQ_INT(g_Session->match.stage, 9);
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P1], 50);
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P2], 50);
    CHECK_EQ_INT(g_Random->seed, 4321);

    RANDOM_STATE expected = {};
    RandomReference_SetSeed(&expected, 4321);
    const uint32_t side = RandomReference_U32InRange(&expected, 2);
    Session_SetStageChoice(SESSION_STAGE_EITHER);
    Session_PickOpponent();
    CHECK_EQ_INT(g_Session->match.stage, side == 0 ? 2 : 9);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
}

TEST(a_random_match_stage_picks_an_open_character)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_EASY, 5);
    Progress_OpenVersus(CHARACTER_KOMACHI);
    Session_SetStageChoice(SESSION_STAGE_RANDOM);
    Session_PickOpponent();
    const SESSION_OPPONENT *const stage = g_Session->story.opponent;
    CHECK(g_Progress->play_stats.versus_open[stage->character] != 0);
    CHECK_EQ_INT(g_Session->match.stage, stage->stage);
    CHECK_EQ_INT(g_Random->generated, 2);
}

TEST(a_match_needs_two_wins_and_the_story_one)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_EASY, 1);
    CHECK(!Session_AddRoundWin(SIDE_P2));
    CHECK(!Session_AddRoundWin(SIDE_P1));
    CHECK(Session_AddRoundWin(SIDE_P2));
    CHECK_EQ_INT(g_Session->match.rounds_played, 3);
    CHECK_EQ_INT(g_Session->match.wins[SIDE_P2], 2);

    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_EASY, 1);
    CHECK(Session_AddRoundWin(SIDE_P1));
}

TEST(the_rank_starts_by_difficulty_and_round_and_drops_each_round)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_HARD, 1);
    Session_SetRound(4);
    Session_ResetRank();
    CHECK_EQ_INT(g_Session->rank.value, 7);
    CHECK_EQ_INT(g_Session->rank.max, 17);
    CHECK_EQ_INT(g_Session->rank.interval, 900);
    Session_AddRoundWin(SIDE_P2);
    Session_AddRoundWin(SIDE_P1);
    Session_ResetRound();
    CHECK_EQ_INT(g_Session->rank.value, 3);
    CHECK_EQ_INT(g_Session->rank.interval, 2100);

    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_LUNATIC, 1);
    Session_ResetRank();
    CHECK_EQ_INT(g_Session->rank.value, 8);
    CHECK_EQ_INT(g_Session->rank.max, 22);
    Session_AddRoundWin(SIDE_P1);
    Session_ResetRound();
    CHECK_EQ_INT(g_Session->rank.value, 1);
}

TEST(the_rank_rises_every_interval_up_to_its_max)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_ResetRank();
    for (int32_t i = 0; i < 898; i++) {
        Session_AdvanceRank(false);
    }
    CHECK_EQ_INT(g_Session->rank.value, 1);
    Session_AdvanceRank(false);
    CHECK_EQ_INT(g_Session->rank.value, 2);
    Session_AdvanceRank(true);
    CHECK_EQ_INT(g_Session->rank.frames, 899);
}

TEST(a_full_item_gauge_spawns_a_pair_with_a_new_item)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_NORMAL, 77);
    Session_ResetRank();
    RANDOM_STATE expected = {};
    RandomReference_SetSeed(&expected, 77);
    // The gauge gains 3 a frame below frame 1800, then 4: 1799 * 3 and
    // 1151 * 4 pass 10000.
    SESSION_RANK_RESULT result = {};
    for (int32_t i = 0; i < 2950; i++) {
        result = Session_AdvanceRank(false);
        CHECK(i == 2949 || result.item < 0);
    }
    const int32_t item = RandomReference_U16(&expected) % 4;
    CHECK_EQ_INT(result.item, item);
    CHECK_EQ_INT(g_Session->rank.last_item, item);
    CHECK_EQ_INT(g_Session->rank.item_gauge, 1);
    CHECK_EQ_INT(g_Random->seed, expected.seed);

    // Frame 3599 raises the players.
    for (int32_t i = 2950; i < 3599; i++) {
        result = Session_AdvanceRank(false);
        CHECK_EQ_INT(result.raise_players, i == 3598);
    }

    // A hold holds the gauge.
    const int32_t gauge = g_Session->rank.item_gauge;
    CHECK(!Session_IsHeld());
    Session_SetHeld(SIDE_P1, true);
    CHECK(Session_IsHeld());
    Session_AdvanceRank(false);
    CHECK_EQ_INT(g_Session->rank.item_gauge, gauge);
}

TEST(the_shown_score_counts_up_by_a_fifteenth)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_AddScore(SIDE_P2, 1509);
    CHECK_EQ_INT(g_Session->sides[SIDE_P2].score.value, 150);
    Session_CountScore();
    CHECK_EQ_INT(g_Session->sides[SIDE_P2].score.shown, 10);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].score.shown, 0);
    Session_EndScore();
    CHECK_EQ_INT(g_Session->sides[SIDE_P2].score.shown, 150);
}

TEST(the_story_extends_from_the_shown_score_up_to_five)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives, 2);
    Session_AddScore(SIDE_P1, 10000000);
    CHECK(!Session_GiveExtend());
    Session_EndScore();
    CHECK(Session_GiveExtend());
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives, 3);
    CHECK(!Session_GiveExtend());
    for (int32_t i = 0; i < 4; i++) {
        Session_AddScore(SIDE_P1, 20000000);
        Session_EndScore();
        CHECK(Session_GiveExtend());
    }
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].extends, 99999);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives, 7);
    Session_AddScore(SIDE_P1, 900000000);
    Session_EndScore();
    CHECK(!Session_GiveExtend());
}

TEST(a_match_gives_no_extends)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_AddScore(SIDE_P1, 100000000);
    Session_EndScore();
    CHECK(!Session_GiveExtend());
}

TEST(the_end_of_a_match_records_its_stage_and_characters)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_TEWI, DIFFICULTY_NORMAL, 1);
    Session_SetCharacter(SIDE_P2, CHARACTER_EIKI);
    Session_SetStageChoice(CHARACTER_EIKI);
    Session_PickOpponent();
    Session_EndMatch();
    CHECK_EQ_INT(g_Session->match.prev_stage, 15);
    CHECK_EQ_INT(g_Session->match.prev_characters[SIDE_P1], CHARACTER_TEWI);
    CHECK_EQ_INT(g_Session->match.prev_characters[SIDE_P2], CHARACTER_EIKI);
}

TEST(a_death_lowers_the_item_gauge_and_the_tier)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_ResetRank();
    // The tier rises on frames 719, 1439 and 2159, to 5.
    for (int32_t i = 0; i < 2160; i++) {
        Session_AdvanceRank(false);
    }
    CHECK_EQ_INT(g_Session->rank.tier, 5);
    const int32_t gauge = g_Session->rank.item_gauge;
    CHECK(gauge > 6000 && gauge < 7500);
    Session_LowerRankOnDeath();
    CHECK_EQ_INT(g_Session->rank.tier, 3);
    CHECK_EQ_INT(g_Session->rank.item_gauge, gauge - 1500);
    Session_LowerRankOnDeath();
    CHECK_EQ_INT(g_Session->rank.tier, 2);
    for (int32_t i = 0; i < 4; i++) {
        Session_LowerRankOnDeath();
    }
    CHECK_EQ_INT(g_Session->rank.tier, 2);
    CHECK_EQ_INT(g_Session->rank.item_gauge, 0);
}

// Plays rounds lost by P1 on the stage.
static void M_LoseRounds(const int32_t rounds)
{
    for (int32_t i = 0; i < rounds; i++) {
        Session_AddRoundWin(SIDE_P2);
    }
}

TEST(the_story_cpu_level_follows_the_rounds_played)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_SetRound(3);
    M_LoseRounds(1);
    Session_SetStoryCpuLevel();
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P2], 12);
    // Past the row's five, the original reads on into the next round's.
    M_LoseRounds(4);
    Session_SetStoryCpuLevel();
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P2], 18);
    // On a continued stage, four rounds played or more read the last.
    Session_Continue(0);
    Session_SetStoryCpuLevel();
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P2], 7);
}

TEST(the_story_cpu_level_past_the_table_reads_the_match_levels)
{
    M_Setup(SESSION_MODE_EXTRA, CHARACTER_REIMU, DIFFICULTY_EXTRA, 1);
    Session_SetRound(8);
    M_LoseRounds(5);
    Session_SetStoryCpuLevel();
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P2], 30);
}

TEST(a_match_keeps_its_cpu_levels_between_rounds)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_HARD, 1);
    Session_SetStageChoice(CHARACTER_REIMU);
    Session_PickOpponent();
    M_LoseRounds(1);
    Session_SetStoryCpuLevel();
    CHECK_EQ_INT(g_Session->story.cpu_levels[SIDE_P2], 50);
}

TEST(a_lost_story_round_takes_a_life_from_p1)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_LoseLife();
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives, 1);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives_lost, 1);
}

TEST(a_continue_restores_the_lives_and_zeroes_scores_and_wins)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_AddScore(SIDE_P1, 1000);
    Session_AddScore(SIDE_P2, 2000);
    Session_CountScore();
    M_LoseRounds(2);
    Session_LoseLife();
    Session_LoseLife();
    Session_Continue(2);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK_EQ_INT((int32_t)g_Session->sides[side].score.value, 0);
        CHECK_EQ_INT((int32_t)g_Session->sides[side].score.shown, 0);
        CHECK_EQ_INT((int32_t)g_Session->sides[side].score.step, 0);
        CHECK_EQ_INT(g_Session->match.wins[side], 0);
    }
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives, 4);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].continues_used, 1);
    CHECK(g_Session->run.continued);
    CHECK(g_Session->run.continued_this_stage);
    // The rounds played stay; the next stage forgets the continue.
    CHECK_EQ_INT(g_Session->match.rounds_played, 2);
    Session_StartStage(false);
    CHECK(!g_Session->run.continued_this_stage);
    CHECK(g_Session->run.continued);
}

TEST(a_cpu_side_charges_slowly_whatever_its_setting)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_SetCpu(SIDE_P2, true);
    const int32_t charges[2] = {
        SETTINGS_CHARGE_CHARGE,
        SETTINGS_CHARGE_CHARGE,
    };
    Session_SetCharges(charges);
    CHECK_EQ_INT(g_Session->run.charges[SIDE_P1], SETTINGS_CHARGE_CHARGE);
    CHECK_EQ_INT(g_Session->run.charges[SIDE_P2], SETTINGS_CHARGE_SLOW);
}

TEST(the_story_last_round_gives_no_further_extends)
{
    M_Setup(SESSION_MODE_STORY, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_StopExtends();
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].extends, 9999);
    Session_AddScore(SIDE_P1, 900000000);
    Session_EndScore();
    CHECK(!Session_GiveExtend());
}

TEST(lowering_the_item_gauge_stops_at_0)
{
    M_Setup(SESSION_MODE_MATCH, CHARACTER_REIMU, DIFFICULTY_NORMAL, 1);
    Session_ResetRank();
    for (int32_t i = 0; i < 10; i++) {
        Session_AdvanceRank(false);
    }
    const int32_t gauge = g_Session->rank.item_gauge;
    CHECK(gauge > 20);
    Session_LowerItemGauge(20);
    CHECK_EQ_INT(g_Session->rank.item_gauge, gauge - 20);
    Session_LowerItemGauge(500);
    CHECK_EQ_INT(g_Session->rank.item_gauge, 0);
}
