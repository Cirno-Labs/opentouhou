#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/bomb.h"
#include "th07/bullet_pool.h"
#include "th07/buttons.h"
#include "th07/data.h"
#include "th07/effect_pool.h"
#include "th07/enemy.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/item_pool.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/replay.h"
#include "th07/scene.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <SDL3/SDL.h>
#include <string.h>

// Runs the player and applies its result as the game manager does.
static CHAIN_STATUS M_CalcPlayer(void *const arg)
{
    const PLAYER_RESULT result = Player_UpdateState();
    if (result.out_of_lives) {
        Session_SetOutOfLives(true);
    }
    if (result.collect_items) {
        ItemPool_CollectAll();
    }
    if (result.drop_items) {
        ItemPool_DropDeathItems(result.drop_pos, result.last_life);
    }
    if (result.clear_bullets) {
        BulletPool_ClearAll();
    }
    Player_UpdateMove();
    return CHAIN_CONTINUE;
}

#define M_FAN_ANGLE 0.22439948f
#define M_START_X 192.0f
#define M_START_Y 384.0f
#define M_SHOOT 0x1
#define M_BOMB 0x2
#define M_FOCUS 0x4
#define M_UP 0x10
#define M_DOWN 0x20
#define M_LEFT 0x40
#define M_RIGHT 0x80
#define M_EFFECT_GRAZE ((EFFECT_TYPE)(EFFECT_PARTICLE + 4))

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static char *m_Directory;

// Starts each reserved effect turning, as the aura's script does.
static void M_StartReserved(EFFECT *const effect)
{
    effect->vm.rotation_speed.z = 0.5f;
}

// Writes a player ANM file numbered from 0x400: the turning scripts, the
// option scripts and a shot script, each showing a 16 by 16 sprite.
static void M_WriteAnm(const char *const name)
{
    static const int32_t scripts[] = { 0, 1, 2, 3, 4, 0x40, 0x80, 0x81 };
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    const uint32_t sprite = 0;
    for (size_t i = 0; i < ARRAY_SIZE(scripts); i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, scripts[i]);
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

static void M_WriteSht(const char *const name)
{
    static const TH07_SHT_SHOT shot = {
        .interval = 4,
        .size_x = 12.0f,
        .size_y = 12.0f,
        .angle = -MATH_HALF_PI,
        .speed = 10.0f,
        .damage = 10,
        .kind = SHOT_KIND_PLAIN,
        .script = 0x440,
        .sound = -1,
        .fire = SHOT_FIRE_PLAIN,
    };
    static const TH07_SHT_TABLE table = { 999, 1, &shot };
    static const TH07_SHT sht = {
        .bombs = 3.0f,
        .bomb_window = 8,
        // The boxes, the item reach, the share of the cherry that a death
        // takes, the item line and the speeds.
        .floats = {
            3.0f, 24.0f, 8.0f, 32.0f, 0.25f, 128.0f, 4.0f, 2.0f,
            2.828427f, 1.4142135f,
        },
        .table_count = 1,
        .tables = &table,
    };
    size_t size;
    uint8_t *const bytes = Th07Data_BuildSht(&sht, &size);
    Th07Data_WriteFile(m_Directory, name, bytes, size);
    Mem_Free(bytes);
}

static void M_Reset(void)
{
    memset(&fake_Enemies, 0, sizeof(fake_Enemies));
    Ascii_SetSummaryInterrupt(0);
    for (int32_t i = 0; i < ASCII_BOSS_MARKER_COUNT; i++) {
        Ascii_InterruptBossMarker(i, 0);
    }
    Buttons_Clear();
    Buttons_ClearPlay();
    GameTime_Resume();
    memset(&fake_Bomb, 0, sizeof(fake_Bomb));
    Bomb_Reset();
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    Session_SetStageCleared(false);
    fake_Gui.border_bonus_popup = -1;
    fake_Effect.on_spawn_reserved = M_StartReserved;
    for (int32_t i = 0; i < EFFECT_RESERVED_COUNT; i++) {
        fake_Effect.reserved_types[i] = (EFFECT_TYPE)-1;
    }
    Sound_Reset();
}

// Writes the files of shot index 0 and, unless without_focused, its
// focused shot type, then sets the game up for shot shot.
static void M_SetUpFiles(
    const char *const case_name, const uint8_t shot, const bool without_focused)
{
    GfxRecorder_Start();
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    char *const data = Str_Format("%s/data", m_Directory);
    CHECK(SDL_CreateDirectory(data));
    Mem_Free(data);
    static const char *const names[] = {
        "data/ply00a.sht", "data/ply00b.sht", "data/ply01a.sht",
        "data/ply01b.sht", "data/ply02a.sht", "data/ply02b.sht",
    };
    static const char *const focused[] = {
        "data/ply00as.sht", "data/ply00bs.sht", "data/ply01as.sht",
        "data/ply01bs.sht", "data/ply02as.sht", "data/ply02bs.sht",
    };
    M_WriteSht(names[shot]);
    if (!without_focused) {
        M_WriteSht(focused[shot]);
    }
    char *const anm = Str_Format("data/player0%d.anm", shot / 2);
    M_WriteAnm(anm);
    Mem_Free(anm);
    CHECK(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Random_Seed(99);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Playfield_Reset();
    Session_Reset();
    Session_SetCharacter(shot / 2);
    Session_SetShotType(shot % 2);
    Session_SetShotIndex(shot);
    Session_SetRank(20);
    SESSION session = *g_Session;
    session.rank.max = 99;
    session.cherry.offset = 1000;
    session.cherry.value = 1000;
    session.cherry.max = 1000 + 100000;
    session.cherry.plus = 1000;
    Session_Restore(&session);
    Session_SetLives(2.0f);
    Session_SetBombs(3.0f);
    M_Reset();
}

static void M_SetUp(const char *const case_name, const uint8_t shot)
{
    M_SetUpFiles(case_name, shot, false);
    CHECK(Result_Log(Player_Register(M_CalcPlayer), LOG_LEVEL_ERROR));
}

static void M_TearDown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th07Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Frame(void)
{
    Chain_RunCalc();
}

static void M_Frames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        M_Frame();
    }
}

static void M_Hold(const uint16_t word)
{
    Buttons_Play(word);
}

// Sets the player up past its first update and its 240 frames of
// invulnerability, alive at the start position, with the counts of those
// updates cleared.
static void M_SetUpAlive(const char *const case_name, const uint8_t shot)
{
    M_SetUp(case_name, shot);
    M_Frames(240);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    M_Reset();
}

static VEC3 M_At(const float x, const float y)
{
    return (VEC3) { x, y, 0.0f };
}

static const VEC3 m_Small = { 2.0f, 2.0f, 0.0f };

