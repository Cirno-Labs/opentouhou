#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/file.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/item_pool.h"
#include "th11/player/movement.h"
#include "th11/playfield.h"
#include "th11/popup_pool.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <limits.h>
#include <string.h>

#define M_SCRIPT_COUNT 116
#define M_SPRITE_COUNT 363
#define M_SPRITE_NORMAL 0x158
#define M_SPRITE_ARROW 0x161

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const uint8_t m_Msg[] = {
    1, 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0, 255, 255, GUI_MSG_OP_END, 0,
};

static const char *const m_ShotFiles[] = {
    "pl00a.sht", "pl00b.sht", "pl00c.sht",
    "pl01a.sht", "pl01b.sht", "pl01c.sht",
};

static const ITEM_TYPE m_PowerTypes[] = {
    ITEM_POWER,
    ITEM_BIG_POWER,
    ITEM_BOSS_POWER,
    ITEM_BOSS_BIG_POWER,
};

static const float m_GameSpeeds[] = { 0.0f, 0.5f, 0.99f, 1.0f, 1.01f, 1.5f };

static const ITEM_TYPE m_DeathTypes[8][7] = {
    {
        ITEM_POWER,
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
        ITEM_POWER,
    },
    {
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
    },
    {
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
    },
    {
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
    },
    {
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
    },
    {
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
        ITEM_BIG_POWER,
    },
    {
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
        ITEM_BIG_POWER,
        ITEM_POWER,
    },
    {
        ITEM_POWER,
        ITEM_POWER,
        ITEM_POWER,
        ITEM_FULL_POWER,
        ITEM_POWER,
        ITEM_POWER,
        ITEM_POWER,
    },
};

static ANM_BUILDER m_Builder;
static ANM_VM m_Primary;
static SHOT_TYPE m_Shot;
static PLAYER_MOVEMENT m_Movement;
static ITEM_PLAYER m_Player;
static int32_t m_Mode;
static VEC3 m_CollectMin;
static VEC3 m_CollectMax;
static VEC3 m_AttractMin;
static VEC3 m_AttractMax;
static VEC3 m_FocusedMin;
static VEC3 m_FocusedMax;
static char *m_Directory;
static int32_t m_ScheduleCount;
static int32_t m_SpriteOffset;
static int32_t m_Schedule[4];
static CHAIN_ELEM m_Before;
static CHAIN_ELEM m_After;

static uint32_t M_FloatBits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void M_CheckFloat(const float value, const float expected)
{
    CHECK_EQ_INT(M_FloatBits(value), M_FloatBits(expected));
}

static void M_BuildAnm(const int32_t script_count, const int32_t sprite_count)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 512, 64, "@");
    for (int32_t i = 0; i < sprite_count; i++) {
        AnmBuilder_AddSprite(anm, i, (float)i, 0, 8, 8);
    }
    for (int32_t i = 0; i < script_count; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = i > 0x60 && i <= 0x69
            ? (uint32_t)(M_SPRITE_NORMAL + i - 0x60
                         + (i == 0x62 ? m_SpriteOffset : 0))
            : 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, script, 1, 30000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
}

static void M_PrepareFiles(void)
{
    m_Directory = TestDir_Prepare("item-pool");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    m_SpriteOffset = 0;
    M_BuildAnm(M_SCRIPT_COUNT, M_SPRITE_COUNT);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "ascii.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "front.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "text.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "player.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "bullet.anm");
    const SESSION_STAGE_ROUTE *const route = Session_GetStageRoute(STAGE_1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, route->logo_anm_path);
    Th11Data_WriteFile(
        m_Directory, route->msg_paths[CHARACTER_REIMU][0], m_Msg,
        sizeof(m_Msg));
    M_BuildAnm(115, M_SPRITE_COUNT);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "missing-script.anm");
    M_BuildAnm(M_SCRIPT_COUNT, M_SPRITE_COUNT - 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "missing-sprite.anm");
    m_SpriteOffset = 1;
    M_BuildAnm(M_SCRIPT_COUNT, M_SPRITE_COUNT);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "alternate.anm");
}

static void M_SetBounds(const VEC3 pos)
{
    memset(&m_CollectMin, 0, sizeof(m_CollectMin));
    m_CollectMin.x = pos.x - 4.0f;
    m_CollectMin.y = pos.y - 4.0f;
    memset(&m_CollectMax, 0, sizeof(m_CollectMax));
    m_CollectMax.x = pos.x + 4.0f;
    m_CollectMax.y = pos.y + 4.0f;
    memset(&m_AttractMin, 0, sizeof(m_AttractMin));
    m_AttractMin.x = pos.x - 16.0f;
    m_AttractMin.y = pos.y - 16.0f;
    memset(&m_AttractMax, 0, sizeof(m_AttractMax));
    m_AttractMax.x = pos.x + 16.0f;
    m_AttractMax.y = pos.y + 16.0f;
    memset(&m_FocusedMin, 0, sizeof(m_FocusedMin));
    m_FocusedMin.x = pos.x - 32.0f;
    m_FocusedMin.y = pos.y - 32.0f;
    memset(&m_FocusedMax, 0, sizeof(m_FocusedMax));
    m_FocusedMax.x = pos.x + 32.0f;
    m_FocusedMax.y = pos.y + 32.0f;
}

static void M_InitPlayerView(void)
{
    memset(&m_Player, 0, sizeof(m_Player));
    m_Player.collect_min = &m_CollectMin;
    m_Player.collect_max = &m_CollectMax;
    m_Player.attract_min = &m_AttractMin;
    m_Player.attract_max = &m_AttractMax;
    m_Player.focused_min = &m_FocusedMin;
    m_Player.focused_max = &m_FocusedMax;
    m_Player.attraction_speed = 6.0f;
    m_Mode = PLAYER_MODE_ALIVE;
    m_Player.mode = &m_Mode;
    M_SetBounds(m_Movement.pos);
}

static void M_Init(void)
{
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    GameTime_Resume();
    Session_Reset();
    Progress_Reset();
    Sound_Reset();
    Buttons_ClearPlay();
    memset(&m_Primary, 0, sizeof(m_Primary));
    memset(&m_Movement, 0, sizeof(m_Movement));
    memset(&m_Shot, 0, sizeof(m_Shot));
    m_ScheduleCount = 0;
}

