#include "th11/player/movement.h"

#include "th11/angle.h"
#include "th11/buttons.h"
#include "th11/game_time.h"
#include "th11/playfield.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"

#include <limits.h>
#include <string.h>

#define M_OPTION_LAYER 11
#define M_BULLET_ANM_SLOT 6
#define M_FOCUS_SCRIPT 0x4a
#define M_MODE_INPUT 0x400
#define M_OPTION_INTERRUPT_RESET 2
#define M_OPTION_INTERRUPT_COLLAPSE 3

static const int32_t m_OptionRows[2][PLAYER_OPTION_COUNT] = {
    { 0, 1, 3, 6, 10, 11, 13, 16 },
    { 0, 1, 3, 6, 10, 15, 21, 28 },
};

static const int32_t m_OptionScripts[] = { 20, 21, 22, 21, 34, 39 };

static const int32_t m_GlowScripts[] = { 23, 24, 25, 40, 41, 42 };

static const int32_t m_AliceScripts[9][PLAYER_OPTION_COUNT] = {
    { 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 0, 0 },
    { 2, 1, 0, 0, 0, 0, 0, 0 }, { 0, 8, 7, 0, 0, 0, 0, 0 },
    { 2, 1, 4, 3, 0, 0, 0, 0 }, { 0, 8, 7, 10, 9, 0, 0, 0 },
    { 2, 1, 4, 3, 6, 5, 0, 0 }, { 0, 8, 7, 10, 9, 12, 11, 0 },
    { 2, 1, 4, 3, 6, 5, 0, 0 },
};

static int32_t M_Add(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t M_Subtract(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t M_Multiply(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int32_t M_GetSelection(void)
{
    return g_Session->run.character * PARTNER_COUNT + g_Session->run.partner;
}

static PLAYER_POINT M_AddPoints(const PLAYER_POINT a, const PLAYER_POINT b)
{
    return (PLAYER_POINT) { M_Add(a.x, b.x), M_Add(a.y, b.y) };
}

static PLAYER_POINT M_GetPlace(
    const PLAYER_MOVEMENT *const movement, const int32_t row)
{
    const SHOT_OPTION_PLACE *const place = &movement->shot_type->options[row];
    return (PLAYER_POINT) {
        X87_Ftol((float)(place->x * 128.0)),
        X87_Ftol((float)(place->y * 128.0)),
    };
}

// Makes every option jump to its place on its next move.
static void M_JumpOptions(PLAYER_MOVEMENT *const movement)
{
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        movement->options[i].jump = true;
    }
}

static void M_PositionOption(
    const PLAYER_MOVEMENT *const movement, PLAYER_OPTION *const option)
{
    const PLAYER_POINT offset = option->offsets[movement->focused ? 1 : 0];
    option->target = M_AddPoints(movement->fixed_pos, offset);
    option->pos = option->target;
}

static ANM_ID M_Spawn(const ANM_SPAWN spawn, const int32_t script)
{
    return Anm_Spawn(spawn, PLAYER_ANM_SLOT, script, M_OPTION_LAYER);
}

static void M_PlaceVm(const ANM_ID id, const VEC3 pos)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        Anm_PlaceAt(vm, Playfield_ToScreen(pos));
    }
}