// Hits the player at the start position, then runs the frames until it
// respawns.
static void M_HitUntilRespawning(void)
{
    CHECK(
        Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
    for (int32_t i = 0; i < 100 && g_Player->state.value != PLAYER_RESPAWNING;
         i++) {
        M_Frame();
    }
    CHECK(g_Player->state.value == PLAYER_RESPAWNING);
}

static int32_t M_CountEffects(const EFFECT_TYPE type)
{
    int32_t count = 0;
    for (int32_t i = 0; i < fake_Effect.spawn_count && i < FAKE_MAX_CALLS;
         i++) {
        count += fake_Effect.spawns[i].type == type;
    }
    return count;
}

static bool M_Queued(const int32_t sound)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        if (g_SoundEvents->queue[i] == sound) {
            return true;
        }
    }
    return false;
}

// Registration and the state

TEST(register_reads_the_shot_type_and_places_the_player_respawning)
{
    M_SetUp("register", 0);
    CHECK(g_Player->state.value == PLAYER_RESPAWNING);
    CHECK_EQ_INT(g_Player->state.timer.current, 120);
    CHECK(g_Player->pos.x == M_START_X && g_Player->pos.y == M_START_Y);
    CHECK(g_Player->box.hitbox_size.x == 1.5f);
    CHECK(g_Player->box.hitbox_size.y == 1.5f);
    CHECK(g_Player->box.graze_size.x == 12.0f);
    CHECK(g_Player->box.collect_size.x == 12.0f);
    CHECK(g_Player->box.collect_size.z == 5.0f);
    CHECK_EQ_INT(g_Player->state.bomb_window, 8);
    CHECK(g_Player->shots.aim_angle == -MATH_HALF_PI);
    CHECK(g_Player->options.state == PLAYER_OPTIONS_OUT);
    CHECK_EQ_INT(g_Player->shot_type_focused.table_count, 1);
    CHECK(Anm_GetScript(0x480) != nullptr);
    CHECK_EQ_INT(g_AsciiText->summary_interrupt, 1);
    CHECK_EQ_INT(g_AsciiText->boss_markers[2].pending_interrupt, 2);
    CHECK_EQ_INT(g_AsciiText->boss_markers[3].pending_interrupt, 0);
    M_TearDown();
}

TEST(register_fails_without_the_focused_shot_type)
{
    M_SetUpFiles("no_focused", 0, true);
    CHECK(!Result_Ignore(Player_Register(M_CalcPlayer)));
    M_TearDown();
}

TEST(remove_releases_the_sprites_and_the_shot_types)
{
    M_SetUp("remove", 2);
    Player_Remove();
    CHECK(Anm_GetScript(0x400) == nullptr);
    CHECK(g_Player->shot_type.tables == nullptr);
    CHECK(g_Player->shot_type_focused.tables == nullptr);
    CHECK_EQ_INT(g_AsciiText->summary_interrupt, 99);
    CHECK_EQ_INT(g_AsciiText->boss_markers[0].pending_interrupt, 99);
    M_TearDown();
}

TEST(the_next_stage_keeps_the_sprites)
{
    M_SetUp("keep", 0);
    Session_SetStageCleared(true);
    Player_Remove();
    CHECK(Anm_GetScript(0x400) != nullptr);
    CHECK(g_Player->shot_type.tables == nullptr);
    CHECK_EQ_INT(g_AsciiText->summary_interrupt, 1);
    M_TearDown();
}

TEST(a_full_plus_leaves_the_border_pending_on_register)
{
    M_SetUpFiles("full_plus", 0, false);
    SESSION session = *g_Session;
    session.cherry.plus = 1000 + 60000;
    Session_Restore(&session);
    CHECK(Result_Log(Player_Register(M_CalcPlayer), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 50000);
    CHECK(g_Player->border_state == PLAYER_BORDER_PENDING);
    M_TearDown();
}

TEST(the_first_update_makes_the_player_invulnerable)
{
    M_SetUp("first_update", 0);
    M_Frame();
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 239);
    CHECK_EQ_INT(g_Player->state.bomb_window, 8);
    CHECK(g_Player->vm.color == COLOR_WHITE);
    M_TearDown();
}

TEST(a_respawn_clears_the_bullets_for_60_frames)
{
    M_SetUp("respawn_clear", 0);
    M_Frames(100);
    CHECK_EQ_INT(fake_Bullet.clear_count, 60);
    M_TearDown();
}

TEST(invulnerability_blinks_and_ends_after_240_frames)
{
    M_SetUp("invulnerable", 0);
    M_Frames(2);
    CHECK_EQ_INT(g_Player->state.timer.current, 238);
    CHECK(g_Player->vm.color == COLOR_WHITE);
    M_Frames(6);
    CHECK_EQ_INT(g_Player->state.timer.current, 232);
    CHECK(g_Player->vm.color == COLOR_ARGB(0xff, 0x40, 0x40, 0x40));
    M_Frames(232);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    CHECK_EQ_INT(g_Player->state.timer.current, 0);
    M_TearDown();
}

// Movement and the options

TEST(the_player_moves_at_the_speeds_of_the_shot_type)
{
    M_SetUpAlive("move", 0);
    M_Hold(M_RIGHT);
    M_Frame();
    CHECK(g_Player->pos.x == M_START_X + 4.0f);
    M_Hold(M_RIGHT | M_FOCUS);
    M_Frame();
    CHECK(g_Player->pos.x == M_START_X + 6.0f);
    M_Hold(M_LEFT | M_UP);
    M_Frame();
    CHECK(g_Player->pos.x == M_START_X + 6.0f - 2.828427f);
    CHECK(g_Player->pos.y == M_START_Y - 2.828427f);
    M_Hold(M_RIGHT | M_DOWN | M_FOCUS);
    const float x = g_Player->pos.x;
    M_Frame();
    CHECK(g_Player->pos.x == x + 1.4142135f);
    M_TearDown();
}

TEST(the_player_moves_at_the_game_speed_and_the_speed_scale)
{
    M_SetUpAlive("move_speed", 0);
    GameTime_SlowDown(0.5f);
    fake_Bomb.state.running = true;
    fake_Bomb.result = (BOMB_RESULT) { .speed_scale = 0.5f };
    M_Hold(M_LEFT | M_DOWN);
    M_Frame();
    CHECK(g_Player->move.last_x == -2.828427f);
    CHECK(g_Player->move.delta_x == -2.828427f * 0.5f * 0.5f);
    CHECK(g_Player->pos.x == M_START_X + -2.828427f * 0.5f * 0.5f);
    CHECK(g_Player->pos.y == M_START_Y + 2.828427f * 0.5f * 0.5f);
    M_TearDown();
}

TEST(right_wins_over_left_and_up_over_down)
{
    M_SetUpAlive("both_ways", 0);
    M_Hold(M_LEFT | M_RIGHT | M_UP | M_DOWN);
    M_Frame();
    CHECK(g_Player->pos.x == M_START_X + 2.828427f);
    CHECK(g_Player->pos.y == M_START_Y - 2.828427f);
    M_TearDown();
}

