#include "th07/anm.h"
#include "th07/bomb.h"
#include "th07/game_time.h"
#include "th07/item_pool.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_STAR_COUNT 8
#define M_STAR_FIRST_SCRIPT 0x405
#define M_MILKY_WAY_STARS 24
#define M_MILKY_WAY_TRAIL 8
#define M_LASER_COUNT 3
#define M_LASER_BOXES 6
#define M_LASER_FIRST_SCRIPT 0x40c
#define M_SPARK_SPRITES 4
#define M_SPARK_FIRST_SCRIPT 0x408

// Places one drawing pass of the focused Marisa A stars.
typedef struct {
    int32_t trail; // -1 for the star itself
    float z;
    float scale;
} M_STAR_PASS;

static const M_STAR_PASS m_StarPasses[] = {
    { -1, 0.3f, 3.2f },
    { 3, 0.32f, 2.2f },
    { 7, 0.34f, 1.3f },
};

// Sends eight stars out from the player. Their boxes act two frames in
// three.
static void M_MarisaA(BOMB *const bomb)
{
    if (Bomb_EndIfOver(bomb)) {
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 200;
        bomb->invulnerable_frames = 250;
        for (int32_t i = 0; i < M_STAR_COUNT; i++) {
            BOMB_PART *const star = &bomb->parts[i];
            Anm_StartScriptAtOrigin(&star->vms[0], i % 3 + M_STAR_FIRST_SCRIPT);
            star->pos = bomb->player_pos;
            const float angle = (float)i * MATH_TWO_PI / 8.0f;
            X87_SinCosScale(angle, 2.0f, &star->velocity.x, &star->velocity.y);
            star->velocity.z = 0.0f;
        }
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
        ScreenEffect_Shake(120, 4, 1);
        Bomb_SetDrain(bomb, 8000, 0.3f);
    } else {
        for (int32_t i = 0; i < M_STAR_COUNT; i++) {
            BOMB_PART *const star = &bomb->parts[i];
            star->pos = Vec3_Add(
                star->pos, Vec3_Scale(star->velocity, GameTime_GetSpeed()));
            if (Timer_HasTicked(&bomb->timer) && bomb->timer.current % 3 != 0) {
                BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
                Bomb_AddClearCircle(star->pos, 96.0f, 0.0f, 0, ITEM_STAR);
                box->size.x = 128.0f;
                box->size.y = 128.0f;
                box->pos = star->pos;
                box->damage = 8;
            }
            Anm_Step(&star->vms[0]);
        }
    }
    Bomb_FinishFrame(bomb);
}

static float M_MilkyWayAngle(void)
{
    return Random_F32() * MATH_PI_RATIO(1, 8) - MATH_PI_RATIO(1, 16)
        - MATH_HALF_PI;
}

static void M_LaunchMilkyWayStar(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const star = &bomb->parts[i];
    Anm_StartScriptAtOrigin(&star->vms[0], i % 3 + M_STAR_FIRST_SCRIPT);
    star->pos = bomb->player_pos;
    for (int32_t k = 0; k < M_MILKY_WAY_TRAIL; k++) {
        star->trail[k] = bomb->player_pos;
    }
    star->state = BOMB_PART_FLYING;
    float angle = M_MilkyWayAngle();
    X87_SinCosScale(angle, -5.0f, &star->velocity.x, &star->velocity.y);
    star->velocity.z = 0.0f;
    angle = M_MilkyWayAngle();
    X87_SinCosScale(angle, 0.24f, &star->acceleration.x, &star->acceleration.y);
    star->acceleration.z = 0.0f;
    Sound_PlayEffect(SOUND_EFFECT_SHOT_0);
    ScreenEffect_Shake(120, 4, 1);
    bomb->damage_boxes[i].damage_dealt = 0;
}

// Launches a star every 6 frames, 24 in all, that falls back and then
// rises off the top, and slows the player. A star's box stops after 80
// damage; its clear circle stays.
static void M_MarisaAFocused(BOMB *const bomb)
{
    TIMER *const timer = &bomb->timer;
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 260;
        bomb->invulnerable_frames = 310;
        for (int32_t i = 0; i < M_MILKY_WAY_STARS; i++) {
            bomb->parts[i].state = BOMB_PART_FREE;
        }
        Bomb_SetDrain(bomb, 9000, 0.33f);
        bomb->speed_scale = 0.4f;
    }
    if (Timer_HasTicked(timer) && timer->current % 6 == 0) {
        const int32_t i = timer->current / 6;
        if (i < M_MILKY_WAY_STARS) {
            M_LaunchMilkyWayStar(bomb, i);
        }
    }
    for (int32_t i = 0; i < M_MILKY_WAY_STARS; i++) {
        BOMB_PART *const star = &bomb->parts[i];
        BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
        if (star->state == BOMB_PART_FREE) {
            continue;
        }
        for (int32_t k = M_MILKY_WAY_TRAIL - 1; k > 0; k--) {
            star->trail[k] = star->trail[k - 1];
        }
        star->trail[0] = star->pos;
        star->pos = Vec3_Add(
            star->pos, Vec3_Scale(star->velocity, GameTime_GetSpeed()));
        star->velocity = Vec3_Add(
            star->velocity,
            Vec3_Scale(star->acceleration, GameTime_GetSpeed()));
        if (star->pos.y < -256.0f) {
            star->state = BOMB_PART_FREE;
        }
        Bomb_AddClearCircle(star->pos, 96.0f, 0.0f, 0, ITEM_STAR);
        if (box->damage_dealt < 80) {
            box->size.x = 128.0f;
            box->size.y = 128.0f;
            box->pos = star->pos;
            box->damage = 12;
        }
        Anm_Step(&star->vms[0]);
    }
    Bomb_FinishFrame(bomb);
}