static void M_Begin(void)
{
    M_PrepareFiles();
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    M_Init();
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(PLAYER_ANM_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "bullet.anm"), LOG_LEVEL_ERROR));
    m_Shot.power_levels = 4;
    m_Shot.power_unit = 20;
    m_Shot.speed = 4.5f;
    m_Shot.speed_diagonal = 3.125f;
    m_Shot.speed_focused = 2.0f;
    m_Shot.speed_diagonal_focused = 1.375f;
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(Result_Log(
        Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Session_StartGame(0, 0), LOG_LEVEL_ERROR));
    M_InitPlayerView();
    CHECK(Result_Log(Gui_Register(&m_Movement.pos), LOG_LEVEL_ERROR));
    Gui_StartStage(true, false, 1);
    Gui_SetEnabled(false);
    CHECK(Result_Log(PopupPool_Register(&m_Movement.pos), LOG_LEVEL_ERROR));
    CHECK(
        Result_Log(ItemPool_Register(&m_Movement, &m_Player), LOG_LEVEL_ERROR));
    ItemPool_SetEnabled(true);
    Sound_Reset();
}

static void M_End(void)
{
    ItemPool_Remove();
    PopupPool_Remove();
    Gui_Remove(false);
    Player_DestroyMovement(&m_Movement);
    Player_FreeShotType(&m_Shot);
    Anm_InitVm(&m_Primary);
    Ascii_Remove();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
}

static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    }
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static void M_Restore(const SESSION *const state)
{
    Session_Restore(state);
}

static void M_SetPower(const int32_t power)
{
    Session_SetPower(power);
    Player_RefreshOptions(&m_Movement);
}

static void M_Collect(const ITEM_TYPE type)
{
    ItemPool_Spawn(m_Movement.pos, type, 0xffffffff, 0, 0);
    M_Run(1);
}

static int32_t M_GetPopupValue(const POPUP *const popup)
{
    if (popup->length > 0 && popup->glyphs[0] == 10) {
        return -1;
    }
    int32_t value = 0;
    for (int32_t i = popup->length - 1; i >= 0; i--) {
        value = value * 10 + popup->glyphs[i];
    }
    return value;
}

static const POPUP *M_GetLastPopup(void)
{
    CHECK(g_PopupPool->next > 0);
    const int32_t index = g_PopupPool->next > 0 ? g_PopupPool->next - 1 : 0;
    return &g_PopupPool->popups[index];
}

static void M_CheckLastPopup(const int32_t value, const uint32_t color)
{
    const POPUP *const popup = M_GetLastPopup();
    CHECK(popup->active);
    CHECK_EQ_INT(M_GetPopupValue(popup), value);
    CHECK_EQ_INT(popup->color, color);
    CHECK_EQ_INT(popup->timer.current, 0);
}

static void M_CheckSound(const int32_t index, const int32_t sound)
{
    CHECK_EQ_INT(g_SoundEvents->queue[index], sound);
}

static int32_t M_GetLiveCount(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        count += g_ItemPool->items[i].state != ITEM_FREE;
    }
    for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
        count += g_ItemPool->cancel_items[i].state != ITEM_FREE;
    }
    return count;
}

TEST(ordinary_spawns_clamp_position_and_keep_distinct_types_scripts_and_color)
{
    M_Begin();
    for (int32_t type = ITEM_POWER; type <= ITEM_BOSS_BIG_POWER; type++) {
        if (type == ITEM_CANCEL) {
            continue;
        }
        const int32_t slot = M_GetLiveCount();
        const VEC3 pos = { type % 2 == 0 ? -300.0f : 300.0f, 200, 3 };
        ItemPool_Spawn(pos, (ITEM_TYPE)type, 0x12345678, -MATH_HALF_PI, 2.0f);
        const ITEM *const item = &g_ItemPool->items[slot];
        const int32_t visible = type == ITEM_BOSS_POWER //
            ? ITEM_POWER
            : type == ITEM_BOSS_BIG_POWER //
                ? ITEM_BIG_POWER
                : type;
        CHECK_EQ_INT(item->state, ITEM_FALLING);
        CHECK_EQ_INT(item->type, type);
        CHECK_EQ_INT(item->sprite_type, visible);
        CHECK_EQ_INT(item->vm.script_index, 0x60 + visible);
        CHECK_EQ_INT(item->vm.file, ECL_ANM_SLOT_BULLET);
        CHECK_EQ_INT(item->vm.color, 0x12345678);
        CHECK_EQ_INT(item->vm.font_width, 0);
        CHECK_EQ_INT(item->vm.font_height, 0);
        CHECK_EQ_INT(item->timer.current, 0);
        CHECK_EQ_INT(item->timer.previous, -1);
        CHECK_EQ_INT(item->pos.x, type % 2 == 0 ? -192 : 192);
        CHECK(item->pos.y == 200.0f && item->pos.z == 3.0f);
        CHECK(item->velocity.y == -2.0f && item->velocity.z == 0.0f);
    }
    CHECK_EQ_INT(M_GetLiveCount(), 10);
    M_End();
}

TEST(ordinary_exhaustion_preserves_all_existing_slots)
{
    M_Begin();
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ItemPool_Spawn((VEC3) { i, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    }
    ItemPool_Spawn((VEC3) { -150, 100, 0 }, ITEM_LIFE, 0x87654321, 0, 0);
    CHECK_EQ_INT(M_GetLiveCount(), ITEM_COUNT);
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        CHECK_EQ_INT(g_ItemPool->items[i].type, ITEM_POINT);
        CHECK_EQ_INT(g_ItemPool->items[i].pos.x, i);
    }
    M_End();
}

TEST(full_power_replaces_all_four_power_spawn_kinds_but_keeps_full_power_item)
{
    M_Begin();
    M_SetPower(80);
    for (int32_t i = 0; i < 4; i++) {
        ItemPool_Spawn((VEC3) { 0, 200, 0 }, m_PowerTypes[i], 0xffffffff, 0, 0);
        CHECK_EQ_INT(g_ItemPool->items[i].type, ITEM_SMALL_POINT_VALUE);
        CHECK_EQ_INT(g_ItemPool->items[i].vm.script_index, 0x69);
    }
    ItemPool_Spawn((VEC3) { 0, 200, 0 }, ITEM_FULL_POWER, 0xffffffff, 0, 0);
    CHECK_EQ_INT(g_ItemPool->items[4].type, ITEM_FULL_POWER);
    M_End();
}