TEST(the_player_stays_in_the_player_area_with_its_boxes)
{
    M_SetUpAlive("area", 0);
    M_Hold(M_LEFT | M_UP);
    M_Frames(200);
    CHECK(g_Player->pos.x == 8.0f && g_Player->pos.y == 16.0f);
    CHECK(g_Player->box.hitbox_min.x == 6.5f);
    CHECK(g_Player->box.graze_max.y == 28.0f);
    CHECK(g_Player->box.collect_min.x == -4.0f);
    M_Hold(M_RIGHT | M_DOWN);
    M_Frames(200);
    CHECK(g_Player->pos.x == 376.0f && g_Player->pos.y == 432.0f);
    M_TearDown();
}

TEST(a_turn_starts_the_turning_scripts)
{
    M_SetUpAlive("turn", 0);
    M_Hold(M_LEFT);
    M_Frame();
    CHECK_EQ_INT(g_Player->vm.script_index, 0x401);
    M_Hold(0);
    M_Frame();
    CHECK_EQ_INT(g_Player->vm.script_index, 0x402);
    M_Hold(M_RIGHT);
    M_Frame();
    CHECK_EQ_INT(g_Player->vm.script_index, 0x403);
    M_Hold(0);
    M_Frame();
    CHECK_EQ_INT(g_Player->vm.script_index, 0x404);
    M_TearDown();
}

TEST(the_options_slide_in_while_focused_with_the_focus_aura)
{
    M_SetUpAlive("slide", 0);
    M_Frame();
    CHECK(g_Player->options.pos[0].x == M_START_X - 24.0f);
    M_Hold(M_FOCUS);
    M_Frame();
    CHECK(g_Player->options.state == PLAYER_OPTIONS_SLIDING_IN);
    CHECK(fake_Effect.reserved_types[2] == EFFECT_PLAYER_AURA);
    CHECK(g_Player->effects.focus == &fake_Effect.reserved[2]);
    M_Frames(8);
    CHECK(g_Player->options.state == PLAYER_OPTIONS_IN);
    M_Frame();
    CHECK(g_Player->options.pos[0].x == M_START_X - 8.0f);
    CHECK(g_Player->options.pos[1].y == M_START_Y - 32.0f);
    M_Hold(0);
    M_Frame();
    CHECK(g_Player->options.state == PLAYER_OPTIONS_SLIDING_OUT);
    CHECK_EQ_INT(fake_Effect.reserved[2].vm.pending_interrupt, 1);
    M_TearDown();
}

TEST(a_slide_that_turns_back_starts_where_the_other_was)
{
    M_SetUpAlive("slide_back", 0);
    M_Hold(M_FOCUS);
    M_Frames(3);
    M_Hold(0);
    M_Frame();
    CHECK(g_Player->options.state == PLAYER_OPTIONS_SLIDING_OUT);
    CHECK_EQ_INT(g_Player->options.timer.current, 5);
    M_TearDown();
}

TEST(sakuya_b_fans_the_options_along_the_aim_angle)
{
    M_SetUpAlive("fan", 5);
    // Turns the aim, then stands still for a frame, which keeps it.
    M_Hold(M_SHOOT | M_RIGHT);
    M_Frames(3);
    M_Hold(0);
    M_Frame();
    // Rounding the cosine to float before the product misses by a bit.
    const float aim = g_Player->shots.aim_angle;
    const VEC3 pos = g_Player->pos;
    float side_x;
    float side_y;
    X87_SinCosScale(aim + MATH_HALF_PI, 24.0f, &side_x, &side_y);
    CHECK(g_Player->options.pos[0].x == pos.x - side_x);
    CHECK(g_Player->options.pos[0].y == pos.y - side_y);
    CHECK(g_Player->options.pos[1].y == pos.y + side_y);
    M_Hold(M_FOCUS);
    M_Frames(9);
    CHECK(g_Player->options.state == PLAYER_OPTIONS_IN);
    M_Frame();
    float spread_x;
    float spread_y;
    X87_SinCosScale(aim + M_FAN_ANGLE, 24.0f, &spread_x, &spread_y);
    CHECK(g_Player->options.pos[1].x == pos.x + spread_x);
    X87_SinCosScale(aim - M_FAN_ANGLE, 24.0f, &spread_x, &spread_y);
    CHECK(g_Player->options.pos[0].y == pos.y + spread_y);
    M_TearDown();
}

TEST(sakuya_b_fans_out_over_8_frames)
{
    M_SetUpAlive("fan_out", 5);
    M_Hold(M_FOCUS);
    M_Frame();
    M_Frame();
    const float angle = g_Player->shots.aim_angle;
    const float t = 2.0f / 8.0f;
    const float side = X87_Cos(angle + MATH_HALF_PI) * 24.0f;
    const float spread = X87_Cos(angle + M_FAN_ANGLE) * 24.0f;
    CHECK(
        g_Player->options.pos[1].x == M_START_X + ((spread - side) * t + side));
    const float other = X87_Cos(angle - M_FAN_ANGLE) * 24.0f;
    CHECK(
        g_Player->options.pos[0].x == M_START_X + ((other + side) * t - side));
    M_TearDown();
}

TEST(the_aim_angle_turns_against_the_move_up_to_its_limit)
{
    M_SetUpAlive("aim", 0);
    M_Hold(M_SHOOT | M_RIGHT);
    M_Frame();
    const float step = -(4.0f / 4.0f) * MATH_PI / 5.0f / 10.0f;
    CHECK(g_Player->shots.aim_angle == -MATH_HALF_PI - step);
    M_Frames(20);
    CHECK(g_Player->shots.aim_angle == -MATH_PI_RATIO(3, 10));
    M_Hold(M_SHOOT | M_LEFT | M_FOCUS);
    M_Frame();
    CHECK(g_Player->shots.aim_angle == -MATH_PI_RATIO(3, 10));
    M_TearDown();
}

TEST(the_aim_angle_returns_upwards_while_still)
{
    M_SetUpAlive("aim_back", 0);
    M_Hold(M_SHOOT | M_RIGHT);
    M_Frames(5);
    float aim = g_Player->shots.aim_angle;
    GameTime_SlowDown(0.5f);
    M_Hold(M_SHOOT);
    M_Frame();
    CHECK(g_Player->shots.aim_angle == aim + -0.062831856f * 0.5f);
    M_Frames(100);
    CHECK(g_Player->shots.aim_angle == -MATH_HALF_PI);
    M_Hold(M_SHOOT | M_RIGHT);
    M_Frames(5);
    aim = g_Player->shots.aim_angle;
    fake_Gui.msg_running = true;
    M_Hold(M_SHOOT);
    M_Frame();
    CHECK(g_Player->shots.aim_angle == aim);
    M_TearDown();
}

