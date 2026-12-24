#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/buttons.h"
#include "th10/effect_pool.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/item_pool.h"
#include "th10/player.h"
#include "th10/render.h"
#include "th10/session.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <string.h>

#define M_LISTS_OFFSET 0x110
#define M_FIRST_SHOT 0x160
#define M_SHOT_SIZE 0x34
#define M_ITEM_SPRITE 343
#define M_ITEM_SCRIPT 374
#define M_LAST_SCRIPT 393

static char *m_Directory;

// Writes a shot type whose ten lists hold no shot.
static void M_WriteSht(void)
{
    uint8_t bytes[M_FIRST_SHOT + M_SHOT_SIZE] = { 0 };
    const uint16_t header[2] = { 3, 10 };
    memcpy(bytes, header, sizeof(header));
    const float speeds[2] = { 4.5f, 2.0f };
    memcpy(&bytes[0x10], speeds, sizeof(speeds));
    const uint32_t offset = M_FIRST_SHOT;
    for (int32_t list = 0; list < 10; list++) {
        memcpy(&bytes[M_LISTS_OFFSET + list * 8], &offset, sizeof(offset));
    }
    bytes[M_FIRST_SHOT] = 0xff;
    Th10Data_WriteFile(m_Directory, "pl00a.sht", bytes, sizeof(bytes));
}

static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    const int32_t script = AnmBuilder_BeginScript(anm, 0);
    AnmBuilder_End(anm, script);
    AnmBuilder_WriteFile(&builder, m_Directory, "pl00.anm");
}

// Writes bullet.anm with a sprite and a script for each number up to the
// items' flash, both spread over the builder's entries, which number on
// from each other. Each item's script shows its sprite.
static void M_WriteBulletAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *anm = nullptr;
    for (int32_t i = 0; i <= M_LAST_SCRIPT; i++) {
        if (i % ANM_BUILDER_MAX_SCRIPTS == 0) {
            anm = AnmBuilder_Add(&builder, 256, 256, "@");
        }
        AnmBuilder_AddSprite(anm, i, 0.0f, 0.0f, 16.0f, 16.0f);
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite[1] = { M_ITEM_SPRITE + i - M_ITEM_SCRIPT };
        if (i >= M_ITEM_SCRIPT && i < M_ITEM_SCRIPT + ITEM_SMALL_FAITH) {
            AnmBuilder_Instr(anm, script, 3, 0, 0, sprite, 1);
        }
        AnmBuilder_Instr(anm, script, 63, 0, 0, sprite, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "bullet.anm");
}

static void M_Run(const BUTTONS_SAMPLE input, const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Buttons_Latch(&input);
        Buttons_Update();
        Buttons_TakeLive();
        Chain_RunCalc();
    }
}

// Starts a game at power with the player and the items, and lets the
// player fly in.
static void M_Setup(const char *const case_name, const int32_t power)
{
    static const TH10_DATA_FILE version = { "th10_0100a.ver", "0100a" };
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &version, 1);
    M_WriteSht();
    M_WriteAnm();
    M_WriteBulletAnm();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_StartGame(0, 0);
    Session_SetPower(power);
    CHECK(Result_Log(Player_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(ItemPool_Register(), LOG_LEVEL_ERROR));
    M_Run((BUTTONS_SAMPLE) {}, 61);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
}

static void M_Teardown(void)
{
    ItemPool_Remove();
    Player_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

// Moves the player up above the collect line.
static void M_GoAboveTheLine(void)
{
    for (int32_t i = 0; i < 200 && g_Player->pos.y >= 128.0f; i++) {
        M_Run((BUTTONS_SAMPLE) { .up = true }, 1);
    }
    CHECK(g_Player->pos.y < 128.0f);
}

static void M_Spawn(const ITEM_TYPE type, const VEC3 pos)
{
    ItemPool_Spawn(pos, type, 0xffffffff, -MATH_HALF_PI, 0.0f);
}

static const ITEM *M_FindType(const ITEM_TYPE type)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        const ITEM *const item = &g_ItemPool->items[i];
        if (item->state != ITEM_FREE && item->type == type) {
            return item;
        }
    }
    return nullptr;
}

TEST(an_item_falls_below_the_line_and_flies_to_the_player_above_it)
{
    M_Setup("collect_line", 0);
    M_Spawn(ITEM_POINT, (VEC3) { 150.0f, 100.0f, 0.0f });
    M_Run((BUTTONS_SAMPLE) {}, 1);
    const ITEM *const item = M_FindType(ITEM_POINT);
    CHECK(item != nullptr);
    CHECK_EQ_INT(item->state, ITEM_FALLING);
    M_GoAboveTheLine();
    CHECK_EQ_INT(item->state, ITEM_SEEKING);
    M_Teardown();
}

