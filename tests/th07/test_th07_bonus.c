#include "tests/patch_builder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/files.h"
#include "th07/game_manager.h"
#include "th07/scenes/bonus.h"
#include "th07/strings.h"

#include "core/base/memory.h"
#include "stg/translation.h"

#include <stdio.h>
#include <string.h>

// Sets up stage 3 on Normal with 2 lives and 3 bombs, 300 graze, 120 point
// items and 70003 cherry, which give 985003 before the rank and penalty.
static void M_SetUp(void)
{
    memset(&g_GameManager, 0, sizeof(g_GameManager));
    Session_Reset();
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    Anm_Init(&g_HeapAllocator);
    Ascii_Reset();
    Session_SetStage(3);
    Session_SetDifficulty(DIFFICULTY_NORMAL);
    SESSION session = *g_Session;
    session.run.start_lives = 2;
    Session_Restore(&session);
    Session_SetLives(2.0f);
    Session_SetBombs(3.0f);
    session = *g_Session;
    session.player.graze = 300;
    session.player.point_items = 120;
    session.cherry.offset = 1000;
    session.cherry.max = 1000 + 70003;
    Session_Restore(&session);
}

static void M_TearDown(void)
{
    Ascii_Reset();
    Anm_Shutdown();
}

// Pushes the bonus and runs its first calc.
static void M_Push(void)
{
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SceneBonus.update(), CHAIN_CONTINUE);
}

// Returns the queued text that is text, or nullptr.
static const ASCII_STRING *M_FindString(const char *const text)
{
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        if (strcmp(g_AsciiText->strings[i].text, text) == 0) {
            return &g_AsciiText->strings[i];
        }
    }
    return nullptr;
}

// Draws the bonus into a new text queue and returns the total it shows, in
// tens of points.
static int32_t M_Total(void)
{
    Ascii_Reset();
    g_SceneBonus.draw();
    const int32_t count = g_AsciiText->string_count;
    CHECK(count > 0);
    int32_t total = 0;
    CHECK(
        sscanf(g_AsciiText->strings[count - 1].text, "Total = %d", &total)
        == 1);
    return total / 10;
}

// Pushes the bonus on difficulty with start_lives and returns its total.
static int32_t M_Clear(const int32_t difficulty, const uint8_t start_lives)
{
    M_SetUp();
    Session_SetDifficulty(difficulty);
    SESSION session = *g_Session;
    session.run.start_lives = start_lives;
    Session_Restore(&session);
    M_Push();
    return M_Total();
}

TEST(the_bonus_is_added_once_on_its_first_calc)
{
    M_SetUp();
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Session->score.value, 0);
    g_SceneBonus.update();
    // The original adds it in ten calls, each dropping its last digit.
    CHECK_EQ_INT(g_Session->score.value, 985000);
    g_SceneBonus.update();
    CHECK_EQ_INT(g_Session->score.value, 985000);
    M_TearDown();
}

TEST(the_bonus_takes_the_clear_as_it_is_pushed)
{
    M_SetUp();
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    SESSION session = *g_Session;
    session.player.graze = 0;
    session.player.point_items = 0;
    session.cherry.max = 0;
    Session_Restore(&session);
    g_SceneBonus.update();
    CHECK_EQ_INT(M_Total(), 985003);
    CHECK(M_FindString("Point  =  6000000") != nullptr);
    CHECK(M_FindString("Graze  =   150000") != nullptr);
    CHECK(M_FindString("Cherry =   700030") != nullptr);
    M_TearDown();
}

TEST(the_bonus_scales_by_difficulty)
{
    static const int32_t totals[] = {
        492501, 985003, 1182003, 1477504, 1970006, 1970006,
    };
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(M_Clear(i, 2), totals[i]);
        M_TearDown();
    }
}

TEST(the_bonus_wraps_as_32_bits)
{
    M_SetUp();
    Session_SetStage(1);
    Session_SetDifficulty(DIFFICULTY_LUNATIC);
    SESSION session = *g_Session;
    session.player.graze = 3000000;
    session.player.point_items = 0;
    session.cherry.max = g_Session->cherry.offset;
    Session_Restore(&session);
    M_Push();
    // 150100000 * 15 wraps to -2043467296.
    CHECK_EQ_INT(M_Total(), -204346729);
    M_TearDown();
}

TEST(the_start_lives_penalty_applies_on_every_difficulty)
{
    CHECK_EQ_INT(M_Clear(DIFFICULTY_NORMAL, 3), 492501);
    M_TearDown();
    CHECK_EQ_INT(M_Clear(DIFFICULTY_NORMAL, 4), 197000);
    M_TearDown();
    CHECK_EQ_INT(M_Clear(DIFFICULTY_EXTRA, 3), 985003);
    M_TearDown();
    M_SetUp();
    Session_SetPractice(true);
    SESSION session = *g_Session;
    session.run.start_lives = 4;
    session.player.graze = 0;
    session.player.point_items = 0;
    session.cherry.max = g_Session->cherry.offset + 1000;
    Session_Restore(&session);
    M_Push();
    CHECK_EQ_INT(M_Total(), (300000 + 1000) * 2 / 10);
    M_TearDown();
}