TEST(fragment_spawn_flashes_and_queues_bonus_sound_only_for_the_new_kind)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 12, 200, 0 }, ITEM_LIFE_FRAGMENT, 0xffffffff, 0, 0);
    M_CheckSound(0, SOUND_EFFECT_BONUS_2);
    Anm_UpdatePrimary();
    ANM_VM *flash = Anm_GetLayer(22);
    while (flash != nullptr && flash->script_index != 0x73) {
        flash = flash->next_in_layer;
    }
    CHECK(flash != nullptr);
    if (flash == nullptr) {
        M_End();
        return;
    }
    CHECK_EQ_INT(flash->script_index, 0x73);
    CHECK_EQ_INT(flash->layer, 22);
    CHECK(flash->pos_offset.x == 236.0f && flash->pos_offset.y == 216.0f);
    M_SetBounds((VEC3) { 12, 200, 0 });
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FREE);
    Sound_Reset();
    ItemPool_Spawn((VEC3) { 50, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    M_CheckSound(0, -1);
    M_End();
}

TEST(cancel_ring_delays_change_at_every_threshold_and_wrap_without_overwriting)
{
    M_Begin();
    for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
        ItemPool_Spawn(
            (VEC3) { 300, (float)i, 2 }, ITEM_CANCEL, 0, -MATH_HALF_PI, 3);
        const int32_t count = i + 1;
        const int32_t expected = count >= 1024 //
            ? i % 32 + 16
            : count >= 512 //
                ? i % 16 + 8
                : count >= 256 //
                    ? i % 8 + 4
                    : i % 4;
        const ITEM *const item = &g_ItemPool->cancel_items[i];
        CHECK_EQ_INT(item->delay, expected);
        CHECK_EQ_INT(item->state, ITEM_WAITING);
        CHECK_EQ_INT(item->pos.x, 300);
        CHECK_EQ_INT(item->pos.y, i);
        CHECK_EQ_INT(item->timer.current, 0);
        CHECK_EQ_INT(item->timer.previous, -1);
    }
    CHECK_EQ_INT(g_ItemPool->next_cancel, 0);
    ItemPool_Spawn((VEC3) { 0, -100, 0 }, ITEM_CANCEL, 0, 0, 0);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    CHECK_EQ_INT(g_ItemPool->cancel_count, ITEM_CANCEL_COUNT + 1);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].pos.x, 300);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].pos.y, 0);
    M_End();
}

TEST(cancel_activation_does_not_move_or_advance_timers_until_the_next_calc)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 0, 200, 0 }, ITEM_CANCEL, 0, -MATH_HALF_PI, 3);
    const ITEM *const item = &g_ItemPool->cancel_items[0];
    M_Run(1);
    CHECK_EQ_INT(item->state, ITEM_LAUNCHED);
    CHECK_EQ_INT(item->timer.current, 0);
    CHECK_EQ_INT(item->vm.time.current, 1);
    CHECK_EQ_INT(g_ItemPool->active_count, 0);
    CHECK_EQ_INT(g_ItemPool->cancel_count, 0);
    CHECK(item->pos.y == 200.0f);
    M_Run(1);
    CHECK(item->pos.y == 197.0f);
    CHECK_EQ_INT(item->timer.current, 1);
    CHECK_EQ_INT(g_ItemPool->active_count, 1);
    M_End();
}

TEST(cancel_delay_counts_below_zero_without_advancing_item_timers)
{
    M_Begin();
    for (int32_t i = 0; i < 4; i++) {
        ItemPool_Spawn((VEC3) { 50, 200, 0 }, ITEM_CANCEL, 0, -MATH_HALF_PI, 3);
    }
    M_Run(3);
    CHECK_EQ_INT(g_ItemPool->cancel_items[3].state, ITEM_WAITING);
    CHECK_EQ_INT(g_ItemPool->cancel_items[3].delay, 0);
    CHECK_EQ_INT(g_ItemPool->cancel_items[3].timer.current, 0);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->cancel_items[3].state, ITEM_LAUNCHED);
    CHECK_EQ_INT(g_ItemPool->cancel_items[3].timer.current, 0);
    CHECK(g_ItemPool->cancel_items[3].pos.y == 200.0f);
    M_End();
}

TEST(waiting_draw_binds_the_bullet_sprite_without_activating_or_showing_the_vm)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_CANCEL, 0, 0, 0);
    const ITEM *const item = &g_ItemPool->cancel_items[0];
    CHECK_EQ_INT(item->state, ITEM_WAITING);
    CHECK(!item->vm.visible);
    M_Draw();
    CHECK_EQ_INT(item->vm.file, ECL_ANM_SLOT_BULLET);
    CHECK_EQ_INT(item->vm.sprite, M_SPRITE_NORMAL + ITEM_CANCEL);
    CHECK_EQ_INT(item->state, ITEM_WAITING);
    CHECK(!item->vm.visible);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_End();
}

TEST(reset_frees_the_items_but_keeps_the_cancel_slot)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 0, 200, 0 }, ITEM_POWER, 0, 0, 0);
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_CANCEL, 0, 0, 0);
    M_Run(2);
    CHECK(g_ItemPool->items[0].vm.visible);
    CHECK(g_ItemPool->cancel_items[0].vm.visible);
    ItemPool_Reset();
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FREE);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].state, ITEM_FREE);
    CHECK(!g_ItemPool->items[0].vm.visible);
    CHECK(!g_ItemPool->cancel_items[0].vm.visible);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_End();
}

TEST(falling_motion_uses_raw_game_speed_and_timer_uses_near_one_snapping)
{
    M_Begin();
    m_Mode = PLAYER_MODE_DYING;
    for (int32_t i = 0; i < 6; i++) {
        CHECK(Result_Log(
            ItemPool_Register(&m_Movement, &m_Player), LOG_LEVEL_ERROR));
        ItemPool_SetEnabled(true);
        GameTime_SlowDown(m_GameSpeeds[i]);
        ItemPool_Spawn(
            (VEC3) { 20, 200, 3 }, ITEM_POINT, 0xffffffff, -MATH_HALF_PI, 2);
        M_Run(1);
        const ITEM *const item = &g_ItemPool->items[0];
        M_CheckFloat(item->pos.y, 200.0f - 2.0f * m_GameSpeeds[i]);
        M_CheckFloat(item->velocity.y, -2.0f + m_GameSpeeds[i] * 0.03f);
        const float timer = m_GameSpeeds[i] > 0.99f && m_GameSpeeds[i] < 1.01f
            ? 1.0f
            : m_GameSpeeds[i];
        M_CheckFloat(item->timer.elapsed, timer);
        CHECK_EQ_INT(g_ItemPool->active_count, 1);
    }
    M_End();
}

TEST(falling_gravity_stops_horizontal_velocity_and_caps_downward_speed)
{
    M_Begin();
    m_Mode = PLAYER_MODE_DYING;
    ItemPool_Spawn((VEC3) { 0, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 3);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].pos.x, 3);
    CHECK(g_ItemPool->items[0].velocity.x == 0.0f);
    M_Run(80);
    CHECK(g_ItemPool->items[0].velocity.y == 2.0f);
    CHECK(g_ItemPool->items[0].pos.x == 3.0f);
    M_End();
}

TEST(
    only_expired_launched_items_lower_rank_and_expiration_skips_animation_and_timer)
{
    M_Begin();
    m_Mode = PLAYER_MODE_DYING;
    ItemPool_Spawn((VEC3) { 20, 480, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    ItemPool_Spawn((VEC3) { 20, 480, 0 }, ITEM_CANCEL, 0, -MATH_HALF_PI, 1);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FREE);
    CHECK_EQ_INT(g_ItemPool->items[0].timer.current, 0);
    CHECK_EQ_INT(g_Session->rank, 0);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].state, ITEM_FREE);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].timer.current, 0);
    CHECK_EQ_INT(g_Session->rank, -4);
    CHECK_EQ_INT(g_ItemPool->active_count, 0);
    M_End();
}