static void M_RefreshOptions(PLAYER_MOVEMENT *const movement)
{
    const int32_t selection = M_GetSelection();
    const int32_t power = g_Session->player.power;
    const int32_t count = power / g_Session->player.power_unit;
    if (power >= g_Session->player.power_max) {
        for (int32_t i = 0; i < count; i++) {
            PLAYER_OPTION *const option = &movement->options[i];
            Anm_Remove(&option->full_power_vm);
            option->full_power_vm =
                M_Spawn(ANM_SPAWN_PRIMARY_FRONT, m_GlowScripts[selection]);
        }
    } else {
        for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
            Anm_Interrupt(movement->options[i].full_power_vm, 1);
        }
    }
    if (movement->option_count == 0) {
        movement->aim_angle = Angle_Normalize(0.0f);
    }
    if (movement->option_count == count) {
        return;
    }
    const int32_t first =
        count == 0 ? 0 : m_OptionRows[selection == 3 ? 1 : 0][count - 1];
    int32_t i = 0;
    for (; i < count; i++) {
        PLAYER_OPTION *const option = &movement->options[i];
        option->pos = movement->fixed_pos;
        Anm_Remove(&option->vm);
        option->index = i;
        const int32_t row = first + i;
        int32_t script = m_OptionScripts[selection];
        if (selection == 2) {
            const SHOT_OPTION_PLACE *const places =
                movement->shot_type->options;
            option->polar[0] = (VEC2) { places[row].x, places[row].y };
            option->polar[1] =
                (VEC2) { places[row + 10].x, places[row + 10].y };
        } else {
            option->offsets[0] = M_GetPlace(movement, row);
            option->offsets[1] =
                M_GetPlace(movement, row + (selection == 3 ? 36 : 10));
        }
        if (selection == 0) {
            const double angle = i * (double)(float)MATH_TWO_PI / count
                - (double)(float)MATH_HALF_PI;
            option->angle = Angle_Normalize((float)angle);
        } else if (selection == 3) {
            script += m_AliceScripts[count][i];
        } else if (selection == 4) {
            option->offsets[1] = option->offsets[0];
            for (int32_t mode = 0; mode < 5; mode++) {
                option->offsets[mode + 2] =
                    M_GetPlace(movement, row + mode * 10);
            }
            script += movement->mode;
        }
        M_PositionOption(movement, option);
        if (selection == 4) {
            option->pos = movement->fixed_pos;
        }
        option->vm = M_Spawn(ANM_SPAWN_PRIMARY_BACK, script);
        option->active = true;
    }
    for (; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &movement->options[i];
        option->active = false;
        Anm_Interrupt(option->vm, 1);
    }
    movement->option_count = count;
    M_JumpOptions(movement);
}

static PLAYER_DIRECTION M_ReadDirection(const uint16_t word)
{
    if ((word & 0x50) == 0x50) {
        return PLAYER_DIRECTION_UP_LEFT;
    }
    if ((word & 0x60) == 0x60) {
        return PLAYER_DIRECTION_DOWN_LEFT;
    }
    if ((word & 0x90) == 0x90) {
        return PLAYER_DIRECTION_UP_RIGHT;
    }
    if ((word & 0xa0) == 0xa0) {
        return PLAYER_DIRECTION_DOWN_RIGHT;
    }
    if ((word & BUTTONS_MASK_down) != 0) {
        return PLAYER_DIRECTION_DOWN;
    }
    if ((word & BUTTONS_MASK_up) != 0) {
        return PLAYER_DIRECTION_UP;
    }
    if ((word & BUTTONS_MASK_left) != 0) {
        return PLAYER_DIRECTION_LEFT;
    }
    if ((word & BUTTONS_MASK_right) != 0) {
        return PLAYER_DIRECTION_RIGHT;
    }
    return PLAYER_DIRECTION_STILL;
}

static PLAYER_POINT M_GetStep(const PLAYER_MOVEMENT *const movement)
{
    if (movement->wrap == PLAYER_WRAP_LEFT) {
        return (PLAYER_POINT) { -150, 0 };
    }
    if (movement->wrap == PLAYER_WRAP_RIGHT) {
        return (PLAYER_POINT) { 150, 0 };
    }
    const int32_t speed =
        movement->focused ? movement->speed.focused : movement->speed.unfocused;
    const int32_t diagonal = movement->focused
        ? movement->speed.diagonal_focused
        : movement->speed.diagonal;
    const int32_t negative_speed = M_Subtract(0, speed);
    const int32_t negative_diagonal = M_Subtract(0, diagonal);
    switch (movement->direction) {
    case PLAYER_DIRECTION_UP:
        return (PLAYER_POINT) { 0, negative_speed };
    case PLAYER_DIRECTION_DOWN:
        return (PLAYER_POINT) { 0, speed };
    case PLAYER_DIRECTION_LEFT:
        return (PLAYER_POINT) { negative_speed, 0 };
    case PLAYER_DIRECTION_RIGHT:
        return (PLAYER_POINT) { speed, 0 };
    case PLAYER_DIRECTION_UP_LEFT:
        return (PLAYER_POINT) { negative_diagonal, negative_diagonal };
    case PLAYER_DIRECTION_UP_RIGHT:
        return (PLAYER_POINT) { diagonal, negative_diagonal };
    case PLAYER_DIRECTION_DOWN_LEFT:
        return (PLAYER_POINT) { negative_diagonal, diagonal };
    case PLAYER_DIRECTION_DOWN_RIGHT:
        return (PLAYER_POINT) { diagonal, diagonal };
    default:
        return (PLAYER_POINT) {};
    }
}

