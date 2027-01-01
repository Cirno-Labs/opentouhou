#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/angle.h"
#include "th11/anm.h"
#include "th11/buttons.h"
#include "th11/game_time.h"
#include "th11/player/movement.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define M_BULLET_SLOT 6
#define M_OPTION_LAYER 11

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const PLAYER_MOVEMENT_INPUT m_Input = { .age = 4, .enabled = true };

static const PLAYER_MOVEMENT m_Empty = {};

static const uint16_t m_Directions[] = {
    0, 0x10, 0x20, 0x40, 0x80, 0x50, 0x90, 0x60, 0xa0,
};

static const PLAYER_POINT m_Steps[] = {
    { 0, 0 },       { 0, -576 },   { 0, 576 },    { -576, 0 },  { 576, 0 },
    { -400, -400 }, { 400, -400 }, { -400, 400 }, { 400, 400 },
};

static const int32_t m_AliceRows[] = { 0, 1, 3, 6, 10, 15, 21, 28 };

static const int32_t m_Scripts[] = { 20, 21, 22, 21, 34, 39 };

static const int32_t m_Glows[] = { 23, 24, 25, 40, 41, 42 };

static const int32_t m_AliceLastScripts[] = { 0, 0, 1, 7, 3, 9, 5, 11, 0 };

static const char *const m_ShotFiles[] = {
    "pl00a.sht", "pl00b.sht", "pl00c.sht",
    "pl01a.sht", "pl01b.sht", "pl01c.sht",
};

static ANM_BUILDER m_Builder;
static SHOT_TYPE m_Shot;
static ANM_VM m_Primary;
static PLAYER_MOVEMENT m_Movement;
static char *m_Directory;

static void M_Select(const int32_t selection)
{
    Session_SetCharacter(selection / 3);
    Session_SetPartner(selection % 3);
}

static void M_ResetShot(const int32_t levels)
{
    memset(&m_Shot, 0, sizeof(m_Shot));
    m_Shot.speed = 4.5f;
    m_Shot.speed_focused = 2.0f;
    m_Shot.speed_diagonal = 3.125f;
    m_Shot.speed_diagonal_focused = 1.375f;
    m_Shot.power_levels = levels;
    m_Shot.power_unit = 20;
    for (int32_t i = 0; i < SHOT_OPTION_PLACE_COUNT; i++) {
        m_Shot.options[i] = (SHOT_OPTION_PLACE) { i + 0.25f, -i - 0.5f };
    }
}

static void M_PrepareAnm(void)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 16, 16, "@");
    AnmBuilder_AddSprite(anm, 0, 0, 0, 8, 8);
    AnmBuilder_AddSprite(anm, 1, 0, 0, 12, 12);
    for (int32_t i = 0; i <= 0x4a; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, script, 1, 1000, 0, nullptr, 0);
        const uint32_t interrupt = 1;
        AnmBuilder_Instr(anm, script, 64, 0, 0, &interrupt, 1);
        AnmBuilder_Instr(anm, script, 1, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
}

static void M_SetCamera(void)
{
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    Anm_ResetDrawState();
}

static void M_Begin(const int32_t selection, const int32_t levels)
{
    M_PrepareAnm();
    m_Directory = TestDir_Prepare("player-movement");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "player.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Session_Reset();
    M_Select(selection);
    Sound_Reset();
    GameTime_Resume();
    Random_Seed(123);
    Random_SeedEffects(456);
    Anm_Init(&g_HeapAllocator);
    M_SetCamera();
    CHECK(Result_Log(Anm_Load(PLAYER_ANM_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_BULLET_SLOT, "player.anm"), LOG_LEVEL_ERROR));
    M_ResetShot(levels);
    memset(&m_Primary, 0, sizeof(m_Primary));
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(Result_Log(
        Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary),
        LOG_LEVEL_ERROR));
}