TEST(
    launched_items_move_twice_on_the_turning_calc_then_seek_even_without_pickup)
{
    M_Begin();
    m_Mode = PLAYER_MODE_DYING;
    ItemPool_Spawn((VEC3) { 0, 200, 0 }, ITEM_CANCEL, 0, -MATH_HALF_PI, 0.01f);
    M_Run(2);
    const ITEM *const item = &g_ItemPool->cancel_items[0];
    CHECK_EQ_INT(item->state, ITEM_SEEKING);
    CHECK(item->pos.y > 205.9f && item->pos.y < 206.0f);
    M_CheckFloat(item->speed, (float)(6.0f + (double)0.2f));
    CHECK_EQ_INT(item->timer.current, 1);
    CHECK_EQ_INT(g_ItemPool->active_count, 1);
    M_End();
}

TEST(seeking_speed_advances_during_zero_speed_and_same_position_aims_down)
{
    M_Begin();
    m_Mode = PLAYER_MODE_DYING;
    ItemPool_Spawn(m_Movement.pos, ITEM_POINT, 0xffffffff, 0, 0);
    ItemPool_Attract();
    GameTime_SlowDown(0);
    M_Run(1);
    const ITEM *const item = &g_ItemPool->items[0];
    CHECK_EQ_INT(item->state, ITEM_SEEKING);
    CHECK(item->pos.y == m_Movement.pos.y);
    M_CheckFloat(item->velocity.y, 6.0f);
    M_CheckFloat(item->speed, (float)(6.0f + (double)0.2f));
    CHECK_EQ_INT(item->timer.current, 0);
    M_End();
}

TEST(attraction_starts_on_box_edges_and_uses_recorded_focus_input)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 20, 400, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    const BUTTONS_SAMPLE sample = { .focus = 1 };
    Buttons_Latch(&sample);
    Buttons_Update();
    Buttons_ClearPlay();
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FALLING);
    Buttons_Play(BUTTONS_MASK_focus, 0, 0);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_ATTRACTED);
    M_CheckFloat(g_ItemPool->items[0].speed, 2.0f);
    ItemPool_Spawn((VEC3) { 16, 400, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    Buttons_ClearPlay();
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[1].state, ITEM_ATTRACTED);
    M_End();
}

TEST(collect_box_is_inclusive_and_collection_skips_the_vm_and_item_timer)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 4, 404, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    M_Run(1);
    const ITEM *const item = &g_ItemPool->items[0];
    CHECK_EQ_INT(item->state, ITEM_FREE);
    CHECK_EQ_INT(item->timer.current, 0);
    CHECK_EQ_INT(item->vm.time.current, 1);
    CHECK_EQ_INT(g_ItemPool->active_count, 0);
    M_CheckLastPopup(10, 0xffffffff);
    M_CheckSound(0, SOUND_EFFECT_ITEM);
    M_End();
}

TEST(
    automatic_collection_waits_forty_frames_below_the_line_and_for_a_full_gauge)
{
    M_Begin();
    SESSION state = *g_Session;
    state.gauge.value = 10000;
    M_Restore(&state);
    ItemPool_Spawn(
        (VEC3) { 80, 200, 0 }, ITEM_POINT, 0xffffffff, -MATH_HALF_PI, 1);
    M_Run(40);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FALLING);
    CHECK_EQ_INT(g_ItemPool->items[0].timer.current, 40);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_SEEKING);
    M_End();
}

TEST(above_collection_line_seeks_immediately_but_dying_or_hit_player_blocks_it)
{
    M_Begin();
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 0, 100 * 128 });
    M_SetBounds(m_Movement.pos);
    ItemPool_Spawn((VEC3) { 80, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    m_Mode = PLAYER_MODE_DYING;
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FALLING);
    m_Mode = PLAYER_MODE_HIT;
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FALLING);
    m_Mode = PLAYER_MODE_ALIVE;
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_SEEKING);
    M_End();
}

TEST(dialogue_overrides_every_automatic_attraction_block)
{
    M_Begin();
    m_Mode = PLAYER_MODE_HIT;
    CHECK(Result_Log(Gui_StartMsg(0), LOG_LEVEL_ERROR));
    CHECK(Gui_IsMsgRunning());
    ItemPool_Spawn((VEC3) { 80, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    M_Run(1);
    const ITEM *const item = &g_ItemPool->items[0];
    CHECK_EQ_INT(item->state, ITEM_FALLING);
    CHECK(item->pos.x < 80.0f);
    CHECK(item->pos.y > 200.0f);
    CHECK(item->velocity.x == 0.0f && item->velocity.y == 0.0f);
    M_CheckFloat(item->speed, (float)(6.0f + (double)0.2f));
    M_End();
}

TEST(a_hit_drops_flying_items_but_the_player_can_still_collect)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 40, 400, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    ItemPool_Attract();
    m_Mode = PLAYER_MODE_HIT;
    M_Run(1);
    const ITEM *const item = &g_ItemPool->items[0];
    CHECK_EQ_INT(item->state, ITEM_FALLING);
    CHECK(item->velocity.x == 0.0f && item->velocity.y == 0.0f);
    M_Collect(ITEM_LIFE);
    CHECK_EQ_INT(g_ItemPool->items[1].state, ITEM_FREE);
    CHECK_EQ_INT(g_Session->player.lives, 3);
    M_End();
}

TEST(suika_attraction_changes_only_falling_items_and_reads_the_live_speed)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 40, 400, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    ItemPool_Spawn((VEC3) { 80, 200, 0 }, ITEM_CANCEL, 0, -MATH_HALF_PI, 3);
    m_Player.attraction_speed = 9.0f;
    ItemPool_Attract();
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_SEEKING);
    CHECK_EQ_INT(g_ItemPool->items[0].speed, 9);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].state, ITEM_WAITING);
    M_Run(1);
    ItemPool_Attract();
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].state, ITEM_LAUNCHED);
    M_CheckFloat(g_ItemPool->items[0].speed, (float)(9.0f + (double)0.2f));
    M_End();
}

TEST(small_power_without_a_level_change_only_plays_the_pickup_sound)
{
    M_Begin();
    M_Collect(ITEM_POWER);
    CHECK_EQ_INT(g_Session->player.power, 1);
    CHECK_EQ_INT(g_Session->rank, 0);
    CHECK_EQ_INT(g_PopupPool->next, 0);
    CHECK_EQ_INT(m_Movement.option_count, 0);
    M_CheckSound(0, SOUND_EFFECT_ITEM);
    M_CheckSound(1, -1);
    M_End();
}

