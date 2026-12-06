#include "tests/pc98/fakes/zun/random.h"
#include "tests/test.h"
#include "tests/th02/fakes/bullets.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/performance.h"
#include "tests/th02/fakes/playfield.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/th02_player_graphics.h"
#include "tests/th02/th02_sound.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_video.h"
#include "th02/background.h"
#include "th02/bomb.h"
#include "th02/bullets.h"
#include "th02/effects.h"
#include "th02/items.h"
#include "th02/player.h"
#include "th02/shots.h"

#include "core/base/arena.h"
#include "core/base/memory.h"

#include <string.h>

TEST(initialization_and_position_reset_preserve_their_distinct_scopes)
{
    Player_Init();
    CHECK_EQ_INT(g_Shots->slots[0].state, ENTITY_FREE);
    CHECK_EQ_INT(g_Shots->option_frames_per_age, 4);
    CHECK_EQ_INT(g_Shots->fire_cycle, 0);
    CHECK_EQ_INT(g_Shots->target.x, -1);
    CHECK_EQ_INT(g_Shots->target.y, -1);
    CHECK_EQ_INT(g_Shots->unused_target_x, -1);
    CHECK_EQ_INT(g_Bomb->active, 0);
    CHECK_EQ_INT(g_Bomb->stage_bombs, 0);
    CHECK_EQ_INT(g_PlayerMiss->frame, 0);
    CHECK_EQ_INT(g_PlayerMiss->stage_misses, 0);
    CHECK_EQ_INT(g_Player->power, 1);
    CHECK_EQ_INT(g_Player->option_sprite, 72);
    CHECK_EQ_INT(g_Shots->weapon.parameter[0], 64);
    CHECK_EQ_INT(g_Shots->weapon.parameter[1], 76);
    CHECK_EQ_INT(g_Shots->weapon.cycle[0], 255);
    Player_SetPower(9);
    Player_BeginStage(0);
    CHECK_EQ_INT(g_Player->position[0].x, 208);
    CHECK_EQ_INT(g_Player->position[1].y, 336);
    CHECK_EQ_INT(g_Player->power, 9);
    fake_Playfield = (PLAYFIELD_PAGES) { 1, 0, 0 };
    for (unsigned frame = 0; frame < 200; frame++) {
        Player_Control(GAME_KEY_DOWN_LEFT);
    }
    CHECK_EQ_INT(g_Player->current.x, 28);
    CHECK_EQ_INT(g_Player->current.y, 344);
    CHECK_EQ_INT(g_Player->position[1].x, 28);
    CHECK_EQ_INT(g_Player->position[0].x, 208);
    for (unsigned frame = 0; frame < 200; frame++) {
        Player_Control(GAME_KEY_UP_RIGHT);
    }
    CHECK_EQ_INT(g_Player->current.x, 390);
    CHECK_EQ_INT(g_Player->current.y, 16);
    Player_Hit();
    CHECK_EQ_INT(g_Player->hit, 1);
    Player_BeginStage(0);
    CHECK_EQ_INT(g_Player->position[1].x, 208);
    CHECK_EQ_INT(g_Player->hit, 0);
}

TEST(keypad_priority_page_speed_and_clamp_effects_keep_option_positions)
{
    Player_Init();
    Player_BeginStage(0);
    fake_Playfield = (PLAYFIELD_PAGES) { 1, 0, 0 };
    for (unsigned frame = 0; frame < 200; frame++) {
        Player_Control(GAME_KEY_UP_LEFT);
    }
    CHECK_EQ_INT(g_Player->position[1].x, 28);
    CHECK_EQ_INT(g_Player->position[1].y, 16);
    Player_Control(GAME_KEY_UP_LEFT | GAME_KEY_DOWN | GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Player->current.x, 28);
    CHECK_EQ_INT(g_Player->current.y, 16);
    CHECK_EQ_INT(g_Player->sprite, 2);
    CHECK_EQ_INT(g_Player->option[1].x, 15);
    CHECK_EQ_INT(g_Player->option[1].y, 35);
    Player_Control(GAME_KEY_UP_LEFT | GAME_KEY_DOWN_RIGHT | GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Player->current.x, 32);
    CHECK_EQ_INT(g_Player->sprite, 3);
    CHECK_EQ_INT(g_Player->option[1].x, 12);
    Player_Control(GAME_KEY_UP | GAME_KEY_DOWN | GAME_KEY_LEFT);
    CHECK_EQ_INT(g_Player->current.x, 32);
    CHECK_EQ_INT(g_Player->sprite, 0);
    CHECK_EQ_INT(g_Player->option[1].x, 16);
}