static void M_End(void)
{
    Player_DestroyMovement(&m_Movement);
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Update(const uint16_t word)
{
    PLAYER_MOVEMENT_INPUT input = m_Input;
    input.word = word;
    Player_UpdateMovement(&m_Movement, &input);
}

static ANM_VM *M_GetVm(const ANM_ID id)
{
    ANM_VM *const vm = Anm_Find(id);
    CHECK(vm != nullptr);
    return vm;
}

static void M_CheckPoint(
    const PLAYER_POINT actual, const int32_t x, const int32_t y)
{
    CHECK_EQ_INT(actual.x, x);
    CHECK_EQ_INT(actual.y, y);
}

TEST(creation_owns_scaled_speeds_position_and_session_limits)
{
    M_Begin(1, 4);
    M_CheckPoint(m_Movement.fixed_pos, 0, 51200);
    CHECK(m_Movement.pos.y == 400.0f);
    CHECK_EQ_INT(m_Movement.speed.unfocused, 576);
    CHECK_EQ_INT(m_Movement.speed.focused, 256);
    CHECK_EQ_INT(m_Movement.speed.diagonal, 400);
    CHECK_EQ_INT(m_Movement.speed.diagonal_focused, 176);
    CHECK_EQ_INT(m_Movement.option_ease, 30);
    CHECK_EQ_INT(g_Session->player.power_max, 80);
    CHECK_EQ_INT(g_Session->player.power_unit, 20);
    CHECK(m_Movement.shot_type == &m_Shot);
    CHECK(m_Movement.primary == &m_Primary);
    M_End();
}

TEST(failed_creation_leaves_empty_state_and_preserves_prior_session_limits)
{
    Session_Reset();
    CHECK(IS_OK(Session_SetPowerLimits(123, 7)));
    SHOT_TYPE shot = { .power_levels = 4, .power_unit = 20 };
    ANM_VM primary = {};
    PLAYER_MOVEMENT movement;
    memset(&movement, 0xa5, sizeof(movement));
    CHECK(!IS_OK(Player_CreateMovement(&movement, nullptr, &primary)));
    CHECK(memcmp(&movement, &m_Empty, sizeof(movement)) == 0);
    CHECK(!IS_OK(Player_CreateMovement(&movement, &shot, nullptr)));
    Session_SetPartner(3);
    CHECK(!IS_OK(Player_CreateMovement(&movement, &shot, &primary)));
    Session_SetPartner(0);
    shot.power_unit = 0;
    CHECK(!IS_OK(Player_CreateMovement(&movement, &shot, &primary)));
    shot.power_unit = INT32_MAX;
    CHECK(!IS_OK(Player_CreateMovement(&movement, &shot, &primary)));
    CHECK_EQ_INT(g_Session->player.power_max, 123);
    CHECK_EQ_INT(g_Session->player.power_unit, 7);
    CHECK(memcmp(&movement, &m_Empty, sizeof(movement)) == 0);
    Player_DestroyMovement(&movement);
}

TEST(direction_precedence_matches_all_nine_steps_and_opposed_keys)
{
    M_Begin(1, 4);
    for (int32_t direction = 0; direction < 9; direction++) {
        Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 0, 25600 });
        M_Update(m_Directions[direction]);
        CHECK_EQ_INT(m_Movement.direction, direction);
        M_CheckPoint(
            m_Movement.step, m_Steps[direction].x, m_Steps[direction].y);
    }
    M_Update(0xf0);
    CHECK_EQ_INT(m_Movement.direction, PLAYER_DIRECTION_UP_LEFT);
    M_Update(0x30);
    CHECK_EQ_INT(m_Movement.direction, PLAYER_DIRECTION_DOWN);
    M_Update(0xc0);
    CHECK_EQ_INT(m_Movement.direction, PLAYER_DIRECTION_LEFT);
    M_End();
}