TEST(small_and_boss_power_level_changes_refresh_options_and_show_a_dash)
{
    M_Begin();
    M_SetPower(19);
    M_Collect(ITEM_POWER);
    CHECK_EQ_INT(g_Session->player.power, 20);
    CHECK_EQ_INT(g_Session->rank, 12);
    CHECK_EQ_INT(m_Movement.option_count, 1);
    CHECK(m_Movement.options[0].vm != 0);
    M_CheckLastPopup(-1, 0xffffff40);
    M_CheckSound(0, SOUND_EFFECT_POWER_UP);
    M_CheckSound(1, SOUND_EFFECT_ITEM);
    Sound_Reset();
    M_SetPower(39);
    M_Collect(ITEM_BOSS_POWER);
    CHECK_EQ_INT(g_Session->player.power, 40);
    CHECK_EQ_INT(m_Movement.option_count, 2);
    CHECK_EQ_INT(g_Session->rank, 24);
    M_CheckLastPopup(-1, 0xffffff40);
    M_CheckSound(0, SOUND_EFFECT_POWER_UP);
    M_CheckSound(1, SOUND_EFFECT_ITEM);
    M_End();
}

TEST(big_and_boss_big_power_award_one_unit_and_twenty_four_rank)
{
    M_Begin();
    M_Collect(ITEM_BIG_POWER);
    CHECK_EQ_INT(g_Session->player.power, 20);
    CHECK_EQ_INT(g_Session->rank, 24);
    M_CheckLastPopup(-1, 0xffffff40);
    M_CheckSound(0, SOUND_EFFECT_POWER_UP);
    M_CheckSound(1, SOUND_EFFECT_ITEM);
    Sound_Reset();
    M_Collect(ITEM_BOSS_BIG_POWER);
    CHECK_EQ_INT(g_Session->player.power, 40);
    CHECK_EQ_INT(g_Session->rank, 48);
    CHECK_EQ_INT(m_Movement.option_count, 2);
    M_CheckLastPopup(-1, 0xffffff40);
    M_End();
}

TEST(power_capping_shows_the_full_power_banner_even_without_a_level_change)
{
    M_Begin();
    CHECK(Result_Log(Session_SetPowerLimits(10, 20), LOG_LEVEL_ERROR));
    M_Collect(ITEM_BIG_POWER);
    CHECK_EQ_INT(g_Session->player.power, 10);
    CHECK_EQ_INT(g_Session->rank, 0);
    CHECK(g_Gui->status != 0);
    CHECK_EQ_INT(Anm_Find(g_Gui->status)->script_index, 0x26);
    M_CheckLastPopup(5, 0xffff4040);
    M_CheckSound(0, SOUND_EFFECT_ITEM);
    M_CheckSound(1, -1);
    M_End();
}

TEST(exact_maximum_power_does_not_show_the_strict_overflow_banner)
{
    M_Begin();
    M_SetPower(60);
    M_Collect(ITEM_BIG_POWER);
    CHECK_EQ_INT(g_Session->player.power, 80);
    CHECK_EQ_INT(g_Gui->status, 0);
    CHECK_EQ_INT(m_Movement.option_count, 4);
    M_End();
}

TEST(full_power_item_caps_and_refreshes_once_but_does_nothing_when_already_full)
{
    M_Begin();
    M_SetPower(1);
    M_Collect(ITEM_FULL_POWER);
    CHECK_EQ_INT(g_Session->player.power, 80);
    CHECK_EQ_INT(g_Session->rank, 12);
    CHECK(g_Gui->status != 0);
    CHECK_EQ_INT(Anm_Find(g_Gui->status)->script_index, 0x26);
    M_CheckLastPopup(-1, 0xffffff40);
    Sound_Reset();
    const int32_t popup_count = g_PopupPool->next;
    M_Collect(ITEM_FULL_POWER);
    CHECK_EQ_INT(g_Session->player.power, 80);
    CHECK_EQ_INT(g_Session->rank, 12);
    CHECK_EQ_INT(g_PopupPool->next, popup_count);
    M_CheckSound(0, SOUND_EFFECT_ITEM);
    M_CheckSound(1, -1);
    M_End();
}

TEST(
    full_power_conversion_reuses_earlier_free_slots_after_the_entire_pickup_loop)
{
    M_Begin();
    ItemPool_Spawn(m_Movement.pos, ITEM_FULL_POWER, 0xffffffff, 0, 0);
    for (int32_t i = 0; i < 4; i++) {
        ItemPool_Spawn(
            (VEC3) { (float)(i * 20), 200, 0 }, m_PowerTypes[i], 0xffffffff, 0,
            0);
    }
    M_Run(1);
    CHECK_EQ_INT(g_Session->player.power, 80);
    CHECK_EQ_INT(M_GetLiveCount(), 4);
    CHECK_EQ_INT(g_ItemPool->active_count, 4);
    for (int32_t i = 0; i < 4; i++) {
        const ITEM *const item = &g_ItemPool->items[i];
        CHECK_EQ_INT(item->type, ITEM_SMALL_POINT_VALUE);
        CHECK_EQ_INT(item->state, ITEM_FALLING);
        CHECK_EQ_INT(item->timer.current, 0);
        CHECK_EQ_INT(item->timer.previous, -1);
        CHECK_EQ_INT(item->pos.x, i * 20);
        M_CheckFloat(item->velocity.y, -2.2f);
        CHECK_EQ_INT(item->vm.script_index, 0x69);
    }
    CHECK_EQ_INT(g_ItemPool->items[4].state, ITEM_FREE);
    M_End();
}

TEST(
    power_items_later_in_the_same_calc_are_collected_before_deferred_conversion)
{
    M_Begin();
    ItemPool_Spawn(m_Movement.pos, ITEM_FULL_POWER, 0xffffffff, 0, 0);
    ItemPool_Spawn(m_Movement.pos, ITEM_POWER, 0xffffffff, 0, 0);
    ItemPool_Spawn(
        (VEC3) { 40, 200, 0 }, ITEM_BOSS_BIG_POWER, 0xffffffff, 0, 0);
    M_Run(1);
    CHECK_EQ_INT(M_GetLiveCount(), 1);
    CHECK_EQ_INT(g_ItemPool->items[0].type, ITEM_SMALL_POINT_VALUE);
    CHECK_EQ_INT(g_PopupPool->next, 1);
    CHECK_EQ_INT(g_Session->rank, 12);
    M_CheckSound(0, SOUND_EFFECT_POWER_UP);
    M_CheckSound(1, SOUND_EFFECT_ITEM);
    CHECK_EQ_INT(g_SoundEvents->pan_counts[1], 2);
    M_End();
}