static void M_Lean(
    PLAYER_MOVEMENT *const movement, const int32_t dx, const bool alternate)
{
    const int32_t base = alternate ? 0x1a : 0;
    const int32_t previous = movement->previous_step.x;
    if (dx < 0 && previous >= 0) {
        Anm_ChangeScript(movement->primary, PLAYER_ANM_SLOT, base + 1);
    }
    if (dx > 0 && previous <= 0) {
        Anm_ChangeScript(movement->primary, PLAYER_ANM_SLOT, base + 3);
    }
    if (dx == 0 && previous < 0) {
        Anm_ChangeScript(movement->primary, PLAYER_ANM_SLOT, base + 2);
    }
    if (dx == 0 && previous > 0) {
        Anm_ChangeScript(movement->primary, PLAYER_ANM_SLOT, base + 4);
    }
}

static void M_UpdateWrap(
    PLAYER_MOVEMENT *const movement, const PLAYER_MOVEMENT_INPUT *const input)
{
    const PLAYER_WRAP_STATE state = movement->wrap;
    if (state == PLAYER_WRAP_NONE) {
        return;
    }
    if (state < PLAYER_WRAP_LEFT
        && ((input->word & (BUTTONS_MASK_shoot | BUTTONS_MASK_focus)) != 0
            || input->blocked || !input->enabled)) {
        goto cancel;
    }
    if (state == PLAYER_WRAP_LEFT_HELD || state == PLAYER_WRAP_RIGHT_HELD) {
        if (movement->direction == PLAYER_DIRECTION_STILL) {
            movement->wrap_frames = 1;
            movement->wrap = state == PLAYER_WRAP_LEFT_HELD
                ? PLAYER_WRAP_LEFT_READY
                : PLAYER_WRAP_RIGHT_READY;
            return;
        }
        const PLAYER_DIRECTION direction = state == PLAYER_WRAP_LEFT_HELD
            ? PLAYER_DIRECTION_LEFT
            : PLAYER_DIRECTION_RIGHT;
        if (movement->direction != direction) {
            movement->wrap = PLAYER_WRAP_NONE;
        }
    } else if (
        state == PLAYER_WRAP_LEFT_READY || state == PLAYER_WRAP_RIGHT_READY) {
        if (movement->wrap_frames > 8) {
            goto cancel;
        }
        const PLAYER_DIRECTION direction = state == PLAYER_WRAP_LEFT_READY
            ? PLAYER_DIRECTION_LEFT
            : PLAYER_DIRECTION_RIGHT;
        if (movement->direction == direction && !input->blocked
            && input->enabled) {
            const bool left = state == PLAYER_WRAP_LEFT_READY;
            movement->wrap = left ? PLAYER_WRAP_LEFT : PLAYER_WRAP_RIGHT;
            movement->wrap_frames = 0;
            Sound_PlayEffect(
                left ? SOUND_EFFECT_WARP_LEFT : SOUND_EFFECT_WARP_RIGHT);
            M_RefreshOptions(movement);
        }
    } else {
        if (state == PLAYER_WRAP_LEFT && movement->fixed_pos.x <= -0x6800) {
            movement->fixed_pos.x = M_Add(movement->fixed_pos.x, 0xd000);
            M_JumpOptions(movement);
        } else if (
            state == PLAYER_WRAP_RIGHT && movement->fixed_pos.x >= 0x6800) {
            movement->fixed_pos.x = M_Subtract(movement->fixed_pos.x, 0xd000);
            M_JumpOptions(movement);
        }
        if (movement->wrap_frames >= 45) {
            goto cancel;
        }
    }
    movement->wrap_frames = M_Add(movement->wrap_frames, 1);
    return;
cancel:
    movement->wrap = PLAYER_WRAP_NONE;
    movement->wrap_frames = 1;
}

static void M_ClampPosition(PLAYER_MOVEMENT *const movement)
{
    if (movement->wrap >= PLAYER_WRAP_LEFT) {
        return;
    }
    if (movement->fixed_pos.x < -0x5c00) {
        if (movement->wrap == PLAYER_WRAP_NONE && M_GetSelection() == 0) {
            movement->wrap = PLAYER_WRAP_LEFT_HELD;
            movement->wrap_frames = 0;
        }
        movement->fixed_pos.x = -0x5c00;
    } else if (movement->fixed_pos.x > 0x5c00) {
        if (movement->wrap == PLAYER_WRAP_NONE && M_GetSelection() == 0) {
            movement->wrap = PLAYER_WRAP_RIGHT_HELD;
            movement->wrap_frames = 0;
        }
        movement->fixed_pos.x = 0x5c00;
    }
    if (movement->fixed_pos.y < 0x1000) {
        movement->fixed_pos.y = 0x1000;
    } else if (movement->fixed_pos.y > 0xd800) {
        movement->fixed_pos.y = 0xd800;
    }
}

