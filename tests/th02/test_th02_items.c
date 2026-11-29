#include "tests/test.h"
#include "tests/th02/fakes/performance.h"
#include "tests/th02/fakes/player.h"
#include "tests/th02/fakes/playfield.h"
#include "tests/th02/fakes/random.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/th02_player_graphics.h"
#include "tests/th02/th02_sound.h"
#include "th02/items.h"
#include "th02/player.h"

#include <string.h>

typedef struct {
    TEST_PLAYER_GRAPHICS graphics;
    POINT_NUMBER_FONT font;
} FIXTURE;

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    TestPlayerGraphics_Init(&fixture->graphics);
    Items_Init();
    Items_ResetStage(4);
    memset(&fake_Rng, 0, sizeof(fake_Rng));
    Score_Init();
    memset(&fake_Performance, 0, sizeof(fake_Performance));
    Text_InitRam();
    Player_Init();
}

static void M_Free(FIXTURE *const fixture)
{
    TestPlayerGraphics_Free(&fixture->graphics);
}

TEST(init_zeroes_the_bank_and_adds_fill_it_in_order)
{
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK_EQ_INT(g_Items->big_power, 0);
    CHECK_EQ_INT(g_Items->point_count, 0);
    CHECK_EQ_INT(g_Items->frame, 0);
    CHECK_EQ_INT(g_Items->overflow, 0);
    CHECK_EQ_INT(g_Items->cycle, 0);
    CHECK_EQ_INT(g_Items->frame_score, 0);
    CHECK_EQ_INT(g_Items->current.x, 0);
    CHECK_EQ_INT(g_Items->slots[ITEM_COUNT - 1].state, ENTITY_FREE);
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        Items_Add(200, 300, ITEM_POWER);
        CHECK_EQ_INT(g_Items->slots[i].state, ENTITY_ACTIVE);
        CHECK_EQ_INT(g_Items->slots[i].kind, ITEM_POWER);
        CHECK_EQ_INT(g_Items->slots[i].position[0].x, 200);
    }
    Items_Add(200, 300, ITEM_POINT);
    CHECK_EQ_INT(g_Items->slots[ITEM_COUNT - 1].kind, ITEM_POWER);
    Items_ResetStage(2);
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        CHECK_EQ_INT(g_Items->slots[i].state, ENTITY_FREE);
    }
    CHECK_EQ_INT(g_Items->slots[0].kind, ITEM_POWER);
    M_Free(&fixture);
}

TEST(gameover_drops_do_not_consume_rng)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fake_Rng.cursor = 2;
    fake_Miss.item_gameover = 1;
    Items_Drop(300, 320);
    CHECK_EQ_INT(fake_Rng.cursor, 2);
    for (size_t i = 0; i < 5; i++) {
        CHECK_EQ_INT(g_Items->slots[i].kind, ITEM_BIG_POWER);
        CHECK_EQ_INT(g_Items->slots[i].state, ENTITY_ACTIVE);
    }
    CHECK_EQ_INT(g_Items->slots[5].state, ENTITY_FREE);
    M_Free(&fixture);
}

TEST(capped_bomb_rewards_precede_removal_effect_skill_commit_and_ranked_delta)
{
    FIXTURE fixture;
    M_Init(&fixture);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Items_Add(200, 100, ITEM_BOMB);
    fake_Player.current = (ENTITY_POINT) { 200, 90 };
    fake_Score.bombs = 5;
    fake_Score.delta = 10;
    fake_Performance.collected = 16;
    fake_Performance.item_skill = INT16_MAX;
    fake_Playfield = (PLAYFIELD_PAGES) { 0, 0, 0 };
    Items_Update(4, &fixture.graphics.patterns, &fixture.font);
    CHECK_EQ_INT(g_Items->slots[0].state, ENTITY_REMOVE);
    TestSound_Check(&sound, -1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 13);
    CHECK_EQ_INT(fake_Performance.collected, 0);
    CHECK_EQ_INT(fake_Performance.item_skill, INT16_MIN);
    CHECK_EQ_INT(fake_Score.delta, 10 + 6553 * 8);
    CHECK_EQ_INT(fake_Score.bombs, 5);
    TestSound_Free(&sound);
    M_Free(&fixture);
}