TEST(the_shot_button_fires_outside_a_dialogue)
{
    M_SetUpAlive("fire", 0);
    fake_Gui.msg_running = true;
    M_Hold(M_SHOOT);
    M_Frame();
    CHECK_EQ_INT(g_Player->shots.fire_timer.current, -1);
    fake_Gui.msg_running = false;
    M_Frame();
    CHECK(g_Player->shots.bullets[0].state == PLAYER_BULLET_FLYING);
    M_TearDown();
}

TEST(the_update_resets_the_targets)
{
    M_SetUpAlive("targets", 0);
    Player_SetHomingTarget(M_At(1.0f, 2.0f));
    Player_SetAimTarget(M_At(3.0f, 4.0f));
    Player_MarkTargetFound();
    M_Frame();
    CHECK(g_Player->homing_target.x == -999.0f);
    CHECK(g_Player->aim_target.y == -999.0f);
    CHECK(!g_Player->target_found);
    M_TearDown();
}

TEST(the_player_under_the_summary_hides_it)
{
    M_SetUpAlive("summary", 0);
    // Down to 432 and left to 135.4.
    M_Hold(M_LEFT | M_DOWN);
    M_Frames(20);
    CHECK_EQ_INT(g_AsciiText->summary_interrupt, 2);
    // Right to 195.4.
    M_Hold(M_RIGHT);
    M_Frames(15);
    CHECK_EQ_INT(g_AsciiText->summary_interrupt, 3);
    // Left to 135.4, then up to 372.
    M_Hold(M_LEFT);
    M_Frames(15);
    M_Hold(M_UP);
    M_Frames(15);
    CHECK_EQ_INT(g_AsciiText->summary_interrupt, 3);
    M_TearDown();
}

// The hit tests