static void M_OrbitOption(
    const PLAYER_MOVEMENT *const movement, PLAYER_OPTION *const option)
{
    float x;
    float y;
    X87_SinCosScale(option->angle, movement->focused ? 24.0f : 64.0f, &x, &y);
    option->target.x =
        M_Subtract(movement->fixed_pos.x, X87_Ftol((float)(x * -128.0)));
    option->target.y =
        M_Subtract(movement->fixed_pos.y, X87_Ftol((float)(y * -128.0)));
    option->angle = Angle_Normalize(
        (float)(option->angle + (double)(float)MATH_PI_RATIO(1, 30)));
    if (option->target.x < -0x6600) {
        option->wrapped = true;
        option->jump = true;
        option->target.x = M_Add(option->target.x, 0xcc00);
    } else if (option->target.x > 0x6600) {
        option->wrapped = true;
        option->jump = true;
        option->target.x = M_Subtract(option->target.x, 0xcc00);
    } else {
        if (option->wrapped) {
            option->jump = true;
        }
        option->wrapped = false;
    }
}

static float M_GetAngleDifference(const float target, const float current)
{
    if (target - current > (double)(float)MATH_PI) {
        return (float)(target - (current + (double)(float)MATH_TWO_PI));
    }
    if (current - target > (double)(float)MATH_PI) {
        return (float)(target - (current - (double)(float)MATH_TWO_PI));
    }
    return target - current;
}

static void M_AimOption(
    PLAYER_MOVEMENT *const movement, PLAYER_OPTION *const option)
{
    if (option->index == 0 && !movement->focused
        && (Math_Abs(movement->velocity.x) > 0.001f
            || Math_Abs(movement->velocity.y) > 0.001f)) {
        const float target = X87_Atan2(
            movement->remembered_velocity.y, movement->remembered_velocity.x);
        const float magnitude = Math_Abs(
            Angle_Normalize(M_GetAngleDifference(target, movement->aim_angle)));
        if (magnitude < (double)(float)MATH_PI_RATIO(1, 16)) {
            movement->aim_angle = target;
        } else {
            const float difference = Angle_Normalize(
                M_GetAngleDifference(target, movement->aim_angle));
            const float absolute = Math_Abs(difference);
            const double divisor =
                absolute < (double)(float)MATH_QUARTER_PI ? 3.0 : 5.0;
            const float step = Angle_Normalize((float)(difference / divisor));
            movement->aim_angle = Angle_Normalize(movement->aim_angle + step);
        }
    }
    const VEC2 polar = option->polar[movement->focused ? 1 : 0];
    option->angle = Angle_Normalize(polar.x + movement->aim_angle);
    float x;
    float y;
    X87_SinCosScale(option->angle, polar.y, &x, &y);
    option->target.x =
        M_Subtract(movement->fixed_pos.x, X87_Ftol((float)(x * -128.0)));
    option->target.y =
        M_Subtract(movement->fixed_pos.y, X87_Ftol((float)(y * -128.0)));
}

static void M_MoveOptions(PLAYER_MOVEMENT *const movement, const bool collapse)
{
    if (collapse) {
        movement->collapse_frames = M_Add(movement->collapse_frames, 1);
    }
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &movement->options[i];
        if (!option->active) {
            continue;
        }
        if (!collapse) {
            option->target = M_AddPoints(
                movement->fixed_pos,
                option->offsets[movement->focused ? 1 : 0]);
            if (M_GetSelection() == 0) {
                M_OrbitOption(movement, option);
            } else if (M_GetSelection() == 2) {
                M_AimOption(movement, option);
            }
        } else {
            option->target = movement->fixed_pos;
            if (movement->collapse_frames >= 30) {
                option->active = false;
                Anm_Interrupt(option->vm, 1);
                Anm_Interrupt(option->full_power_vm, 1);
                movement->option_count = 0;
                continue;
            }
        }
        if (option->jump) {
            option->jump = false;
            option->pos = option->target;
        } else if (movement->option_ease >= 30) {
            const PLAYER_POINT step = {
                M_Multiply(
                    M_Subtract(option->target.x, option->pos.x),
                    movement->option_ease)
                    / 100,
                M_Multiply(
                    M_Subtract(option->target.y, option->pos.y),
                    movement->option_ease)
                    / 100,
            };
            option->pos = step.x != 0 || step.y != 0
                ? M_AddPoints(option->pos, step)
                : option->target;
        }
        const VEC3 pos = {
            (float)(option->pos.x * (1.0 / 128.0)),
            (float)(option->pos.y * (1.0 / 128.0)),
            0.0f,
        };
        M_PlaceVm(option->vm, pos);
        M_PlaceVm(option->full_power_vm, pos);
    }
}