TEST(point_items_use_gauge_percent_graze_hundreds_and_rounded_point_value)
{
    M_Begin();
    SESSION state = *g_Session;
    state.gauge.value = 5000;
    state.graze = 250;
    state.point.value = 50999;
    M_Restore(&state);
    M_Collect(ITEM_POINT);
    M_CheckLastPopup(260, 0xffffffff);
    CHECK_EQ_INT(g_Session->score.value, 26);
    CHECK_EQ_INT(g_Session->rank, 0);
    M_End();
}

TEST(full_gauge_point_items_cap_graze_bonus_and_use_the_yellow_popup)
{
    M_Begin();
    SESSION state = *g_Session;
    state.gauge.value = 13000;
    state.graze = 99999999;
    state.point.value = 50999;
    M_Restore(&state);
    M_Collect(ITEM_POINT);
    M_CheckLastPopup(4990, 0xffffff00);
    CHECK_EQ_INT(g_Session->score.value, 499);
    M_End();
}

TEST(point_minimum_applies_only_below_full_gauge_and_preserves_signed_values)
{
    M_Begin();
    SESSION state = *g_Session;
    state.gauge.value = -100;
    state.point.value = 1000;
    M_Restore(&state);
    M_Collect(ITEM_POINT);
    CHECK_EQ_INT(g_Session->score.value, 1);
    M_CheckLastPopup(10, 0xffffffff);
    state = *g_Session;
    state.gauge.value = 10000;
    state.point.value = -1000;
    state.score.value = 0;
    M_Restore(&state);
    M_Collect(ITEM_POINT);
    CHECK_EQ_INT(g_Session->score.value, -1);
    M_CheckLastPopup(-1, 0xffffff00);
    M_End();
}

TEST(point_value_items_and_small_value_items_raise_only_the_point_value_counter)
{
    M_Begin();
    SESSION state = *g_Session;
    state.point.value = 10000;
    state.point.maximum = 100000;
    M_Restore(&state);
    M_Collect(ITEM_POINT_VALUE);
    CHECK_EQ_INT(g_Session->point.value, 20000);
    CHECK_EQ_INT(g_Session->score.value, 0);
    M_CheckLastPopup(100, 0xff00ff00);
    M_Collect(ITEM_SMALL_POINT_VALUE);
    CHECK_EQ_INT(g_Session->point.value, 21000);
    CHECK_EQ_INT(g_Session->score.value, 0);
    M_CheckLastPopup(10, 0xff00ff00);
    M_End();
}

TEST(point_value_rewards_cover_every_difficulty_and_the_unknown_fallback)
{
    M_Begin();
    for (int32_t difficulty = DIFFICULTY_EASY; difficulty <= DIFFICULTY_COUNT;
         difficulty++) {
        SESSION state = *g_Session;
        state.run.difficulty = difficulty;
        state.point.value = 0;
        state.point.maximum = 100000;
        M_Restore(&state);
        M_Collect(ITEM_POINT_VALUE);
        const int32_t expected = difficulty == DIFFICULTY_COUNT ? 5000 : 10000;
        CHECK_EQ_INT(g_Session->point.value, expected);
        M_CheckLastPopup(expected / 100, 0xff00ff00);
    }
    M_End();
}

TEST(point_value_counter_caps_and_cancel_pickup_also_awards_one_score_unit)
{
    M_Begin();
    SESSION state = *g_Session;
    state.point.value = 99995;
    state.point.maximum = 100000;
    M_Restore(&state);
    m_CollectMin.y -= 4.0f;
    m_CollectMax.y += 4.0f;
    ItemPool_Spawn(m_Movement.pos, ITEM_CANCEL, 0, 0, 0);
    M_Run(2);
    CHECK_EQ_INT(g_ItemPool->cancel_items[0].state, ITEM_FREE);
    CHECK_EQ_INT(g_Session->point.value, 100000);
    CHECK_EQ_INT(g_Session->score.value, 1);
    CHECK_EQ_INT(g_PopupPool->next, 0);
    M_CheckSound(0, SOUND_EFFECT_ITEM);
    M_End();
}

TEST(life_and_fragment_pickups_refresh_the_real_hud_and_award_extends)
{
    M_Begin();
    M_Collect(ITEM_LIFE);
    CHECK_EQ_INT(g_Session->player.lives, 3);
    CHECK_EQ_INT(g_Session->rank, 256);
    M_CheckSound(0, SOUND_EFFECT_EXTEND);
    M_CheckSound(1, SOUND_EFFECT_ITEM);
    CHECK_EQ_INT(Anm_Find(g_Gui->status)->script_index, 0x28);
    SESSION state = *g_Session;
    state.player.fragments = 4;
    M_Restore(&state);
    Sound_Reset();
    M_Collect(ITEM_LIFE_FRAGMENT);
    CHECK_EQ_INT(g_Session->player.lives, 4);
    CHECK_EQ_INT(g_Session->player.fragments, 0);
    CHECK_EQ_INT(g_Session->rank, 512);
    M_CheckSound(0, SOUND_EFFECT_BONUS_2);
    M_CheckSound(1, SOUND_EFFECT_EXTEND);
    M_CheckSound(2, SOUND_EFFECT_ITEM);
    M_End();
}

TEST(full_life_stock_discards_fragments_and_no_extend_sound_is_queued)
{
    M_Begin();
    SESSION state = *g_Session;
    state.player.lives = 9;
    state.player.fragments = 4;
    state.rank = 1000;
    M_Restore(&state);
    M_Collect(ITEM_LIFE_FRAGMENT);
    CHECK_EQ_INT(g_Session->player.lives, 9);
    CHECK_EQ_INT(g_Session->player.fragments, 0);
    CHECK_EQ_INT(g_Session->rank, 1024);
    M_CheckSound(0, SOUND_EFFECT_BONUS_2);
    M_CheckSound(1, SOUND_EFFECT_ITEM);
    M_CheckSound(2, -1);
    Sound_Reset();
    M_Collect(ITEM_LIFE);
    CHECK_EQ_INT(g_Session->player.lives, 9);
    M_CheckSound(0, SOUND_EFFECT_ITEM);
    M_CheckSound(1, -1);
    M_End();
}

TEST(death_fan_directions_round_each_step_to_float)
{
    M_Begin();
    CHECK(
        Result_Log(ItemPool_Register(&m_Movement, &m_Player), LOG_LEVEL_ERROR));
    ItemPool_SetEnabled(true);
    ItemPool_DropDeathItems((VEC3) { 10, 400, 0 }, 0);
    const float angle = X87_Atan2(-224.0f, -10.0f);
    const float step = 2 * MATH_PI / 28.0f + angle - MATH_PI_RATIO(1, 8);
    const double eighth = MATH_PI_RATIO(1, 8);
    const float once = (float)(2 * (double)MATH_PI / 28.0 + angle - eighth);
    CHECK(step != once);
    float x;
    float y;
    X87_SinCosScale(step, 3.0f, &x, &y);
    M_CheckFloat(g_ItemPool->items[2].velocity.x, x);
    M_CheckFloat(g_ItemPool->items[2].velocity.y, y);
    M_End();
}