TEST(a_bullet_on_the_hitbox_kills_and_marks_the_hit)
{
    M_SetUpAlive("hit", 0);
    RANDOM_STATE expected = *g_Random;
    for (int32_t i = 0; i < 5; i++) {
        RandomReference_U32InRange(&expected, 100000);
    }
    for (int32_t i = 0; i < 3; i++) {
        RandomReference_F32(&expected);
    }
    RandomReference_U32InRange(&expected, 100000);
    RandomReference_U32InRange(&expected, 100000);
    CHECK(
        Player_CheckHit(M_At(M_START_X + 2.0f, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
    CHECK(g_Player->state.value == PLAYER_DYING);
    CHECK_EQ_INT(g_Player->state.timer.current, 0);
    CHECK(fake_Replay.events == REPLAY_EVENT_HIT);
    CHECK_EQ_INT(g_Random->generated, expected.generated);
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK(fake_Effect.reserved_types[3] == EFFECT_SHOCKWAVE);
    CHECK(M_Queued(SOUND_EFFECT_PLAYER_DEATH));
    CHECK_EQ_INT(g_Player->clear_item, ITEM_STAR);
    M_TearDown();
}

TEST(a_bullet_past_the_hitbox_misses)
{
    M_SetUpAlive("miss", 0);
    CHECK(
        Player_CheckHit(M_At(M_START_X + 2.6f, M_START_Y), m_Small)
        == PLAYER_CONTACT_NONE);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    CHECK(fake_Replay.events == 0);
    M_TearDown();
}

TEST(a_hit_touches_in_every_state_but_kills_only_a_live_player)
{
    M_SetUp("hit_states", 0);
    M_Frame();
    M_Reset();
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    const int32_t generated = g_Random->generated;
    CHECK(
        Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK(fake_Replay.events == REPLAY_EVENT_HIT);
    CHECK_EQ_INT(g_Random->generated, generated);
    M_TearDown();
}

TEST(a_hit_in_the_border_breaks_it)
{
    M_SetUpAlive("hit_border", 0);
    Player_StartBorder();
    fake_Replay.events = 0;
    SESSION session = *g_Session;
    session.cherry.plus = 5000;
    Session_Restore(&session);
    fake_Enemies.spell_card.capturable = true;
    fake_Enemies.spell_card.bonus = 100;
    CHECK(
        Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
    CHECK(
        fake_Replay.events == (REPLAY_EVENT_HIT | REPLAY_EVENT_BORDER_BROKEN));
    CHECK(g_Player->border_state == PLAYER_BORDER_NONE);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 40);
    CHECK_EQ_INT(g_Player->state.bomb_cooldown, 40);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000);
    CHECK(!g_EnemyPool->spell_card.capturable);
    CHECK_EQ_INT(g_EnemyPool->spell_card.bonus, 0);
    CHECK_EQ_INT(fake_Bomb.circle_count, 1);
    const FAKE_CLEAR_CIRCLE *const circle = &fake_Bomb.circles[0];
    CHECK(circle->radius == 32.0f && circle->growth == 16.0f);
    CHECK_EQ_INT(circle->frames, 50);
    CHECK_EQ_INT(circle->item, ITEM_BORDER_STAR);
    CHECK_EQ_INT(M_CountEffects(EFFECT_DIVERGE), 32);
    CHECK(fake_Effect.spawns[0].type == EFFECT_DIVERGE);
    const EFFECT *const effect = &fake_Effect.reserved[4];
    CHECK(g_Player->effects.border == effect);
    CHECK_EQ_INT(effect->vm.interp_length[ANM_INTERP_SCALE], 30);
    CHECK(effect->vm.scale_from.x == 0.0625f);
    CHECK(effect->vm.scale_to.y == 1.3f);
    CHECK_EQ_INT(effect->vm.interp_length[ANM_INTERP_ALPHA], 30);
    CHECK_EQ_INT(effect->vm.interp_ease[ANM_INTERP_ALPHA], ANM_EASE_IN2);
    CHECK(effect->vm.color_from >> 24 == 0xffu);
    CHECK(effect->vm.color_to >> 24 == 0u);
    CHECK(M_Queued(SOUND_EFFECT_SHOT_0) && M_Queued(SOUND_EFFECT_BONUS));
    M_TearDown();
}

TEST(a_clear_area_wins_over_the_hitbox_and_gives_its_item)
{
    M_SetUpAlive("clear_area", 0);
    fake_Bomb.state.clear_areas[0] = (BOMB_CLEAR_AREA) {
        .x = M_START_X,
        .y = M_START_Y,
        .width = 10.0f,
        .height = 10.0f,
        .item = ITEM_BOMB,
    };
    CHECK(
        Player_CheckHit(M_At(M_START_X + 5.5f, M_START_Y), m_Small)
        == PLAYER_CONTACT_CLEARED);
    CHECK_EQ_INT(g_Player->clear_item, ITEM_BOMB);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    CHECK(fake_Replay.events == 0);
    M_TearDown();
}

TEST(a_clear_circle_tests_only_the_center_of_the_box)
{
    M_SetUpAlive("clear_circle", 0);
    fake_Bomb.state.clear_areas[0] = (BOMB_CLEAR_AREA) {
        .x = 100.0f,
        .y = 100.0f,
        .radius = 10.0f,
        .item = ITEM_FULL_POWER,
    };
    const VEC3 large = { 8.0f, 8.0f, 0.0f };
    CHECK(
        Player_CheckGraze(M_At(111.0f, 100.0f), large) == PLAYER_CONTACT_NONE);
    CHECK_EQ_INT(g_Player->clear_item, ITEM_STAR);
    CHECK(
        Player_CheckGraze(M_At(109.9f, 100.0f), m_Small)
        == PLAYER_CONTACT_CLEARED);
    CHECK_EQ_INT(g_Player->clear_item, ITEM_FULL_POWER);
    M_TearDown();
}

TEST(a_graze_reaches_20_past_the_bullet_to_the_graze_box)
{
    M_SetUpAlive("graze", 0);
    CHECK(
        Player_CheckGraze(M_At(M_START_X + 32.9f, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
    CHECK_EQ_INT(g_Session->player.graze, 1);
    CHECK_EQ_INT(g_Session->player.graze_total, 1);
    CHECK_EQ_INT(g_Session->score.value, 200);
    CHECK_EQ_INT(g_Session->rank.sub, 6);
    CHECK(M_Queued(SOUND_EFFECT_GRAZE));
    CHECK(fake_Effect.spawns[0].type == M_EFFECT_GRAZE);
    CHECK_EQ_INT(fake_Effect.spawns[0].count, 1);
    CHECK(
        fake_Effect.spawns[0].pos.x
        == (M_START_X + (M_START_X + 32.9f)) * 0.5f);
    CHECK(
        Player_CheckGraze(M_At(M_START_X + 33.1f, M_START_Y), m_Small)
        == PLAYER_CONTACT_NONE);
    M_TearDown();
}

TEST(a_graze_adds_to_the_graze_bonus_by_the_cherry)
{
    M_SetUpAlive("graze_bonus", 0);
    SESSION session = *g_Session;
    session.cherry.value = 1000 + 3100;
    Session_Restore(&session);
    Player_CheckGraze(M_At(M_START_X, M_START_Y), m_Small);
    CHECK_EQ_INT(g_EnemyPool->spell_card.graze_bonus, 2500 + 2 * 20);
    M_TearDown();
}

TEST(a_graze_in_the_border_adds_to_the_cherry)
{
    M_SetUpAlive("graze_border", 0);
    Player_StartBorder();
    Player_CheckGraze(M_At(M_START_X, M_START_Y), m_Small);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 80);
    CHECK_EQ_INT(g_Session->cherry.max, 1000 + 100000 + 80);
    CHECK_EQ_INT(fake_Effect.spawns[0].count, 3);
    CHECK(fake_Effect.spawns[0].color == COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
    M_Hold(M_FOCUS);
    M_Frame();
    Player_CheckGraze(M_At(M_START_X, M_START_Y), m_Small);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 110);
    CHECK_EQ_INT(fake_Effect.spawns[1].count, 1);
    M_TearDown();
}

TEST(a_graze_during_a_bomb_scores_but_does_not_count)
{
    M_SetUpAlive("graze_bomb", 0);
    fake_Bomb.state.running = true;
    Player_CheckGraze(M_At(M_START_X, M_START_Y), m_Small);
    CHECK_EQ_INT(g_Session->player.graze, 0);
    CHECK_EQ_INT(g_Session->score.value, 200);
    M_TearDown();
}

TEST(no_graze_while_dying_or_respawning)
{
    M_SetUpAlive("graze_dying", 0);
    CHECK(
        Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
    CHECK(
        Player_CheckGraze(M_At(M_START_X, M_START_Y), m_Small)
        == PLAYER_CONTACT_NONE);
    M_HitUntilRespawning();
    CHECK(
        Player_CheckGraze(M_At(M_START_X, M_START_Y), m_Small)
        == PLAYER_CONTACT_NONE);
    CHECK_EQ_INT(g_Session->player.graze, 0);
    M_TearDown();
}

TEST(a_laser_test_turns_the_player_into_the_laser)
{
    M_SetUpAlive("laser", 0);
    const VEC3 origin = M_At(M_START_X, M_START_Y - 100.0f);
    const VEC3 size = { 4.0f, 200.0f, 0.0f };
    const VEC3 pos = M_At(M_START_X + 100.0f, M_START_Y - 100.0f);
    Player_CheckLaserHit(pos, size, origin, -MATH_HALF_PI, false);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    Player_CheckLaserHit(pos, size, origin, MATH_HALF_PI, false);
    CHECK(g_Player->state.value == PLAYER_DYING);
    CHECK(fake_Replay.events == REPLAY_EVENT_HIT);
    M_TearDown();
}

TEST(a_laser_grazes_within_48_and_breaks_the_border)
{
    M_SetUpAlive("laser_graze", 0);
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    Player_CheckLaserHit(
        M_At(M_START_X + 51.0f, M_START_Y), size, M_At(0.0f, 0.0f), 0.0f,
        false);
    CHECK_EQ_INT(g_Session->player.graze, 0);
    Player_CheckLaserHit(
        M_At(M_START_X + 51.0f, M_START_Y), size, M_At(0.0f, 0.0f), 0.0f, true);
    CHECK_EQ_INT(g_Session->player.graze, 1);
    Player_CheckLaserHit(
        M_At(M_START_X + 52.0f, M_START_Y), size, M_At(0.0f, 0.0f), 0.0f, true);
    CHECK_EQ_INT(g_Session->player.graze, 1);
    Player_StartBorder();
    Player_CheckLaserHit(
        M_At(M_START_X, M_START_Y), size, M_At(0.0f, 0.0f), 0.0f, true);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK(fake_Replay.events & REPLAY_EVENT_BORDER_BROKEN);
    M_TearDown();
}

TEST(items_touch_the_collect_box_unless_dying_or_respawning)
{
    M_SetUpAlive("collect", 0);
    const VEC3 pos = M_At(M_START_X + 12.9f, M_START_Y);
    CHECK(Player_TouchesCollectBox(pos, m_Small));
    CHECK(
        !Player_TouchesCollectBox(M_At(M_START_X + 13.1f, M_START_Y), m_Small));
    Player_StartBorder();
    CHECK(g_Player->state.value == PLAYER_IN_BORDER);
    CHECK(Player_TouchesCollectBox(pos, m_Small));
    Player_EndBorder();
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK(Player_TouchesCollectBox(pos, m_Small));
    M_TearDown();

    M_SetUpAlive("collect_dying", 0);
    CHECK(
        Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
    CHECK(!Player_TouchesCollectBox(pos, m_Small));
    M_HitUntilRespawning();
    CHECK(!Player_TouchesCollectBox(pos, m_Small));
    M_TearDown();
}

TEST(the_angle_points_from_a_position_to_the_player)
{
    M_SetUpAlive("angle", 0);
    CHECK(Player_GetAngleFrom(M_At(M_START_X, M_START_Y)) == MATH_HALF_PI);
    CHECK(
        Player_GetAngleFrom(M_At(M_START_X - 10.0f, M_START_Y - 10.0f))
        == X87_Atan2(10.0f, 10.0f));
    M_TearDown();
}

// The bomb

TEST(the_bomb_button_starts_a_bomb)
{
    M_SetUpAlive("bomb", 0);
    fake_Enemies.spell_card.state = ENEMY_SPELL_RUNNING;
    fake_Enemies.spell_card.capturable = true;
    fake_Enemies.spell_card.bonus = 500;
    M_Hold(M_FOCUS);
    M_Frame();
    M_Hold(M_BOMB | M_FOCUS);
    M_Frame();
    CHECK_EQ_INT(fake_Bomb.start_count, 1);
    CHECK(g_Bomb->focused);
    CHECK(g_Player->state.bomb_started);
    CHECK_EQ_INT(fake_Bomb.update_count, 1);
    CHECK(g_Session->player.bombs == 2.0f);
    CHECK(g_Session->stats.bombs_used == 1.0f);
    CHECK(fake_Replay.events == REPLAY_EVENT_BOMB);
    CHECK(g_EnemyPool->spell_card.bombed);
    CHECK(!g_EnemyPool->spell_card.capturable);
    CHECK_EQ_INT(g_EnemyPool->spell_card.bonus, 0);
    CHECK_EQ_INT(g_Session->rank.value, 18);
    // The bomb clears bomb_started; a running one keeps it.
    M_Frame();
    CHECK(g_Player->state.bomb_started);
    CHECK_EQ_INT(fake_Bomb.update_count, 2);
    M_TearDown();
}

TEST(the_player_applies_what_the_bomb_does_to_it)
{
    M_SetUpAlive("bomb_result", 0);
    fake_Bomb.result = (BOMB_RESULT) {
        .invulnerable = true,
        .invulnerable_frames = 200,
        .speed_scale = 0.4f,
    };
    M_Hold(M_BOMB);
    M_Frame();
    CHECK_EQ_INT(g_Player->state.value, PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 199);
    CHECK(g_Player->move.speed_scale_x == 0.4f);
    CHECK(g_Player->move.speed_scale_y == 0.4f);
    CHECK(!g_Player->state.bomb_started);
    fake_Bomb.result =
        (BOMB_RESULT) { .speed_scale = 1.0f, .flat_star_score = true };
    M_Frame();
    CHECK(g_Player->move.speed_scale_x == 1.0f);
    CHECK(g_Player->move.speed_scale_y == 1.0f);
    CHECK(g_Player->state.bomb_started);
    M_TearDown();
}

TEST(the_bomb_aura_becomes_a_shrinking_spell_circle)
{
    M_SetUpAlive("aura", 0);
    fake_Bomb.result.invulnerable_frames = 200;
    M_Hold(M_BOMB);
    M_Frame();
    CHECK_EQ_INT(fake_Effect.reserved_types[0], EFFECT_SPELL_CIRCLE);
    CHECK(g_Player->effects.bomb_aura == &fake_Effect.reserved[0]);
    const ANM_VM *const vm = &fake_Effect.reserved[0].vm;
    CHECK_EQ_INT(vm->interp_time[ANM_INTERP_SCALE].current, 0);
    CHECK_EQ_INT(vm->interp_length[ANM_INTERP_SCALE], 200);
    CHECK_EQ_INT(vm->interp_ease[ANM_INTERP_SCALE], ANM_EASE_LINEAR);
    CHECK(vm->scale_from.x == vm->scale_x);
    CHECK(vm->scale_from.y == vm->scale_y);
    CHECK(vm->scale_to.x == 0.0625f && vm->scale_to.y == 0.0625f);
    CHECK_EQ_INT(vm->int_vars[0], 200);
    CHECK(vm->rotation_speed.z == -0.5f);
    CHECK_EQ_INT(vm->color, COLOR_ARGB(0xff, 0xff, 0x40, 0x40));
    M_TearDown();
}

TEST(the_update_clears_the_bomb_areas_before_the_bomb_runs)
{
    M_SetUpAlive("bomb_clear", 0);
    fake_Bomb.state.running = true;
    M_Frame();
    CHECK_EQ_INT(fake_Bomb.clear_count, 1);
    CHECK_EQ_INT(fake_Bomb.update_count, 1);
    M_TearDown();
}

TEST(no_bomb_without_bombs_during_a_dialogue_or_the_cooldown)
{
    M_SetUpAlive("no_bomb", 0);
    M_Hold(M_BOMB);
    fake_Gui.msg_running = true;
    M_Frame();
    fake_Gui.msg_running = false;
    Player_StartBorder();
    Player_EndBorder();
    M_Frame();
    CHECK_EQ_INT(g_Player->state.bomb_cooldown, 39);
    Session_SetBombs(0.9f);
    M_Frames(39);
    CHECK_EQ_INT(g_Player->state.bomb_cooldown, 0);
    M_Frame();
    M_Hold(0);
    M_HitUntilRespawning();
    Session_SetBombs(3.0f);
    M_Hold(M_BOMB);
    M_Frame();
    CHECK_EQ_INT(fake_Bomb.start_count, 0);
    CHECK_EQ_INT(fake_Bomb.update_count, 0);
    M_TearDown();
}

TEST(a_bomb_in_the_window_after_a_hit_extends_the_window)
{
    M_SetUpAlive("deathbomb", 0);
    Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small);
    M_Frames(3);
    CHECK_EQ_INT(g_Player->state.bomb_window, 5);
    M_Hold(M_BOMB);
    M_Frame();
    CHECK_EQ_INT(fake_Bomb.start_count, 1);
    CHECK_EQ_INT(g_Player->state.bomb_window, 7);
    M_TearDown();
}

TEST(the_bomb_button_in_the_border_breaks_it_and_collects_the_items)
{
    M_SetUpAlive("bomb_border", 0);
    Player_StartBorder();
    fake_Replay.events = 0;
    M_Hold(M_BOMB);
    M_Frame();
    CHECK(g_Player->border_state == PLAYER_BORDER_NONE);
    CHECK_EQ_INT(fake_Item.collect_all_count, 1);
    CHECK_EQ_INT(fake_Bomb.start_count, 0);
    CHECK(fake_Replay.events == REPLAY_EVENT_BORDER_BROKEN);
    CHECK_EQ_INT(g_Player->state.bomb_cooldown, 40);
    M_TearDown();
}

// Dying and respawning

TEST(the_life_goes_when_the_window_closes)
{
    M_SetUpAlive("death", 0);
    M_Hold(M_LEFT);
    M_Frames(10);
    M_Hold(0);
    const float x = g_Player->pos.x;
    CHECK(x < M_START_X);
    Session_SetPower(40.0f);
    Session_SetPowerItemCombo(9);
    SESSION session = *g_Session;
    session.cherry.value = 1000 + 12345;
    Session_Restore(&session);
    fake_Enemies.spell_card.capturable = true;
    Player_CheckHit(g_Player->pos, m_Small);
    M_Frames(7);
    CHECK_EQ_INT(fake_Item.death_drop_count, 0);
    M_Frame();
    CHECK(fake_Replay.events == (REPLAY_EVENT_HIT | REPLAY_EVENT_DEATH));
    CHECK(g_Session->stats.deaths == 1.0f);
    CHECK(g_Session->player.power == 24.0f);
    CHECK_EQ_INT(g_Session->player.power_item_combo, 0);
    CHECK(!g_EnemyPool->spell_card.capturable);
    CHECK_EQ_INT(fake_Item.death_drop_count, 1);
    CHECK(!fake_Item.death_drop_last_life);
    CHECK(fake_Item.death_drop_pos.x == x);
    // A quarter of 12345 is 3086, rounded down to 3080.
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 12345 - 3080);
    CHECK_EQ_INT(g_Session->rank.value, 4);
    M_TearDown();
}

TEST(a_death_takes_at_most_100000_of_the_cherry_or_60000_for_sakuya)
{
    for (uint8_t shot = 3; shot <= 4; shot++) {
        M_SetUpAlive("death_cap", shot);
        SESSION session = *g_Session;
        session.cherry.max = 10000000;
        session.cherry.value = 1000 + 800000;
        Session_Restore(&session);
        Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small);
        M_Frames(8);
        const int32_t cap = shot == 4 ? 60000 : 100000;
        CHECK_EQ_INT(g_Session->cherry.value, 1000 + 800000 - cap);
        M_TearDown();
    }
}

TEST(a_death_at_16_power_or_less_takes_all_of_it)
{
    M_SetUpAlive("death_power", 0);
    Session_SetPower(16.9f);
    Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small);
    M_Frames(8);
    CHECK(g_Session->player.power == 0.0f);
    M_TearDown();
}

TEST(the_last_life_drops_full_power_items)
{
    M_SetUpAlive("last_life", 0);
    Session_SetLives(0.0f);
    Session_SetPower(100.0f);
    const int32_t cherry = g_Session->cherry.value;
    Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small);
    M_Frames(8);
    CHECK_EQ_INT(fake_Item.death_drop_count, 1);
    CHECK(fake_Item.death_drop_last_life);
    CHECK(g_Session->player.power == 0.0f);
    CHECK_EQ_INT(g_Session->cherry.value, cherry);
    M_TearDown();
}

TEST(the_player_shrinks_away_then_respawns_with_its_bombs)
{
    M_SetUpAlive("respawn", 0);
    M_Hold(M_LEFT);
    M_Frames(10);
    M_Hold(0);
    CHECK(g_Player->pos.x < M_START_X);
    M_Reset();
    Session_SetBombs(0.0f);
    Player_CheckHit(g_Player->pos, m_Small);
    // The state timer counts through the bomb window too.
    M_Frames(15);
    CHECK_EQ_INT(g_Player->state.timer.current, 15);
    CHECK(g_Player->vm.scale_y == 3.0f * (14.0f / 30.0f) + 1.0f);
    CHECK(
        g_Player->vm.color
        == ((uint32_t)X87_Ftol(255.0f - 14.0f * 255.0f / 30.0f) << 24
            | 0xffffffu));
    CHECK(g_Player->vm.blend_add);
    M_Frames(16);
    CHECK(g_Player->state.value == PLAYER_RESPAWNING);
    CHECK(g_Player->pos.x == M_START_X && g_Player->pos.y == M_START_Y);
    CHECK(g_Session->player.lives == 1.0f);
    CHECK(g_Session->player.bombs == 3.0f);
    CHECK(g_Player->vm.scale_x == 0.0f);
    CHECK_EQ_INT(g_Player->state.respawn_clear_frames, 59);
    M_Frames(30);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.bomb_window, 8);
    CHECK(!g_Player->vm.blend_add);
    M_TearDown();
}

TEST(no_life_left_opens_the_continue_menu)
{
    M_SetUpAlive("continue", 0);
    Session_SetLives(0.0f);
    Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small);
    M_Frames(31);
    CHECK(g_Session->run.out_of_lives);
    CHECK(g_Player->state.value == PLAYER_RESPAWNING);
    CHECK(g_Player->pos.y == M_START_Y);
    M_TearDown();
}