TEST(fractional_speed_truncates_signed_steps_and_clamps_both_axes)
{
    M_Begin(1, 4);
    GameTime_SlowDown(0.333f);
    M_Update(BUTTONS_MASK_left);
    CHECK_EQ_INT(m_Movement.step.x, -191);
    CHECK(m_Movement.velocity.x == -576.0f * 0.333f);
    CHECK(m_Movement.remembered_velocity.x == m_Movement.velocity.x);
    M_Update(0);
    CHECK(m_Movement.remembered_velocity.x == -576.0f * 0.333f);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { -30000, 0 });
    M_Update(BUTTONS_MASK_up | BUTTONS_MASK_left);
    M_CheckPoint(m_Movement.fixed_pos, -0x5c00, 0x1000);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 30000, 60000 });
    M_Update(BUTTONS_MASK_down | BUTTONS_MASK_right);
    M_CheckPoint(m_Movement.fixed_pos, 0x5c00, 0xd800);
    M_End();
}

TEST(focus_requires_four_frames_and_an_enabled_host)
{
    M_Begin(1, 4);
    PLAYER_MOVEMENT_INPUT input = m_Input;
    input.word = BUTTONS_MASK_focus | BUTTONS_MASK_right;
    input.age = 3;
    Player_UpdateMovement(&m_Movement, &input);
    CHECK(!m_Movement.focused);
    CHECK_EQ_INT(m_Movement.focus_vm, 0);
    input.age = 4;
    Player_UpdateMovement(&m_Movement, &input);
    CHECK(m_Movement.focused);
    CHECK_EQ_INT(m_Movement.step.x, 256);
    const ANM_ID marker = m_Movement.focus_vm;
    ANM_VM *const vm = M_GetVm(marker);
    CHECK_EQ_INT(vm->script_index, 0x4a);
    CHECK_EQ_INT(vm->layer, M_OPTION_LAYER);
    CHECK(vm->pos_offset.x == m_Movement.pos.x + 224.0f);
    CHECK(vm->pos_offset.y == m_Movement.pos.y + 16.0f);
    input.enabled = false;
    Player_UpdateMovement(&m_Movement, &input);
    CHECK(!m_Movement.focused);
    CHECK_EQ_INT(m_Movement.focus_vm, 0);
    CHECK_EQ_INT(vm->pending_interrupt, 1);
    M_End();
}

TEST(lean_transitions_use_regular_and_alternate_scripts_without_resetting_color)
{
    M_Begin(1, 4);
    m_Primary.color = COLOR_ARGB(0xff, 0x12, 0x34, 0x56);
    M_Update(BUTTONS_MASK_left);
    CHECK_EQ_INT(m_Primary.script_index, 1);
    CHECK_EQ_INT(m_Primary.color, COLOR_ARGB(0xff, 0x12, 0x34, 0x56));
    M_Update(0);
    CHECK_EQ_INT(m_Primary.script_index, 2);
    PLAYER_MOVEMENT_INPUT input = m_Input;
    input.word = BUTTONS_MASK_right;
    input.alternate_animation = true;
    Player_UpdateMovement(&m_Movement, &input);
    CHECK_EQ_INT(m_Primary.script_index, 0x1d);
    input.word = 0;
    Player_UpdateMovement(&m_Movement, &input);
    CHECK_EQ_INT(m_Primary.script_index, 0x1e);
    M_End();
}