TEST(an_item_below_the_line_draws_opaque_whatever_its_sprite)
{
    M_Setup("item_alpha", 0);
    GfxRecorder_Start();
    Render_Reset();
    CHECK(Result_Log(EffectPool_Register(), LOG_LEVEL_ERROR));
    const VEC3 pos = { 150.0f, 100.0f, 0.0f };
    ItemPool_Spawn(pos, ITEM_POINT, 0x10ffffffu, -MATH_HALF_PI, 0.0f);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    const ITEM *const item = M_FindType(ITEM_POINT);
    CHECK(item != nullptr);
    CHECK_EQ_INT(item->vm.sprite, M_ITEM_SPRITE + ITEM_POINT);
    Gfx_BeginTick((GFX_COLOR) {});
    ItemPool_Draw();
    Gfx_EndTick();
    CHECK_EQ_INT(item->vm.color >> 24, 0xff);
    GfxRecorder_Stop();
    M_Teardown();
}

TEST(a_point_item_scores_ten_times_the_faith_above_y_144)
{
    M_Setup("point_value", 0);
    M_GoAboveTheLine();
    Session_SetFaith(60000);
    const int32_t rank = g_Session->rank;
    const int32_t next = g_GuiPopups->next;
    M_Spawn(ITEM_POINT, g_Player->pos);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK(M_FindType(ITEM_POINT) == nullptr);
    CHECK_EQ_INT(g_Session->score.value, 6000);
    CHECK_EQ_INT(g_Session->rank, rank + 8);
    // It shows the 60000 points it adds, in yellow, where it was taken.
    const GUI_POPUP *const popup = &g_GuiPopups->popups[next];
    CHECK(popup->active);
    CHECK_EQ_INT(popup->length, 5);
    CHECK_EQ_INT(popup->glyphs[4], 6);
    CHECK_EQ_INT((int32_t)popup->color, (int32_t)0xffffff00u);
    M_Teardown();
}

TEST(a_point_item_at_the_bottom_scores_5000_less_than_half)
{
    M_Setup("point_bottom", 0);
    Session_SetFaith(60000);
    // At y 400, 256 / 304 of the way to the bottom.
    M_Spawn(ITEM_POINT, g_Player->pos);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    const int32_t penalty = (int32_t)((256.0f / 304.0f) * (3000.0f - 5000.0f));
    const int32_t value = 30000 - penalty;
    CHECK_EQ_INT(g_Session->score.value, (value - value % 10) / 10);
    M_Teardown();
}

TEST(filling_the_power_turns_power_items_into_faith)
{
    M_Setup("full_power", 99);
    const ANM_ID banner = g_Gui->banner;
    M_Spawn(ITEM_POWER, (VEC3) { 150.0f, 100.0f, 0.0f });
    M_Spawn(ITEM_BIG_POWER, g_Player->pos);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(g_Session->player.power, SESSION_POWER_MAX);
    CHECK(g_Gui->banner != 0 && g_Gui->banner != banner);
    CHECK_EQ_INT(g_Player->option_count, 4);
    CHECK(M_FindType(ITEM_POWER) == nullptr);
    CHECK(M_FindType(ITEM_SMALL_FAITH) != nullptr);
    // At full power, power items drop as faith already.
    M_Spawn(ITEM_BIG_POWER, (VEC3) { -150.0f, 100.0f, 0.0f });
    CHECK(M_FindType(ITEM_BIG_POWER) == nullptr);
    M_Teardown();
}

TEST(a_power_item_at_full_power_adds_nothing)
{
    M_Setup("power_cap", SESSION_POWER_MAX);
    M_Spawn(ITEM_BOSS_POWER, g_Player->pos);
    const ITEM *const item = M_FindType(ITEM_FULL_POWER_POINT);
    CHECK(item != nullptr);
    Session_SetFaith(60000);
    const ANM_ID banner = g_Gui->banner;
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(g_Session->player.power, SESSION_POWER_MAX);
    CHECK(g_Gui->banner == banner);
    CHECK_EQ_INT(g_Session->score.value, 6000);
    M_Teardown();
}

TEST(a_life_item_shows_the_extend_banner_below_the_most_lives)
{
    M_Setup("life", 0);
    const int32_t lives = g_Session->player.lives;
    const ANM_ID banner = g_Gui->banner;
    M_Spawn(ITEM_LIFE, g_Player->pos);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(g_Session->player.lives, lives + 1);
    CHECK(g_Gui->banner != 0 && g_Gui->banner != banner);
    M_Teardown();
}