TEST(firing_emits_real_shots_before_bomb)
{
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Player_Init();
    Player_BeginStage(0);
    Text_InitRam();
    Score_Init();
    fake_Score.bombs = 3;
    memset(&fake_Performance, 0, sizeof(fake_Performance));
    Fake_Reset();
    Background_Init();
    fake_Playfield = (PLAYFIELD_PAGES) { 0, 1, 0 };
    Player_Control(GAME_KEY_SHOT | GAME_KEY_BOMB);
    CHECK_EQ_INT(g_Shots->slots[0].state, ENTITY_ACTIVE);
    CHECK_EQ_INT(g_Shots->slots[0].position[0].x, 216 * 16);
    CHECK_EQ_INT(g_Shots->slots[0].sprite, 0x34);
    CHECK_EQ_INT(g_Shots->slots[1].state, ENTITY_FREE);
    CHECK_EQ_INT(g_Shots->weapon.parameter[0], 0x34);
    TestSound_Check(&sound, -1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 9);
    CHECK_EQ_INT(g_Bomb->active, 1);
    CHECK_EQ_INT(g_Player->bomb_invincible, 1);
    CHECK_EQ_INT(g_Bomb->stage_bombs, 1);
    CHECK_EQ_INT(fake_Score.bombs, 2);
    CHECK_EQ_INT(fake_Performance.total_bombs, 1);
    CHECK_EQ_INT(Fake_CallCount("Bullets_RemoveAll"), 1);
    CHECK_EQ_INT(g_Shots->weapon.cooldown[0], 8);
    CHECK_EQ_INT(g_Shots->weapon.cycle[0], 1);
    TestSound_Free(&sound);
}