TEST(yukari_wrap_uses_release_press_timing_and_preserves_unclamped_y)
{
    M_Begin(0, 4);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { -0x5c00, 51200 });
    M_Update(BUTTONS_MASK_left);
    CHECK_EQ_INT(m_Movement.wrap, PLAYER_WRAP_LEFT_HELD);
    M_Update(0);
    CHECK_EQ_INT(m_Movement.wrap, PLAYER_WRAP_LEFT_READY);
    CHECK_EQ_INT(m_Movement.wrap_frames, 1);
    M_Update(BUTTONS_MASK_left);
    CHECK_EQ_INT(m_Movement.wrap, PLAYER_WRAP_LEFT);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_WARP_LEFT);
    CHECK_EQ_INT(m_Movement.step.x, -576);
    Player_SetMovementPosition(
        &m_Movement, (PLAYER_POINT) { -0x6800 + 100, 64000 });
    M_Update(0);
    M_CheckPoint(m_Movement.fixed_pos, 0x6800 - 50, 64000);
    CHECK_EQ_INT(m_Movement.step.x, -150);
    PLAYER_MOVEMENT_INPUT input = m_Input;
    input.blocked = true;
    input.enabled = false;
    input.word = BUTTONS_MASK_focus | BUTTONS_MASK_shoot;
    Player_UpdateMovement(&m_Movement, &input);
    CHECK_EQ_INT(m_Movement.wrap, PLAYER_WRAP_LEFT);
    for (int32_t i = 0; i < 50; i++) {
        Player_UpdateMovement(&m_Movement, &input);
    }
    CHECK_EQ_INT(m_Movement.wrap, PLAYER_WRAP_NONE);
    CHECK_EQ_INT(m_Movement.fixed_pos.y, 0xd800);
    M_End();
}

TEST(right_wrap_has_its_own_sound_and_ready_window_expires)
{
    M_Begin(0, 4);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 0x5c00, 51200 });
    M_Update(BUTTONS_MASK_right);
    M_Update(0);
    for (int32_t i = 0; i < 9; i++) {
        M_Update(0);
    }
    CHECK_EQ_INT(m_Movement.wrap, PLAYER_WRAP_NONE);
    M_Update(BUTTONS_MASK_right);
    M_Update(0);
    M_Update(BUTTONS_MASK_right);
    CHECK_EQ_INT(m_Movement.wrap, PLAYER_WRAP_RIGHT);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_WARP_RIGHT);
    Player_SetMovementPosition(
        &m_Movement, (PLAYER_POINT) { 0x6800 - 100, 51200 });
    M_Update(0);
    CHECK_EQ_INT(m_Movement.fixed_pos.x, -0x6800 + 50);
    M_End();
}

TEST(suika_reports_attraction_after_ten_still_frames_even_while_blocked)
{
    M_Begin(1, 4);
    PLAYER_MOVEMENT_INPUT input = m_Input;
    input.blocked = true;
    for (int32_t i = 0; i < 10; i++) {
        CHECK(!Player_UpdateMovement(&m_Movement, &input));
    }
    CHECK(Player_UpdateMovement(&m_Movement, &input));
    CHECK(Player_UpdateMovement(&m_Movement, &input));
    input.word = BUTTONS_MASK_shoot;
    CHECK(!Player_UpdateMovement(&m_Movement, &input));
    CHECK_EQ_INT(m_Movement.still_frames, 0);
    input.word = BUTTONS_MASK_right;
    CHECK(!Player_UpdateMovement(&m_Movement, &input));
    M_End();
}