RESULT Player_CreateMovement(
    PLAYER_MOVEMENT *const movement, const SHOT_TYPE *const shot_type,
    ANM_VM *const primary)
{
    memset(movement, 0, sizeof(*movement));
    FAIL_IF(
        shot_type == nullptr || primary == nullptr,
        "player movement needs a shot and animation");
    FAIL_IF(
        g_Session->run.character < 0
            || g_Session->run.character >= CHARACTER_COUNT
            || g_Session->run.partner < 0
            || g_Session->run.partner >= PARTNER_COUNT,
        "player choice is invalid");
    FAIL_IF(
        shot_type->power_levels < 0
            || shot_type->power_levels > PLAYER_OPTION_COUNT
            || shot_type->power_unit <= 0
            || shot_type->power_levels > INT32_MAX / shot_type->power_unit,
        "player power limits are invalid");
    MUST(Session_SetPowerLimits(
        shot_type->power_levels * shot_type->power_unit,
        shot_type->power_unit));
    movement->shot_type = shot_type;
    movement->primary = primary;
    movement->pos.y = 400.0f;
    movement->fixed_pos.y = 51200;
    movement->speed.unfocused = X87_Ftol((float)(shot_type->speed * 128.0));
    movement->speed.focused =
        X87_Ftol((float)(shot_type->speed_focused * 128.0));
    movement->speed.diagonal =
        X87_Ftol((float)(shot_type->speed_diagonal * 128.0));
    movement->speed.diagonal_focused =
        X87_Ftol((float)(shot_type->speed_diagonal_focused * 128.0));
    movement->option_ease = 30;
    return OK;
}

void Player_DestroyMovement(PLAYER_MOVEMENT *const movement)
{
    Anm_Remove(&movement->focus_vm);
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        Anm_Remove(&movement->options[i].vm);
        Anm_Remove(&movement->options[i].full_power_vm);
    }
    memset(movement, 0, sizeof(*movement));
}