TEST(the_penalty_text_shows_below_extra_outside_practice)
{
    static const struct {
        int32_t difficulty;
        uint8_t start_lives;
        bool practice;
        const char *text;
    } cases[] = {
        { 0, 3, false, "Player Penalty*0.5" },
        { 3, 4, false, "Player Penalty*0.2" },
        { 1, 2, false, nullptr },
        { 4, 3, false, nullptr },
        { 1, 3, true, nullptr },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_Clear(cases[i].difficulty, cases[i].start_lives);
        Session_SetPractice(cases[i].practice);
        Ascii_Reset();
        g_SceneBonus.draw();
        CHECK(M_FindString("Stage Clear") != nullptr);
        const bool penalty = M_FindString("Player Penalty*0.5") != nullptr
            || M_FindString("Player Penalty*0.2") != nullptr;
        CHECK(penalty == (cases[i].text != nullptr));
        if (cases[i].text != nullptr) {
            CHECK(M_FindString(cases[i].text) != nullptr);
        }
        M_TearDown();
    }
}

TEST(the_last_stages_count_the_lives_and_the_bombs)
{
    static const struct {
        int32_t stage;
        bool practice;
        bool replay;
        int32_t replay_stage;
        bool counts;
    } cases[] = {
        { 5, false, false, 0, false }, { 6, false, false, 0, true },
        { 6, true, false, 0, false },  { 6, false, true, 0, false },
        { 6, false, true, 5, true },   { 6, false, true, 6, false },
        { 7, true, false, 0, true },   { 8, false, true, 0, true },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_SetUp();
        Session_SetStage(cases[i].stage);
        SESSION session = *g_Session;
        session.player.graze = 0;
        session.player.point_items = 0;
        session.cherry.max = g_Session->cherry.offset;
        Session_Restore(&session);
        Session_SetPractice(cases[i].practice);
        Session_SetReplay(cases[i].replay);
        fake_Replay.has_stage[cases[i].replay_stage] = true;
        M_Push();
        const int32_t clear = cases[i].stage * 100000;
        CHECK_EQ_INT(
            M_Total(), cases[i].counts ? clear + 4000000 + 1200000 : clear);
        CHECK(
            (M_FindString("Player = 40000000") != nullptr) == cases[i].counts);
        CHECK(
            (M_FindString("Bomb   = 12000000") != nullptr) == cases[i].counts);
        M_TearDown();
    }
}

TEST(the_total_shows_from_the_last_stage_until_the_next_is_added)
{
    M_SetUp();
    M_Push();
    g_GameManager.mode.next_stage = true;
    SESSION session = *g_Session;
    session.player.point_items = 0;
    Session_Restore(&session);
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_Total(), 985003);
    g_SceneBonus.update();
    CHECK_EQ_INT(M_Total(), 385003);
    g_GameManager.mode.next_stage = false;
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_Total(), 0);
    M_TearDown();
}

TEST(base_tsa_aligns_the_translated_stage_clear_table)
{
    M_SetUp();
    // (200000 + 60377) * 12 / 10 is 312452, the 3124520 of the total row.
    Session_SetStage(2);
    Session_SetDifficulty(DIFFICULTY_HARD);
    SESSION session = *g_Session;
    session.player.graze = 0;
    session.player.point_items = 0;
    session.cherry.max = g_Session->cherry.offset + 60377;
    Session_Restore(&session);
    M_Push();
    CHECK_EQ_INT(M_Total(), 312452);
    CHECK(M_FindString("Stage Clear")->pos.x == 144.0f);
    char *const patches = TestDir_Prepare("translated_stage_clear_patches");
    PatchBuilder_AddPatch(patches, "nmlgc/base_tsa", "{}");
    PatchBuilder_Write(
        patches, "nmlgc/base_tsa/th07/stringlocs.js",
        "{\"Rx98518\":\"title\",\"Rx984fc\":\"clear\",\"Rx98474\":\"rank\","
        "\"Rx98400\":\"total\"}");
    PatchBuilder_Write(
        patches, "nmlgc/base_tsa/stringdefs.js",
        "{\"title\":\"Complete\",\"clear\":\"Stage = %8d\",\"rank\":\"Hard "
        "x1.2\",\"total\":\"Sum = %8d0\"}");
    PATCH_STACK *stack = nullptr;
    CHECK(
        IS_OK(Patch_OpenStack(patches, "th07", &g_PatchGame, nullptr, &stack)));
    Translation_Init(stack, &g_TranslationGame);
    Ascii_Reset();
    g_SceneBonus.draw();
    const ASCII_STRING *const title = M_FindString("Complete");
    const ASCII_STRING *const clear = M_FindString("Stage =  2000000");
    const ASCII_STRING *const rank = M_FindString("Hard x1.2");
    const ASCII_STRING *const total = M_FindString("Sum =   3124520");
    CHECK(
        title != nullptr && clear != nullptr && rank != nullptr
        && total != nullptr);
    CHECK(title->pos.x == 112.0f);
    CHECK(clear->pos.x == title->pos.x && clear->pos.y == 160.0f);
    CHECK(rank->pos.x == title->pos.x && rank->pos.y == 240.0f);
    CHECK(total->pos.x == title->pos.x && total->pos.y == 256.0f);
    Translation_Shutdown();
    Patch_CloseStack(stack);
    Mem_Free(patches);
    M_TearDown();
}