TEST(player_draws_and_cleans_rolling_body_and_options_on_the_selected_page)
{
    ARENA arena;
    Arena_Init(&arena, "TH02 player render test", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    TestVideo_Fill(0, 6);
    TestVideo_Fill(1, 12);
    Video_AccessPage(1);
    Video_SetSplit(123, 456, 789);
    Draw_ClipReset();
    Draw_ChargerInit();

    PATTERN_BANK patterns;
    Patterns_Init(&patterns, &g_HeapAllocator);
    uint8_t body[32 * 48];
    uint8_t option[16 * 16];
    memset(body, 5, sizeof(body));
    body[0] = 0;
    memset(option, 9, sizeof(option));
    CHECK(Result_Ignore(Patterns_Put(&patterns, 0, 32, 48, body, 0)));
    CHECK(Result_Ignore(Patterns_Put(&patterns, 72, 16, 16, option, 0)));
    CHECK(Result_Ignore(Patterns_ConvertTiny(&patterns, 72)));
    for (uint16_t sprite = 52; sprite <= 53; sprite++) {
        CHECK(
            Result_Ignore(Patterns_Put(&patterns, sprite, 16, 16, option, 0)));
        CHECK(Result_Ignore(Patterns_ConvertTiny(&patterns, sprite)));
    }
    Background_Init();
    Background_SetMode(TILE_BLACK);
    int16_t scroll = 63;
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Player_Init();
    Player_BeginStage(0);
    Player_SetPower(8);
    fake_Playfield = (PLAYFIELD_PAGES) { 1, 0, scroll };
    Player_Control(GAME_KEY_SHOT);
    CHECK_EQ_INT(g_Shots->slots[0].state, ENTITY_ACTIVE);
    CHECK_EQ_INT(g_Shots->slots[0].position[1].x, 216 * 16);
    CHECK_EQ_INT(g_Shots->slots[0].position[0].x, 0);
    TestSound_Check(&sound, -1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 1);
    CHECK(!Player_Update(0, false, &patterns, 0).game_over);
    CHECK_EQ_INT(g_Video->pages[1][399 * 640 + 208], 12);
    CHECK_EQ_INT(g_Video->pages[1][399 * 640 + 209], 5);
    CHECK_EQ_INT(g_Video->pages[1][46 * 640 + 239], 5);
    CHECK_EQ_INT(g_Video->pages[1][15 * 640 + 192], 9);
    CHECK_EQ_INT(g_Video->pages[1][30 * 640 + 255], 9);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    CHECK_EQ_INT(g_DrawGrcg->tiles[0], 255);
    CHECK_EQ_INT(g_DrawGrcg->tiles[1], 0);
    CHECK_EQ_INT(g_DrawGrcg->tiles[2], 0);
    CHECK_EQ_INT(g_DrawGrcg->tiles[3], 255);
    Player_Invalidate(false);
    Background_RepaintDirty();
    CHECK_EQ_INT(g_Video->pages[1][399 * 640 + 209], 0);
    CHECK_EQ_INT(g_Video->pages[1][46 * 640 + 239], 0);
    CHECK_EQ_INT(g_Video->pages[1][15 * 640 + 192], 0);
    CHECK_EQ_INT(g_Video->pages[1][30 * 640 + 255], 0);
    CHECK_EQ_INT(g_Video->pages[1][100 * 640 + 208], 12);
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        CHECK_EQ_INT(g_Video->pages[0][pixel], 6);
    }
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Video->second_address, 789);
    Patterns_Reset(&patterns);
    TestSound_Free(&sound);
    Arena_Free(&arena);
}