bool Player_UpdateMovement(
    PLAYER_MOVEMENT *const movement, const PLAYER_MOVEMENT_INPUT *const input)
{
    movement->direction = M_ReadDirection(input->word);
    if (!input->enabled || input->age < 4) {
        movement->focused = false;
        movement->option_ease = 30;
    } else {
        movement->focused = (input->word & BUTTONS_MASK_focus) != 0;
    }
    if (movement->wrap < PLAYER_WRAP_LEFT) {
        if (movement->focused) {
            if (movement->focus_vm == 0) {
                movement->focus_vm = Anm_Spawn(
                    ANM_SPAWN_PRIMARY_BACK, M_BULLET_ANM_SLOT, M_FOCUS_SCRIPT,
                    M_OPTION_LAYER);
            }
        } else {
            Anm_Interrupt(movement->focus_vm, 1);
            movement->focus_vm = 0;
        }
    }
    PLAYER_POINT step = M_GetStep(movement);
    M_Lean(movement, step.x, input->alternate_animation);
    movement->previous_step = step;
    if (M_GetSelection() == 2) {
        if ((input->word & (BUTTONS_MASK_shoot | BUTTONS_MASK_focus)) == 0) {
            movement->moving_frames = M_Add(movement->moving_frames, 1);
            if (movement->moving_frames > 10) {
                step.x = M_Add(step.x, step.x);
                step.y = M_Add(step.y, step.y);
                const ANM_ID id = M_Spawn(ANM_SPAWN_PRIMARY_BACK, 0x13);
                ANM_VM *const vm = Anm_Find(id);
                if (vm != nullptr) {
                    if (Anm_GetFile(vm->file) != nullptr) {
                        Anm_SetSprite(vm, movement->primary->sprite);
                    }
                    Anm_PlaceAt(vm, Playfield_ToScreen(movement->pos));
                }
            }
        } else {
            movement->moving_frames = 0;
        }
    }
    const float speed = GameTime_GetSpeed();
    movement->velocity.x = step.x * speed;
    movement->velocity.y = step.y * speed;
    if (movement->direction != PLAYER_DIRECTION_STILL) {
        movement->remembered_velocity = movement->velocity;
    }
    movement->step.x = X87_Ftol(movement->velocity.x);
    movement->step.y = X87_Ftol(movement->velocity.y);
    movement->fixed_pos = M_AddPoints(movement->fixed_pos, movement->step);
    if (M_GetSelection() == 0) {
        M_UpdateWrap(movement, input);
    }
    bool attract = false;
    if (M_GetSelection() == 1) {
        if (movement->direction == PLAYER_DIRECTION_STILL
            && (input->word & (BUTTONS_MASK_shoot | BUTTONS_MASK_focus)) == 0) {
            movement->still_frames = M_Add(movement->still_frames, 1);
            attract = movement->still_frames > 10;
        } else {
            movement->still_frames = 0;
        }
    }
    M_ClampPosition(movement);
    Player_SetMovementPosition(movement, movement->fixed_pos);
    ANM_VM *const focus = Anm_Find(movement->focus_vm);
    if (focus == nullptr) {
        movement->focus_vm = 0;
    } else {
        Anm_PlaceAt(focus, Playfield_ToScreen(movement->pos));
    }
    if (M_GetSelection() == 4 && !input->blocked) {
        if ((input->pressed & M_MODE_INPUT) != 0) {
            movement->mode = M_Add(movement->mode, 1) % 5;
            for (int32_t i = 0; i < movement->option_count; i++) {
                PLAYER_OPTION *const option = &movement->options[i];
                Anm_Remove(&option->vm);
                option->vm =
                    M_Spawn(ANM_SPAWN_PRIMARY_BACK, 0x22 + movement->mode);
            }
        }
        for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
            PLAYER_OPTION *const option = &movement->options[i];
            option->offsets[1] = option->offsets[movement->mode + 2];
            option->offsets[0] = option->offsets[1];
        }
    }
    M_MoveOptions(movement, input->collapse_options);
    return attract;
}

void Player_SetMovementPosition(
    PLAYER_MOVEMENT *const movement, const PLAYER_POINT pos)
{
    movement->fixed_pos = pos;
    movement->pos.x = (float)(pos.x * (1.0 / 128.0));
    movement->pos.y = (float)(pos.y * (1.0 / 128.0));
}

void Player_PlaceMovement(PLAYER_MOVEMENT *const movement, const VEC3 pos)
{
    // The position is cut toward zero to 1/128 pixel.
    const PLAYER_POINT point = {
        .x = X87_Ftol((float)(pos.x * 128.0)),
        .y = X87_Ftol((float)(pos.y * 128.0)),
    };
    Player_SetMovementPosition(movement, point);
    M_JumpOptions(movement);
}

void Player_RestoreMovement(
    PLAYER_MOVEMENT *const movement, const PLAYER_POINT position,
    const bool focused, const int32_t mode)
{
    Player_SetMovementPosition(movement, position);
    movement->focused = focused;
    movement->mode = mode;
    if (mode != 0) {
        movement->option_count = 0;
        Player_RefreshOptions(movement);
        // Respawns the glows once more so the ANM ids keep their order.
        Player_RefreshOptions(movement);
    }
}

void Player_RefreshOptions(PLAYER_MOVEMENT *const movement)
{
    M_RefreshOptions(movement);
}

static void M_InterruptOptions(
    PLAYER_MOVEMENT *const movement, const int32_t interrupt)
{
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        Anm_Interrupt(movement->options[i].vm, interrupt);
        Anm_Interrupt(movement->options[i].full_power_vm, interrupt);
    }
    movement->collapse_frames = 0;
}

void Player_ResetOptions(PLAYER_MOVEMENT *const movement)
{
    M_InterruptOptions(movement, M_OPTION_INTERRUPT_RESET);
}

void Player_CollapseOptions(PLAYER_MOVEMENT *const movement)
{
    M_InterruptOptions(movement, M_OPTION_INTERRUPT_COLLAPSE);
}

void Player_ResetPreviousStep(PLAYER_MOVEMENT *const movement)
{
    memset(&movement->previous_step, 0, sizeof(movement->previous_step));
}