TEST(aya_dash_starts_on_frame_eleven_and_uses_the_pre_move_sprite_and_position)
{
    M_Begin(2, 4);
    for (int32_t i = 0; i < 10; i++) {
        M_Update(BUTTONS_MASK_right);
    }
    CHECK_EQ_INT(m_Movement.step.x, 576);
    const VEC3 before = m_Movement.pos;
    Anm_SetSprite(&m_Primary, 1);
    M_Update(BUTTONS_MASK_right);
    CHECK_EQ_INT(m_Movement.step.x, 1152);
    Anm_UpdatePrimary();
    ANM_VM *const image = Anm_GetLayer(M_OPTION_LAYER);
    CHECK(image != nullptr);
    CHECK_EQ_INT(image->script_index, 0x13);
    CHECK_EQ_INT(image->sprite, 1);
    CHECK(image->pos_offset.x == before.x + 224.0f);
    CHECK(image->pos_offset.y == before.y + 16.0f);
    M_Update(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(m_Movement.moving_frames, 0);
    M_End();
}

TEST(aya_also_emits_afterimages_after_ten_idle_frames)
{
    M_Begin(2, 4);
    for (int32_t i = 0; i < 11; i++) {
        M_Update(0);
    }
    Anm_UpdatePrimary();
    ANM_VM *const image = Anm_GetLayer(M_OPTION_LAYER);
    CHECK(image != nullptr);
    CHECK_EQ_INT(image->script_index, 0x13);
    M_CheckPoint(m_Movement.step, 0, 0);
    M_End();
}

TEST(all_six_option_layouts_use_their_own_offsets_and_scripts)
{
    for (int32_t selection = 0; selection < 6; selection++) {
        const int32_t levels = selection == 3 ? 8 : 4;
        M_Begin(selection, levels);
        for (int32_t count = 1; count <= levels; count++) {
            Session_SetPower(count * 20);
            Player_RefreshOptions(&m_Movement);
            CHECK_EQ_INT(m_Movement.option_count, count);
            const int32_t first = m_AliceRows[count - 1];
            for (int32_t i = 0; i < count; i++) {
                const PLAYER_OPTION *const option = &m_Movement.options[i];
                CHECK(option->active);
                CHECK(option->jump);
                CHECK_EQ_INT(option->index, i);
                int32_t script = m_Scripts[selection];
                if (selection == 3 && i == count - 1) {
                    script += m_AliceLastScripts[count];
                }
                ANM_VM *const vm = M_GetVm(option->vm);
                if (selection != 3 || i == count - 1) {
                    CHECK_EQ_INT(vm->script_index, script);
                }
                if (selection == 2) {
                    CHECK(option->polar[0].x == m_Shot.options[first + i].x);
                    CHECK(
                        option->polar[1].y == m_Shot.options[first + i + 10].y);
                } else {
                    const int32_t focus_row = selection == 4
                        ? first + i
                        : first + i + (selection == 3 ? 36 : 10);
                    CHECK_EQ_INT(option->offsets[0].x, (first + i) * 128 + 32);
                    CHECK_EQ_INT(option->offsets[1].y, -focus_row * 128 - 64);
                }
            }
        }
        M_End();
    }
}

TEST(non_alice_eight_option_rows_keep_the_ordinary_compiled_layout)
{
    M_Begin(1, 8);
    Session_SetPower(160);
    Player_RefreshOptions(&m_Movement);
    CHECK_EQ_INT(m_Movement.option_count, 8);
    CHECK_EQ_INT(m_Movement.options[0].offsets[0].x, 16 * 128 + 32);
    CHECK_EQ_INT(m_Movement.options[7].offsets[0].x, 23 * 128 + 32);
    M_End();
}

TEST(full_power_glows_refresh_before_the_same_count_return)
{
    M_Begin(1, 4);
    Session_SetPower(80);
    Player_RefreshOptions(&m_Movement);
    const ANM_ID option = m_Movement.options[0].vm;
    const ANM_ID glow = m_Movement.options[0].full_power_vm;
    ANM_VM *const old = M_GetVm(glow);
    CHECK_EQ_INT(old->script_index, m_Glows[1]);
    Player_RefreshOptions(&m_Movement);
    CHECK_EQ_INT(m_Movement.options[0].vm, option);
    CHECK(m_Movement.options[0].full_power_vm != glow);
    CHECK(old->removing);
    Session_SetPower(79);
    const ANM_ID current = m_Movement.options[0].full_power_vm;
    Player_RefreshOptions(&m_Movement);
    CHECK_EQ_INT(M_GetVm(current)->pending_interrupt, 1);
    CHECK(!m_Movement.options[3].active);
    M_End();
}

TEST(patchouli_modes_use_all_five_coordinate_sets_and_obey_dialogue_gate)
{
    M_Begin(4, 4);
    Session_SetPower(20);
    Player_RefreshOptions(&m_Movement);
    PLAYER_MOVEMENT_INPUT input = m_Input;
    input.pressed = 0x400;
    for (int32_t i = 1; i <= 5; i++) {
        Player_UpdateMovement(&m_Movement, &input);
        const int32_t mode = i % 5;
        CHECK_EQ_INT(m_Movement.mode, mode);
        CHECK_EQ_INT(
            M_GetVm(m_Movement.options[0].vm)->script_index, 34 + mode);
        CHECK_EQ_INT(m_Movement.options[0].offsets[0].x, mode * 10 * 128 + 32);
        CHECK_EQ_INT(m_Movement.options[7].offsets[0].x, 0);
    }
    const ANM_ID vm = m_Movement.options[0].vm;
    input.blocked = true;
    Player_UpdateMovement(&m_Movement, &input);
    CHECK_EQ_INT(m_Movement.mode, 0);
    CHECK_EQ_INT(m_Movement.options[0].vm, vm);
    M_End();
}

TEST(options_jump_then_ease_and_collapse_on_the_thirtieth_frame)
{
    M_Begin(1, 4);
    Session_SetPower(20);
    Player_RefreshOptions(&m_Movement);
    M_Update(BUTTONS_MASK_right);
    CHECK(!m_Movement.options[0].jump);
    M_CheckPoint(m_Movement.options[0].pos, 608, 51136);
    M_Update(BUTTONS_MASK_right);
    CHECK_EQ_INT(m_Movement.options[0].pos.x, 608 + 172);
    PLAYER_MOVEMENT_INPUT input = m_Input;
    input.collapse_options = true;
    for (int32_t i = 0; i < 29; i++) {
        Player_UpdateMovement(&m_Movement, &input);
    }
    CHECK(m_Movement.options[0].active);
    const ANM_ID id = m_Movement.options[0].vm;
    Player_UpdateMovement(&m_Movement, &input);
    CHECK(!m_Movement.options[0].active);
    CHECK_EQ_INT(m_Movement.option_count, 0);
    CHECK_EQ_INT(M_GetVm(id)->pending_interrupt, 1);
    Player_ResetOptions(&m_Movement);
    CHECK_EQ_INT(m_Movement.collapse_frames, 0);
    CHECK_EQ_INT(M_GetVm(id)->pending_interrupt, 2);
    m_Movement.collapse_frames = 5;
    Player_CollapseOptions(&m_Movement);
    CHECK_EQ_INT(m_Movement.collapse_frames, 0);
    CHECK_EQ_INT(M_GetVm(id)->pending_interrupt, 3);
    M_End();
}

TEST(yukari_orbit_uses_focus_radius_and_jumps_across_its_wrap_boundary)
{
    M_Begin(0, 4);
    Session_SetPower(20);
    Player_RefreshOptions(&m_Movement);
    M_Update(BUTTONS_MASK_focus);
    CHECK_EQ_INT(m_Movement.options[0].target.y, 51200 - 24 * 128);
    Player_SetMovementPosition(
        &m_Movement, (PLAYER_POINT) { 184 * 128, 51200 });
    for (int32_t i = 0; i < 16; i++) {
        M_Update(0);
    }
    CHECK(m_Movement.options[0].wrapped);
    CHECK(m_Movement.options[0].target.x < 0);
    M_CheckPoint(
        m_Movement.options[0].pos, m_Movement.options[0].target.x,
        m_Movement.options[0].target.y);
    M_End();
}

TEST(aya_aim_turns_from_remembered_motion_then_holds_while_idle)
{
    M_Begin(2, 4);
    m_Shot.options[0] = (SHOT_OPTION_PLACE) { 0, 32 };
    m_Shot.options[10] = (SHOT_OPTION_PLACE) { (float)MATH_HALF_PI, 16 };
    Session_SetPower(20);
    Player_RefreshOptions(&m_Movement);
    M_Update(BUTTONS_MASK_left | BUTTONS_MASK_shoot);
    CHECK(m_Movement.aim_angle == (float)((float)MATH_PI / 5.0));
    const float first = m_Movement.aim_angle;
    M_Update(0);
    CHECK(m_Movement.aim_angle == first);
    CHECK(m_Movement.remembered_velocity.x < 0);
    for (int32_t i = 0; i < 20; i++) {
        M_Update(BUTTONS_MASK_left | BUTTONS_MASK_shoot);
    }
    CHECK(m_Movement.aim_angle == (float)MATH_PI);
    const float angle = m_Movement.aim_angle;
    M_Update(BUTTONS_MASK_focus);
    CHECK(m_Movement.aim_angle == angle);
    CHECK(
        m_Movement.options[0].angle
        == Angle_AddNormalizeWide((float)MATH_HALF_PI + angle, 0));
    M_End();
}

TEST(ring_option_angles_round_each_step_to_float)
{
    M_Begin(0, 4);
    Session_SetPower(80);
    Player_RefreshOptions(&m_Movement);
    CHECK_EQ_INT(m_Movement.option_count, 4);
    const float step = 3 * MATH_TWO_PI / 4 - MATH_HALF_PI;
    const double half = MATH_HALF_PI;
    CHECK(step != (float)(3 * (double)MATH_TWO_PI / 4 - half));
    CHECK(m_Movement.options[3].angle == Angle_Normalize(step));
    M_End();
}

TEST(aya_idle_option_normalization_preserves_negative_zero_angle)
{
    M_Begin(2, 4);
    m_Shot.options[0].x = -0.0f;
    m_Shot.options[10].x = -0.0f;
    Session_SetPower(20);
    Player_RefreshOptions(&m_Movement);
    m_Movement.aim_angle = -0.0f;
    M_Update(0);
    uint32_t bits;
    memcpy(&bits, &m_Movement.options[0].angle, sizeof(bits));
    CHECK_EQ_INT(bits, 0x80000000u);
    M_Update(BUTTONS_MASK_focus);
    memcpy(&bits, &m_Movement.options[0].angle, sizeof(bits));
    CHECK_EQ_INT(bits, 0x80000000u);
    m_Movement.aim_angle = 0.0f;
    M_Update(0);
    memcpy(&bits, &m_Movement.options[0].angle, sizeof(bits));
    CHECK_EQ_INT(bits, 0);
    M_End();
}

TEST(destruction_releases_owned_ids_and_preserves_borrowed_resources)
{
    M_Begin(1, 4);
    Session_SetPower(80);
    Player_RefreshOptions(&m_Movement);
    M_Update(BUTTONS_MASK_focus);
    const ANM_ID marker = m_Movement.focus_vm;
    const ANM_ID option = m_Movement.options[0].vm;
    const ANM_ID glow = m_Movement.options[0].full_power_vm;
    const ANM_VM primary = m_Primary;
    Player_DestroyMovement(&m_Movement);
    CHECK(memcmp(&m_Movement, &m_Empty, sizeof(m_Movement)) == 0);
    CHECK(M_GetVm(marker)->removing);
    CHECK(M_GetVm(option)->removing);
    CHECK(M_GetVm(glow)->removing);
    CHECK(memcmp(&m_Primary, &primary, sizeof(primary)) == 0);
    CHECK(Anm_GetFile(PLAYER_ANM_SLOT) != nullptr);
    Player_DestroyMovement(&m_Movement);
    M_End();
}

static bool M_WasDrawn(const ANM_VM *const vm)
{
    for (const ANM_VM *part = vm; part != nullptr; part = part->next_child) {
        for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
            if ((GfxRecorder_QuadId(i) >> 32)
                == part->presentation_generation) {
                return true;
            }
        }
    }
    return false;
}