// The Border

TEST(the_border_starts_for_540_frames)
{
    M_SetUpAlive("border", 0);
    Player_StartBorder();
    CHECK(g_Player->border_state == PLAYER_BORDER_RUNNING);
    CHECK(g_Player->state.value == PLAYER_IN_BORDER);
    CHECK_EQ_INT(g_Player->state.timer.current, 540);
    CHECK_EQ_INT(g_Player->state.border_length.current, 540);
    CHECK(fake_Replay.events == REPLAY_EVENT_BORDER);
    CHECK_EQ_INT(fake_Gui.border_start_popup_count, 1);
    CHECK(M_Queued(SOUND_EFFECT_BORDER) && M_Queued(SOUND_EFFECT_BONUS_2));
    CHECK(fake_Effect.reserved_types[4] == EFFECT_BORDER);
    const ANM_VM *const vm = &fake_Effect.reserved[4].vm;
    CHECK_EQ_INT(vm->interp_length[ANM_INTERP_SCALE], 540);
    CHECK_EQ_INT(vm->interp_time[ANM_INTERP_SCALE].current, 0);
    CHECK(vm->scale_from.x == 1.0f && vm->scale_to.x == 0.25f);
    CHECK_EQ_INT(vm->int_vars[0], 540);
    CHECK(vm->rotation_speed.z == -0.5f);
    M_TearDown();
}