TEST(
    death_fan_keeps_all_seven_power_thresholds_and_the_last_life_full_power_item)
{
    M_Begin();
    for (int32_t row = 0; row < 8; row++) {
        CHECK(Result_Log(
            ItemPool_Register(&m_Movement, &m_Player), LOG_LEVEL_ERROR));
        ItemPool_SetEnabled(true);
        SESSION state = *g_Session;
        state.player.lives = row == 7 ? 0 : row == 6 ? 2 : 3;
        state.player.power = 0;
        M_Restore(&state);
        const int32_t power = row < 6 ? (row + 2) * 20 : 0;
        ItemPool_DropDeathItems((VEC3) { 0, 400, 0 }, power);
        CHECK_EQ_INT(M_GetLiveCount(), 7);
        for (int32_t i = 0; i < 7; i++) {
            const ITEM *const item = &g_ItemPool->items[i];
            CHECK_EQ_INT(item->type, m_DeathTypes[row][i]);
            CHECK_EQ_INT(item->vm.color, 0xffffff);
            CHECK(item->velocity.y < -2.7f);
            CHECK(item->pos.x == 0.0f && item->pos.y == 400.0f);
        }
        CHECK(g_ItemPool->items[0].velocity.x < 0.0f);
        CHECK(g_ItemPool->items[6].velocity.x > 0.0f);
        CHECK_EQ_INT(g_Session->player.power, 0);
        CHECK_EQ_INT(g_Session->player.lives, state.player.lives);
    }
    M_End();
}

TEST(
    above_screen_items_keep_the_wrapped_negative_alpha_and_return_to_normal_sprites)
{
    M_Begin();
    m_Mode = PLAYER_MODE_DYING;
    ItemPool_Spawn(
        (VEC3) { 20, -24, 0 }, ITEM_POINT, 0xff776655, MATH_HALF_PI, 64);
    M_Draw();
    const ITEM *const item = &g_ItemPool->items[0];
    CHECK_EQ_INT(item->vm.sprite, M_SPRITE_ARROW + ITEM_POINT);
    CHECK_EQ_INT(item->vm.color, 0x81776655);
    CHECK(item->vm.pos.x == 244.0f && item->vm.pos.y == 24.0f);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    const uint64_t identity = GfxRecorder_QuadId(0);
    M_Draw();
    CHECK_EQ_INT(item->vm.color, 0x81776655);
    CHECK_EQ_INT(GfxRecorder_QuadId(0), identity);
    M_Run(1);
    M_Draw();
    CHECK_EQ_INT(item->vm.sprite, M_SPRITE_NORMAL + ITEM_POINT);
    CHECK_EQ_INT(item->vm.color, 0xff776655);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_End();
}

static CHAIN_STATUS M_Observe(void *const arg)
{
    m_Schedule[m_ScheduleCount++] = g_ItemPool->items[0].timer.current;
    return CHAIN_CONTINUE;
}

TEST(callbacks_start_disabled_and_calc_priority_is_twenty_one)
{
    M_Begin();
    CHECK(
        Result_Log(ItemPool_Register(&m_Movement, &m_Player), LOG_LEVEL_ERROR));
    m_Mode = PLAYER_MODE_DYING;
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].timer.current, 0);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    Chain_InitElem(&m_Before, M_Observe, nullptr);
    CHECK(Result_Log(Chain_AddCalc(&m_Before, 20), LOG_LEVEL_ERROR));
    Chain_InitElem(&m_After, M_Observe, nullptr);
    CHECK(Result_Log(Chain_AddCalc(&m_After, 22), LOG_LEVEL_ERROR));
    ItemPool_SetEnabled(true);
    M_Run(1);
    CHECK_EQ_INT(m_ScheduleCount, 2);
    CHECK_EQ_INT(m_Schedule[0], 0);
    CHECK_EQ_INT(m_Schedule[1], 1);
    Chain_Remove(&m_Before);
    Chain_Remove(&m_After);
    M_End();
}

TEST(
    game_freeze_keeps_drawing_hidden_items_stop_both_and_chain_pause_keeps_draws)
{
    M_Begin();
    m_Mode = PLAYER_MODE_DYING;
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    ItemPool_SetGameState(true, false);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].timer.current, 0);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    ItemPool_SetGameState(false, true);
    M_Run(1);
    M_Draw();
    CHECK_EQ_INT(g_ItemPool->items[0].timer.current, 0);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    ItemPool_SetGameState(false, false);
    Chain_SetPaused(true);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].timer.current, 0);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    Chain_SetPaused(false);
    M_Run(1);
    CHECK_EQ_INT(g_ItemPool->items[0].timer.current, 1);
    M_End();
}

TEST(removal_and_chain_shutdown_clear_callbacks_and_keep_borrowed_owners)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    ItemPool_Remove();
    CHECK_EQ_INT(M_GetLiveCount(), 0);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 0);
    CHECK(Anm_GetFile(ECL_ANM_SLOT_BULLET) != nullptr);
    CHECK(m_Movement.shot_type == &m_Shot);
    M_Run(1);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    ItemPool_Remove();
    CHECK(
        Result_Log(ItemPool_Register(&m_Movement, &m_Player), LOG_LEVEL_ERROR));
    ItemPool_SetEnabled(true);
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    Chain_Shutdown();
    CHECK_EQ_INT(M_GetLiveCount(), 0);
    CHECK(Anm_GetFile(ECL_ANM_SLOT_BULLET) != nullptr);
    ItemPool_Remove();
    M_End();
}

TEST(
    failed_registration_removes_the_previous_pool_and_rejects_missing_owners_bounds_or_mode)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    CHECK(!Result_Ignore(ItemPool_Register(nullptr, &m_Player)));
    CHECK_EQ_INT(M_GetLiveCount(), 0);
    CHECK(!Result_Ignore(ItemPool_Register(&m_Movement, nullptr)));
    ITEM_PLAYER invalid = m_Player;
    invalid.focused_max = nullptr;
    CHECK(!Result_Ignore(ItemPool_Register(&m_Movement, &invalid)));
    invalid = m_Player;
    invalid.mode = nullptr;
    CHECK(!Result_Ignore(ItemPool_Register(&m_Movement, &invalid)));
    Anm_Free(ECL_ANM_SLOT_BULLET);
    CHECK(!Result_Ignore(ItemPool_Register(&m_Movement, &m_Player)));
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_End();
}