// Turns three lasers around the player, one way when the bomb started left
// of the center and the other way otherwise, faster as the bomb runs, and
// slows the player. Each laser carries six boxes along its sprite.
// Places vm half its sprite's height along angle from origin. The CRT's
// cosf and sinf leave their result unrounded for the first multiply.
static void M_PlaceAlong(ANM_VM *const vm, const VEC3 origin, const float angle)
{
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale2(angle, vm->sprite_data->height, vm->scale_y, &x, &y);
    vm->pos = origin;
    vm->pos.x += x / 2.0f;
    vm->pos.y += y / 2.0f;
}

static void M_MarisaB(BOMB *const bomb)
{
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        bomb->start_pos = bomb->player_pos;
        Bomb_ShowName();
        bomb->duration = 300;
        bomb->invulnerable_frames = 300;
        for (int32_t i = 0; i < M_LASER_COUNT; i++) {
            BOMB_PART *const laser = &bomb->parts[i];
            Anm_StartScriptAtOrigin(&laser->vms[0], i + M_LASER_FIRST_SCRIPT);
            laser->pos = bomb->player_pos;
            laser->laser_angle = (float)i * MATH_TWO_PI / 3.0f - MATH_HALF_PI;
        }
        Sound_PlayEffect(SOUND_EFFECT_SPARK);
        bomb->speed_scale = 0.4f;
        Bomb_SetDrain(bomb, 8000, 0.35f);
    } else {
        const TIMER *const timer = &bomb->timer;
        const float duration = (float)bomb->duration;
        BOMB_DAMAGE_BOX *box = bomb->damage_boxes;
        for (int32_t i = 0; i < M_LASER_COUNT; i++) {
            BOMB_PART *const laser = &bomb->parts[i];
            ANM_VM *const vm = &laser->vms[0];
            const float turn = bomb->start_pos.x < 192.0f
                ? Timer_GetFloat(timer) * MATH_PI / 30.0f / duration
                : Timer_GetFloat(timer) * -MATH_PI / 30.0f / duration;
            laser->laser_angle = Angle_AddNormalize(laser->laser_angle, turn);
            const float angle = laser->laser_angle;
            M_PlaceAlong(vm, bomb->player_pos, angle);
            float len = 32.0f;
            for (int32_t k = 0; k < M_LASER_BOXES; k++, box++) {
                float x = 0.0f;
                float y = 0.0f;
                X87_SinCosScale(angle, len, &x, &y);
                box->pos = bomb->player_pos;
                box->pos.x += x;
                box->pos.y += y;
                box->size.x = 128.0f;
                box->size.y = 128.0f;
                box->damage = 10;
                Bomb_AddClearCircle(box->pos, 64.0f, 0.0f, 0, ITEM_STAR);
                len += vm->sprite_data->height * vm->scale_y / 5.0f;
            }
            Anm_Step(vm);
        }
        if (timer->current == 20) {
            ScreenEffect_Shake(60, 1, 7);
        } else if (timer->current == 80) {
            ScreenEffect_Shake(100, 24, 0);
        }
    }
    Bomb_FinishFrame(bomb);
}

// Fires a beam from the player to the top of the play area, and slows the
// player. Its box acts three frames in four.
static void M_MarisaBFocused(BOMB *const bomb)
{
    BOMB_PART *const part = &bomb->parts[0];
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 340;
        bomb->invulnerable_frames = 390;
        for (int32_t i = 0; i < M_SPARK_SPRITES; i++) {
            Anm_StartScriptAtOrigin(&part->vms[i], i + M_SPARK_FIRST_SCRIPT);
            bomb->parts[i].pos = bomb->player_pos;
        }
        Sound_PlayEffect(SOUND_EFFECT_SPARK);
        bomb->speed_scale = 0.2f;
        Bomb_SetDrain(bomb, 10000, 0.41f);
    } else {
        if (bomb->timer.current == BOMB_SHAKE_FRAME) {
            ScreenEffect_Shake(60, 1, 7);
        } else if (bomb->timer.current == 120) {
            ScreenEffect_Shake(200, 24, 0);
        }
        if (Timer_HasTicked(&bomb->timer) && bomb->timer.current % 4 != 0) {
            BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[0];
            box->size.x = 384.0f;
            box->size.y = bomb->player_pos.y;
            box->pos.x = 192.0f;
            box->pos.y = bomb->player_pos.y / 2.0f;
            box->damage = 23;
            Bomb_AddClearArea(
                bomb, box->pos, 384.0f, bomb->player_pos.y, ITEM_STAR);
        }
        for (int32_t i = 0; i < M_SPARK_SPRITES; i++) {
            Anm_Step(&part->vms[i]);
        }
    }
    Bomb_FinishFrame(bomb);
}