TEST(the_border_waits_while_the_player_cannot_take_it)
{
    M_SetUp("border_pending", 0);
    M_Frames(238);
    M_Reset();
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 2);
    Player_StartBorder();
    CHECK(g_Player->border_state == PLAYER_BORDER_PENDING);
    CHECK(fake_Replay.events == 0);
    M_Frame();
    CHECK(g_Player->border_state == PLAYER_BORDER_PENDING);
    M_Frame();
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    M_Frame();
    CHECK(g_Player->border_state == PLAYER_BORDER_RUNNING);
    CHECK(g_Player->state.value == PLAYER_IN_BORDER);
    M_TearDown();
}

TEST(the_border_waits_during_a_bomb_or_a_dialogue)
{
    M_SetUpAlive("border_bomb", 0);
    fake_Bomb.state.running = true;
    Player_StartBorder();
    CHECK(g_Player->border_state == PLAYER_BORDER_PENDING);
    fake_Bomb.state.running = false;
    fake_Gui.msg_running = true;
    Player_StartBorder();
    CHECK(g_Player->border_state == PLAYER_BORDER_PENDING);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    M_TearDown();
}

TEST(a_border_in_the_bomb_window_breaks_at_once_and_saves_the_player)
{
    M_SetUpAlive("border_window", 0);
    Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small);
    M_Frame();
    fake_Replay.events = 0;
    Player_StartBorder();
    CHECK(fake_Replay.events == REPLAY_EVENT_BORDER_BROKEN);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK(g_Player->border_state == PLAYER_BORDER_NONE);
    M_TearDown();
}