TEST(point_reward_multiplication_wraps_before_signed_division)
{
    M_Begin();
    SESSION state = *g_Session;
    state.gauge.value = 10000;
    state.graze = 89900;
    state.point.value = INT32_MAX;
    M_Restore(&state);
    M_Collect(ITEM_POINT);
    CHECK_EQ_INT(g_Session->score.value, -21481);
    M_CheckLastPopup(-1, 0xffffff00);
    state = *g_Session;
    state.score.value = 0;
    state.gauge.value = 9999;
    state.graze = INT32_MIN;
    M_Restore(&state);
    M_Collect(ITEM_POINT);
    CHECK_EQ_INT(g_Session->score.value, 1492070);
    M_CheckLastPopup(14920700, 0xffffffff);
    M_End();
}

TEST(normal_drawing_preserves_color_when_the_script_bound_the_comparison_sprite)
{
    M_Begin();
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "alternate.anm"), LOG_LEVEL_ERROR));
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_POINT, 0x11776655, 0, 0);
    CHECK_EQ_INT(
        g_ItemPool->items[0].vm.sprite, M_SPRITE_NORMAL + ITEM_POINT + 1);
    M_Draw();
    CHECK_EQ_INT(
        g_ItemPool->items[0].vm.sprite, M_SPRITE_NORMAL + ITEM_POINT + 1);
    CHECK_EQ_INT(g_ItemPool->items[0].vm.color, 0x11776655);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.alpha, 0x11);
    M_End();
}

TEST(registration_rejects_missing_flash_script_or_last_arrow_sprite)
{
    M_Begin();
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "missing-script.anm"), LOG_LEVEL_ERROR));
    CHECK(!Result_Ignore(ItemPool_Register(&m_Movement, &m_Player)));
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "missing-sprite.anm"), LOG_LEVEL_ERROR));
    CHECK(!Result_Ignore(ItemPool_Register(&m_Movement, &m_Player)));
    CHECK_EQ_INT(M_GetLiveCount(), 0);
    M_End();
}

TEST(re_registration_clears_the_ring_and_returns_both_callbacks_to_disabled)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_CANCEL, 0, 0, 0);
    CHECK(
        Result_Log(ItemPool_Register(&m_Movement, &m_Player), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_GetLiveCount(), 0);
    CHECK_EQ_INT(g_ItemPool->next_cancel, 0);
    CHECK_EQ_INT(g_ItemPool->cancel_count, 0);
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    M_Run(1);
    M_Draw();
    CHECK_EQ_INT(g_ItemPool->items[0].timer.current, 0);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    M_End();
}

static CHAIN_STATUS M_ObserveDraw(void *const arg)
{
    Gfx_Flush();
    m_Schedule[m_ScheduleCount++] = GfxRecorder_QuadCount();
    return CHAIN_CONTINUE;
}

TEST(item_draw_priority_is_twenty_five)
{
    M_Begin();
    ItemPool_Spawn((VEC3) { 20, 200, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    Chain_InitElem(&m_Before, M_ObserveDraw, nullptr);
    CHECK(Result_Log(Chain_AddDraw(&m_Before, 24), LOG_LEVEL_ERROR));
    Chain_InitElem(&m_After, M_ObserveDraw, nullptr);
    CHECK(Result_Log(Chain_AddDraw(&m_After, 26), LOG_LEVEL_ERROR));
    M_Draw();
    CHECK_EQ_INT(m_ScheduleCount, 2);
    CHECK_EQ_INT(m_Schedule[0], 0);
    CHECK_EQ_INT(m_Schedule[1], 1);
    Chain_Remove(&m_Before);
    Chain_Remove(&m_After);
    M_End();
}

static bool M_WasDrawn(const ANM_VM *const vm)
{
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        if ((GfxRecorder_QuadId(i) >> 32) == vm->presentation_generation) {
            return true;
        }
    }
    return false;
}

static void M_RunRetail(const int32_t selection)
{
    READER probe;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&probe), LOG_LEVEL_ERROR));
    Reader_Close(&probe);
    m_Directory = nullptr;
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    M_Init();
    Session_SetCharacter(selection / 3);
    Session_SetPartner(selection % 3);
    CHECK(Result_Log(Anm_Load(0, "text.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(PLAYER_ANM_SLOT, selection < 3 ? "pl00.anm" : "pl01.anm"),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "bullet.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Player_LoadShotType(m_ShotFiles[selection], &m_Shot), LOG_LEVEL_ERROR));
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(Result_Log(
        Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Session_StartGame(0, 0), LOG_LEVEL_ERROR));
    M_InitPlayerView();
    CHECK(Result_Log(Gui_Register(&m_Movement.pos), LOG_LEVEL_ERROR));
    Gui_StartStage(true, false, 1);
    Gui_SetEnabled(false);
    CHECK(Result_Log(PopupPool_Register(&m_Movement.pos), LOG_LEVEL_ERROR));
    CHECK(
        Result_Log(ItemPool_Register(&m_Movement, &m_Player), LOG_LEVEL_ERROR));
    ItemPool_SetEnabled(true);
    ItemPool_Spawn(
        (VEC3) { 50, 200, 0 }, ITEM_POINT, 0xffffffff, -MATH_HALF_PI, 1.0f);
    bool drew_falling = false;
    bool drew_seeking = false;
    for (int32_t frame = 0; frame < 24; frame++) {
        if (frame == 8) {
            ItemPool_Attract();
        }
        M_Run(1);
        Anm_UpdatePrimary();
        M_Draw();
        if (frame < 8) {
            drew_falling |= M_WasDrawn(&g_ItemPool->items[0].vm);
        } else {
            drew_seeking |= M_WasDrawn(&g_ItemPool->items[0].vm);
        }
    }
    CHECK(drew_falling);
    CHECK(drew_seeking);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_SEEKING);
    const int32_t point_value = g_Session->point.value;
    M_Collect(ITEM_POINT_VALUE);
    CHECK_EQ_INT(g_Session->point.value, point_value + 10000);
    M_CheckLastPopup(100, 0xff00ff00);
    M_Run(1);
    M_Draw();
    const ANM_FILE *const ascii = Anm_GetFile(ASCII_SLOT);
    GFX_TEXTURE *const glyph = Anm_GetTexture(ascii->sprites[0xc4].texture);
    bool drew_popup = false;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        drew_popup |= GfxRecorder_Quad(i)->texture == glyph;
    }
    CHECK(drew_popup);
    printf(
        "  real item resource spot: selection=%d draws=24 pickup=1\n",
        selection);
    M_End();
}

TEST(retail_yukari_items_move_attract_collect_and_draw)
{
    M_RunRetail(0);
}

TEST(retail_suika_items_move_attract_collect_and_draw)
{
    M_RunRetail(1);
}

TEST(retail_aya_items_move_attract_collect_and_draw)
{
    M_RunRetail(2);
}

TEST(retail_alice_items_move_attract_collect_and_draw)
{
    M_RunRetail(3);
}

TEST(retail_patchouli_items_move_attract_collect_and_draw)
{
    M_RunRetail(4);
}

TEST(retail_nitori_items_move_attract_collect_and_draw)
{
    M_RunRetail(5);
}