// Draws each star three times, the trail behind it; the third draw moves
// twice before it draws, as th06's does.
static void M_DrawMarisaA(BOMB *const bomb, const ANM_DRAW *const draw)
{
    ANM_DRAW trail = *draw;
    for (int32_t i = 0; i < M_STAR_COUNT; i++) {
        BOMB_PART *const star = &bomb->parts[i];
        ANM_VM *const vm = &star->vms[0];
        Bomb_Place(vm, star->pos);
        vm->scale_x = 3.2f;
        vm->scale_y = 3.2f;
        trail.part = 0;
        Anm_Draw(vm, &trail);
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(star->velocity, 6.0f));
        vm->pos.x += -32.0f;
        vm->pos.y += -32.0f;
        vm->pos.z = 0.0f;
        vm->scale_x = 2.2f;
        vm->scale_y = 2.2f;
        trail.part = 1;
        Anm_Draw(vm, &trail);
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(star->velocity, 2.0f));
        vm->pos.x += 64.0f;
        vm->pos.y += 64.0f;
        vm->pos.z = 0.0f;
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(star->velocity, 2.0f));
        vm->pos.x += -32.0f;
        vm->pos.y += -32.0f;
        vm->pos.z = 0.0f;
        vm->scale_x = 1.0f;
        vm->scale_y = 1.0f;
        trail.part = 2;
        Anm_Draw(vm, &trail);
    }
}

static void M_DrawMarisaAFocused(BOMB *const bomb, const ANM_DRAW *const draw)
{
    ANM_DRAW trail = *draw;
    for (int32_t i = 0; i < M_MILKY_WAY_STARS; i++) {
        BOMB_PART *const star = &bomb->parts[i];
        if (star->state == 0) {
            continue;
        }
        ANM_VM *const vm = &star->vms[0];
        for (int32_t k = 0; k < (int32_t)ARRAY_SIZE(m_StarPasses); k++) {
            const M_STAR_PASS *const pass = &m_StarPasses[k];
            Bomb_Place(
                vm, pass->trail < 0 ? star->pos : star->trail[pass->trail]);
            vm->pos.z = pass->z;
            vm->scale_x = pass->scale;
            vm->scale_y = pass->scale;
            trail.part = (uint32_t)k;
            Anm_Draw(vm, &trail);
        }
    }
}

// Places vm half its sprite's height along angle from the player, turned
// along it.
static void M_PlaceBeam(BOMB *const bomb, ANM_VM *const vm, const float angle)
{
    M_PlaceAlong(vm, bomb->player_pos, angle);
    Bomb_Turn(vm, Angle_AddNormalize(angle, MATH_HALF_PI));
    Bomb_Place(vm, vm->pos);
}

static void M_DrawMarisaB(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_LASER_COUNT; i++) {
        BOMB_PART *const laser = &bomb->parts[i];
        M_PlaceBeam(bomb, &laser->vms[0], laser->laser_angle);
        Anm_Draw(&laser->vms[0], draw);
    }
}

static void M_DrawMarisaBFocused(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_SPARK_SPRITES; i++) {
        ANM_VM *const vm = &bomb->parts[0].vms[i];
        const float angle = MATH_PI_RATIO(1, 5) * (float)i / 3.0f - MATH_PI
            + MATH_PI_RATIO(2, 5);
        M_PlaceBeam(bomb, vm, angle);
        Anm_Draw(vm, draw);
    }
}

const BOMB_STRATEGY g_BombMarisa[SHOT_TYPE_COUNT * 2] = {
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_MARISA_A_UNFOCUSED,
        .update = M_MarisaA,
        .draw = M_DrawMarisaA,
    },
    {
        .portrait = 0x4a2,
        .name = STRING_BOMB_MARISA_A_FOCUSED,
        .update = M_MarisaAFocused,
        .draw = M_DrawMarisaAFocused,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_MARISA_B_UNFOCUSED,
        .update = M_MarisaB,
        .draw = M_DrawMarisaB,
    },
    {
        .portrait = 0x4a2,
        .name = STRING_BOMB_MARISA_B_FOCUSED,
        .update = M_MarisaBFocused,
        .draw = M_DrawMarisaBFocused,
    },
};