TEST(a_border_past_the_bomb_window_waits_for_the_respawn)
{
    M_SetUpAlive("border_dying", 0);
    Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small);
    M_Frames(8);
    Player_StartBorder();
    CHECK(g_Player->border_state == PLAYER_BORDER_PENDING);
    CHECK(g_Player->state.value == PLAYER_DYING);
    M_TearDown();
}

TEST(the_border_runs_the_plus_down_and_tints_the_stage)
{
    M_SetUpAlive("border_plus", 0);
    Player_StartBorder();
    M_Frame();
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 50000);
    CHECK_EQ_INT(g_Player->state.timer.current, 539);
    CHECK(fake_Stage.tint == COLOR_ARGB(0x80, 0x7e, 0x7e, 0x7e));
    CHECK(g_Player->vm.color == COLOR_WHITE);
    M_Frames(2);
    CHECK(g_Player->vm.color == COLOR_ARGB(0xff, 0xff, 0x00, 0x00));
    M_Frames(98);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 440 * 50000 / 540);
    CHECK(fake_Stage.tint == COLOR_ARGB(0x80, 0x30, 0x30, 0x30));
    CHECK(g_Player->vm.color == COLOR_WHITE);
    M_Frames(420);
    CHECK_EQ_INT(g_Player->state.timer.current, 19);
    CHECK(
        fake_Stage.tint
        == (uint32_t)(0x80 - 19 * 80 / 30) * 0x10101u + 0x80000000u);
    M_TearDown();
}

TEST(the_end_of_the_border_awards_the_cherry)
{
    M_SetUpAlive("border_end", 0);
    SESSION session = *g_Session;
    session.cherry.value = 1000 + 2000;
    Session_Restore(&session);
    Player_StartBorder();
    M_Frames(540);
    CHECK(g_Player->border_state == PLAYER_BORDER_NONE);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 40);
    CHECK_EQ_INT(g_Player->state.bomb_cooldown, 40);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 12000);
    CHECK_EQ_INT(g_Session->cherry.max, 1000 + 110000);
    CHECK_EQ_INT(fake_Gui.border_bonus_popup, 120000);
    CHECK_EQ_INT(g_Session->score.value, 12000);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000);
    CHECK(g_Player->effects.border == nullptr);
    CHECK(!fake_Effect.reserved[4].active);
    CHECK(M_Queued(SOUND_EFFECT_BONUS));
    M_TearDown();
}

TEST(the_end_of_the_border_awards_even_while_pending)
{
    M_SetUpAlive("border_end_pending", 0);
    M_HitUntilRespawning();
    M_Reset();
    Player_StartBorder();
    Player_EndBorder();
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 10000);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK(g_Player->border_state == PLAYER_BORDER_NONE);
    CHECK_EQ_INT(g_Player->state.bomb_window, 8);
    M_TearDown();
}

// Sets the cherry maximum to max above the offset of 1000.
static void M_SetCherryMax(const int32_t max)
{
    SESSION session = *g_Session;
    session.cherry.max = 1000 + max;
    Session_Restore(&session);
}

TEST(cherry_adds_up_to_its_maximum_and_fills_the_plus)
{
    M_SetUpAlive("cherry", 0);
    M_SetCherryMax(1000);
    Player_AddCherry(400);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 400);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 400);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 0);
    Player_AddCherry(700);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 1000);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 1100);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 1);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup, 1000);
    Player_AddCherry(10);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 1);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 1110);
    M_TearDown();
}

TEST(a_full_plus_starts_the_border_once)
{
    M_SetUpAlive("cherry_border", 0);
    Player_AddCherry(49999);
    CHECK(g_Player->border_state == PLAYER_BORDER_NONE);
    Player_AddCherry(5);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 50000);
    CHECK(g_Player->border_state == PLAYER_BORDER_RUNNING);
    CHECK_EQ_INT(fake_Gui.border_start_popup_count, 1);
    Player_AddCherry(5);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 50000);
    CHECK_EQ_INT(fake_Gui.border_start_popup_count, 1);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 50009);
    M_TearDown();
}

TEST(a_cherry_loss_leaves_the_plus)
{
    M_SetUpAlive("cherry_loss", 0);
    M_SetCherryMax(1000);
    SESSION session = *g_Session;
    session.cherry.value += 500;
    session.cherry.plus += 300;
    Session_Restore(&session);
    Player_AddCherry(-100);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 400);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000 + 300);
    M_TearDown();
}

TEST(cherry_without_plus_still_shows_the_full_popup)
{
    M_SetUpAlive("cherry_no_plus", 0);
    M_SetCherryMax(1000);
    Player_AddCherryNoPlus(1000);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 1000);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 1);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup, 1000);
    M_TearDown();
    M_SetUpAlive("cherry_no_plus_session", 0);
    M_SetCherryMax(1000);
    Session_AddCherry(2000);
    CHECK_EQ_INT(g_Session->cherry.value, 1000 + 1000);
    CHECK_EQ_INT(g_Session->cherry.plus, 1000);
    CHECK_EQ_INT(fake_Gui.cherry_full_popup_count, 0);
    M_TearDown();
}

// The draw

TEST(the_draw_places_the_player_and_runs_the_bomb_draw)
{
    M_SetUpAlive("draw", 0);
    Playfield_ResetArea();
    Chain_RunDraw();
    CHECK(g_Player->vm.pos.x == 32.0f + M_START_X);
    CHECK(g_Player->option_vms[0].pos.y == 16.0f + M_START_Y);
    CHECK_EQ_INT(fake_Bomb.draw_count, 0);
    fake_Bomb.state.running = true;
    Chain_RunDraw();
    CHECK_EQ_INT(fake_Bomb.draw_count, 1);
    M_TearDown();
}

TEST(the_draw_blinks_and_tints_through_the_border)
{
    M_SetUpAlive("draw_border", 0);
    Player_StartBorder();
    M_Frames(240);
    CHECK_EQ_INT(g_Player->state.timer.current, 300);
    Chain_RunDraw();
    CHECK(fake_Stage.tint == COLOR_ARGB(0x80, 0x30, 0x30, 0x30));
    CHECK(g_Player->vm.color == COLOR_ARGB(0xff, 0xff, 0x00, 0x00));
    M_TearDown();
}