static void M_RunRetail(const int32_t selection)
{
    READER probe;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&probe), LOG_LEVEL_ERROR));
    Reader_Close(&probe);
    GfxRecorder_Start();
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    Session_Reset();
    M_Select(selection);
    Sound_Reset();
    GameTime_Resume();
    Random_Seed(123);
    Random_SeedEffects(456);
    Anm_Init(&g_HeapAllocator);
    M_SetCamera();
    CHECK(Result_Log(
        Anm_Load(PLAYER_ANM_SLOT, selection < 3 ? "pl00.anm" : "pl01.anm"),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_BULLET_SLOT, "bullet.anm"), LOG_LEVEL_ERROR));
    SHOT_TYPE shot;
    CHECK(Result_Log(
        Player_LoadShotType(m_ShotFiles[selection], &shot), LOG_LEVEL_ERROR));
    ANM_VM primary = {};
    Anm_StartScript(&primary, PLAYER_ANM_SLOT, 0);
    PLAYER_MOVEMENT movement;
    CHECK(Result_Log(
        Player_CreateMovement(&movement, &shot, &primary), LOG_LEVEL_ERROR));
    int32_t samples = 0;
    bool drew_afterimage = false;
    for (int32_t count = 0; count <= shot.power_levels; count++) {
        Session_SetPower(count * shot.power_unit);
        Player_RefreshOptions(&movement);
        CHECK_EQ_INT(movement.option_count, count);
        for (int32_t focus = 0; focus < 2; focus++) {
            Player_SetMovementPosition(&movement, (PLAYER_POINT) { 0, 25600 });
            bool drew_options[PLAYER_OPTION_COUNT] = {};
            PLAYER_MOVEMENT_INPUT input = m_Input;
            input.word =
                BUTTONS_MASK_right | (focus != 0 ? BUTTONS_MASK_focus : 0);
            for (int32_t frame = 0; frame < 16; frame++) {
                input.pressed = selection == 4 ? 0x400 : 0;
                Player_UpdateMovement(&movement, &input);
                Anm_Step(&primary);
                Anm_UpdatePrimary();
                Gfx_BeginTick((GFX_COLOR) {});
                Render_Select(RENDER_STAGE_PLAY_AREA);
                for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
                    Anm_DrawLayer(layer, Render_GetDraw());
                }
                Gfx_EndTick();
                for (int32_t i = 0; i < count; i++) {
                    drew_options[i] |=
                        M_WasDrawn(Anm_Find(movement.options[i].vm));
                }
                if (selection == 2 && count == 0 && focus == 0 && frame >= 10) {
                    bool found = false;
                    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
                        for (const ANM_VM *vm = Anm_GetLayer(layer);
                             vm != nullptr; vm = vm->next_in_layer) {
                            if (vm->script_file == PLAYER_ANM_SLOT
                                && vm->script_index == 0x13) {
                                found = true;
                                drew_afterimage |= M_WasDrawn(vm);
                            }
                        }
                    }
                    CHECK(found);
                }
                samples++;
            }
            for (int32_t i = 0; i < count; i++) {
                CHECK(drew_options[i]);
            }
        }
    }
    if (selection == 2) {
        CHECK(drew_afterimage);
    }
    printf(
        "%s: %d power levels, %d movement/draw samples\n",
        m_ShotFiles[selection], shot.power_levels + 1, samples);
    Player_DestroyMovement(&movement);
    Player_FreeShotType(&shot);
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
}

TEST(retail_yukari_options_move_and_draw_at_every_power_level)
{
    M_RunRetail(0);
}

TEST(retail_suika_options_move_and_draw_at_every_power_level)
{
    M_RunRetail(1);
}

TEST(retail_aya_options_move_and_draw_at_every_power_level)
{
    M_RunRetail(2);
}

TEST(retail_alice_options_move_and_draw_at_every_power_level)
{
    M_RunRetail(3);
}

TEST(retail_patchouli_options_move_and_draw_at_every_power_level)
{
    M_RunRetail(4);
}

TEST(retail_nitori_options_move_and_draw_at_every_power_level)
{
    M_RunRetail(5);
}