TEST(miss_keeps_score_display_and_current_position_lag_through_respawn)
{
    Effects_InitSparks();
    Items_Init();
    memset(&fake_Performance, 0, sizeof(fake_Performance));
    Text_InitRam();
    TEST_PLAYER_GRAPHICS graphics;
    TestPlayerGraphics_Init(&graphics);
    Player_Init();
    Player_BeginStage(0);
    Random_Reset();
    memset(fake_Random.ring, 1, sizeof(fake_Random.ring));
    fake_Playfield = (PLAYFIELD_PAGES) {};
    Player_Control(0);
    Player_Hit();
    Shots_SetWeaponLevel(9);
    Player_SetPower(80);
    Score_Init();
    fake_Score.lives = 2;
    fake_Score.bombs = 4;
    fake_Score.value = 100;
    fake_Score.delta = 77;
    const uint8_t start_bombs = 1;
    fake_Performance.value = 7;
    TEST_SOUND sound;
    TestSound_Init(&sound);
    const int16_t scroll = 63;
    TestTram_Fill(0xa5, 0xa5);
    fake_Playfield = (PLAYFIELD_PAGES) { 0, 0, scroll };
    CHECK(!Player_Update(0, false, &graphics.patterns, start_bombs).game_over);
    CHECK_EQ_INT(fake_Score.value, 177);
    CHECK_EQ_INT(fake_Score.delta, 0);
    CHECK_EQ_INT(TestTram_Code(4 * 80 + 56), 0xa5);
    CHECK_EQ_INT(fake_Performance.total_misses, 1);
    CHECK_EQ_INT(g_PlayerMiss->stage_misses, 1);
    CHECK_EQ_INT(g_PlayerMiss->active, 1);
    TestSound_Check(&sound, -1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 2);
    CHECK_EQ_INT(fake_Random.cursor, 0);
    CHECK_EQ_INT(g_Video->pages[0][399 * VIDEO_WIDTH + 208], 5);
    for (size_t frame = 2; frame < 24; frame++) {
        fake_Playfield = (PLAYFIELD_PAGES) { 0, 0, scroll };
        CHECK(!Player_Update(0, false, &graphics.patterns, start_bombs)
                   .drop_items);
    }
    fake_Playfield = (PLAYFIELD_PAGES) { 0, 0, scroll };
    const PLAYER_RESULT result =
        Player_Update(0, false, &graphics.patterns, start_bombs);
    CHECK(result.drop_items);
    CHECK(!result.last_life);
    CHECK(!result.game_over);
    CHECK_EQ_INT(result.drop_pos.x, 208);
    CHECK_EQ_INT(result.drop_pos.y, 336);
    Items_Drop(result.drop_pos.x, result.drop_pos.y, result.last_life);
    CHECK_EQ_INT(g_Player->invincibility, 220);
    CHECK_EQ_INT(g_Player->power, 64);
    CHECK_EQ_INT(g_Shots->weapon.level, 8);
    CHECK_EQ_INT(fake_Performance.value, 0);
    for (size_t i = 0; i < 5; i++) {
        const ITEM *const item = &g_Items->slots[i];
        CHECK_EQ_INT(item->state, ENTITY_ACTIVE);
        CHECK_EQ_INT(item->kind, i == 4 ? ITEM_BIG_POWER : ITEM_POINT);
        CHECK_EQ_INT(item->position[0].x, 208);
        CHECK_EQ_INT(item->position[0].y, 336 * 16);
        CHECK_EQ_INT(item->position[1].y, 336 * 16);
        CHECK_EQ_INT(item->drift_x, (int)i - 2);
    }
    CHECK_EQ_INT(g_Items->slots[5].state, ENTITY_FREE);
    CHECK_EQ_INT(fake_Random.cursor, 9);
    for (size_t frame = 25; frame <= 42; frame++) {
        fake_Playfield = (PLAYFIELD_PAGES) { 0, 0, scroll };
        CHECK(!Player_Update(0, false, &graphics.patterns, start_bombs)
                   .game_over);
    }
    CHECK_EQ_INT(g_Player->position[0].y, 408);
    CHECK_EQ_INT(g_Player->current.y, 404);
    fake_Playfield = (PLAYFIELD_PAGES) { 0, 0, scroll };
    CHECK(!Player_Update(0, false, &graphics.patterns, start_bombs).game_over);
    CHECK_EQ_INT(fake_Score.lives, 1);
    CHECK_EQ_INT(fake_Score.bombs, 1);
    CHECK_EQ_INT(g_Player->current.y, 408);
    CHECK_EQ_INT(g_Player->position[0].y, 366);
    CHECK_EQ_INT(g_Player->position[1].y, 366);
    fake_Playfield = (PLAYFIELD_PAGES) { 0, 0, scroll };
    CHECK(!Player_Update(0, false, &graphics.patterns, start_bombs).game_over);
    CHECK_EQ_INT(g_Player->current.y, 366);
    CHECK_EQ_INT(g_Player->position[0].y, 364);
    CHECK_EQ_INT(g_Video->pages[0][27 * VIDEO_WIDTH + 208], 1);
    for (size_t frame = 45; frame <= 68; frame++) {
        fake_Playfield = (PLAYFIELD_PAGES) { 0, 0, scroll };
        CHECK(!Player_Update(0, false, &graphics.patterns, start_bombs)
                   .game_over);
    }
    CHECK_EQ_INT(g_PlayerMiss->frame, 0);
    CHECK_EQ_INT(g_PlayerMiss->active, 0);
    CHECK_EQ_INT(g_Player->hit, 0);
    CHECK_EQ_INT(g_Player->invincibility, 176);
    TestSound_Free(&sound);
    TestPlayerGraphics_Free(&graphics);
}