TEST(a_life_item_at_the_most_lives_shows_no_banner)
{
    M_Setup("life_cap", 0);
    Session_AddLives(SESSION_LIVES_MAX);
    const ANM_ID banner = g_Gui->banner;
    M_Spawn(ITEM_LIFE, g_Player->pos);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(g_Session->player.lives, SESSION_LIVES_MAX);
    CHECK(g_Gui->banner == banner);
    M_Teardown();
}

TEST(a_faith_item_gives_more_on_hard)
{
    M_Setup("faith", 0);
    Session_SetDifficulty(DIFFICULTY_HARD);
    M_Spawn(ITEM_FAITH, g_Player->pos);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN + 800);
    CHECK(g_Session->faith.gauge.current > 0);
    M_Teardown();
}

TEST(an_item_in_the_attract_box_flies_to_the_player)
{
    M_Setup("attract", 0);
    VEC3 pos = g_Player->pos;
    pos.y -= g_Player->box.collect_size.y * 0.9f;
    M_Spawn(ITEM_POINT, pos);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    const ITEM *const item = M_FindType(ITEM_POINT);
    CHECK(item != nullptr);
    CHECK_EQ_INT(item->state, ITEM_ATTRACTED);
    M_Teardown();
}

TEST(cancel_items_wait_by_their_slot_then_launch)
{
    M_Setup("cancel", 0);
    for (int32_t i = 0; i < 4; i++) {
        ItemPool_Spawn(
            (VEC3) { 0.0f, 100.0f, 0.0f }, ITEM_CANCEL, 0xffffffff,
            -MATH_HALF_PI, 1.0f);
    }
    CHECK_EQ_INT(g_ItemPool->cancel_items[3].delay, 3);
    M_Run((BUTTONS_SAMPLE) {}, 1);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].state, ITEM_LAUNCHED);
    CHECK_EQ_INT(g_ItemPool->cancel_items[3].state, ITEM_WAITING);
    M_Teardown();
}

TEST(an_item_s_velocity_rounds_as_the_x87_does)
{
    M_Setup("x87_velocity", 0);
    const float angle = 0.7f;
    ItemPool_Spawn(
        (VEC3) { 0.0f, 100.0f, 0.0f }, ITEM_POINT, 0xffffffff, angle, 2.2f);
    const ITEM *const item = M_FindType(ITEM_POINT);
    CHECK(item != nullptr);
    float x;
    float y;
    X87_SinCosScale(angle, 2.2f, &x, &y);
    CHECK(memcmp(&item->velocity.x, &x, sizeof(x)) == 0);
    CHECK(memcmp(&item->velocity.y, &y, sizeof(y)) == 0);
    M_Teardown();
}

TEST(a_reset_keeps_the_next_cancel_slot)
{
    M_Setup("cancel_reset", 0);
    ItemPool_Spawn(
        (VEC3) { 0.0f, 100.0f, 0.0f }, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI,
        1.0f);
    ItemPool_Reset();
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].state, ITEM_FREE);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    ItemPool_Spawn(
        (VEC3) { 0.0f, 100.0f, 0.0f }, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI,
        1.0f);
    CHECK_EQ_INT(g_ItemPool->cancel_items[1].state, ITEM_WAITING);
    CHECK_EQ_INT(g_ItemPool->cancel_items[1].delay, 1);
    M_Teardown();
}

TEST(a_death_fans_out_seven_power_items_three_of_them_big)
{
    M_Setup("death_fan", 80);
    // Waits out the invulnerability of the respawn.
    M_Run((BUTTONS_SAMPLE) {}, 60);
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    CHECK_EQ_INT(Player_CheckHit(g_Player->pos, size), PLAYER_CONTACT_HIT);
    M_Run((BUTTONS_SAMPLE) {}, 13);
    CHECK_EQ_INT(g_Session->player.power, 16);
    int32_t power = 0;
    int32_t big_power = 0;
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        const ITEM *const item = &g_ItemPool->items[i];
        power += item->state != ITEM_FREE && item->type == ITEM_POWER;
        big_power += item->state != ITEM_FREE && item->type == ITEM_BIG_POWER;
    }
    CHECK_EQ_INT(power, 4);
    CHECK_EQ_INT(big_power, 3);
    // The fan aims up from the middle of the bottom.
    CHECK(g_ItemPool->items[3].velocity.y < -2.8f);
    M_Teardown();
}
