#include "th07/anm.h"
#include "th07/bomb.h"
#include "th07/bullet_pool.h"
#include "th07/effect_pool.h"
#include "th07/game_time.h"
#include "th07/item_pool.h"
#include "th07/playfield.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_KNIFE_COUNT 0x60
#define M_KNIFE_FIRST_SCRIPT 0x405
#define M_DOLL_FIRST_SCRIPT 0x407
#define M_KNIFE_HIT_SCRIPT 0x460
#define M_KNIFE_SPENT 999 // damage_dealt once a knife has hit
#define M_KNIVES_PER_CALL 5
#define M_SQUARE_COUNT 4
#define M_SQUARE_FIRST_SCRIPT 0x409
#define M_PRIVATE_SQUARE_COUNT 2
#define M_PRIVATE_SQUARE_FIRST_SCRIPT 0x40d
#define M_COLOR_KNIFE_HIT COLOR_ARGB(0xff, 0xff, 0x80, 0xff)

static void M_SpawnKnifeEffect(BOMB *const bomb)
{
    bomb->parts[0].effect =
        EffectPool_Spawn(EFFECT_KNIFE_BOMB, bomb->player_pos, 1, COLOR_WHITE);
    Sound_PlayEffect(SOUND_EFFECT_POWER_0);
}

// Throws knife i from 24 out of where the bomb started, at a random angle,
// speed, speed step and turn.
static void M_ThrowKnife(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const knife = &bomb->parts[i];
    knife->state = BOMB_PART_FLYING;
    Anm_StartScriptAtOrigin(&knife->vms[0], (i & 1) + M_KNIFE_FIRST_SCRIPT);
    knife->angle = Random_F32() * MATH_TWO_PI - MATH_PI;
    knife->speed = Random_F32() * 6.0f + 5.5f;
    knife->speed_step = Random_F32() * 0.1f + 0.1f;
    // acceleration.x holds the turn of each call.
    knife->acceleration.x = Random_F32() * 0.06283186f - 0.031415927f;
    X87_SinCosScale(
        knife->angle, 24.0f, &knife->velocity.x, &knife->velocity.y);
    knife->pos = Vec3_Add(bomb->start_pos, knife->velocity);
    knife->velocity.z = 0.0f;
    bomb->damage_boxes[i].damage_dealt = 0;
}

// Turns and speeds knife i up, and moves its box and clear circle with it
// until it has dealt 30 damage. Frees it outside the play area.
static void M_MoveKnife(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const knife = &bomb->parts[i];
    BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
    knife->angle = Angle_AddNormalize(knife->angle, knife->acceleration.x);
    knife->speed += knife->speed_step;
    X87_SinCosScale(
        knife->angle, knife->speed, &knife->velocity.x, &knife->velocity.y);
    if (box->damage_dealt < 30) {
        knife->pos = Vec3_Add(
            knife->pos, Vec3_Scale(knife->velocity, GameTime_GetSpeed()));
        Bomb_AddClearCircle(knife->pos, 32.0f, 0.0f, 0, ITEM_STAR);
        box->size.x = 24.0f;
        box->size.y = 24.0f;
        box->pos = knife->pos;
        box->damage = 10;
    } else if (box->damage_dealt < M_KNIFE_SPENT) {
        Anm_StartScriptAtOrigin(&knife->vms[0], M_KNIFE_HIT_SCRIPT);
        box->damage_dealt = M_KNIFE_SPENT;
    }
    if (!Playfield_IsInArea(knife->pos.x, knife->pos.y, 64.0f, 64.0f)) {
        knife->state = BOMB_PART_FREE;
    }
    Anm_Step(&knife->vms[0]);
}

// Throws knives in all directions from where the bomb started, from frame
// 60 to frame 120.
static void M_SakuyaA(BOMB *const bomb)
{
    if (Bomb_EndIfOver(bomb)) {
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 160;
        bomb->invulnerable_frames = 210;
        bomb->start_pos = bomb->player_pos;
        for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
            bomb->parts[i].state = BOMB_PART_FREE;
        }
        Bomb_SetDrain(bomb, 6000, 0.28f);
        M_SpawnKnifeEffect(bomb);
    }
    // Throws, moves and turns the knives on each call, not each frame.
    if (bomb->timer.current >= 60) {
        int32_t remaining = M_KNIVES_PER_CALL;
        for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
            if (bomb->parts[i].state != BOMB_PART_FREE) {
                M_MoveKnife(bomb, i);
            } else if (bomb->timer.current <= 120 && remaining != 0) {
                M_ThrowKnife(bomb, i);
                remaining--;
            }
        }
    }
    Bomb_FinishFrame(bomb);
}

// Throws knife i from 24 out of the player, one of a ring of 96.
static void M_ThrowDollKnife(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const knife = &bomb->parts[i];
    knife->state = BOMB_PART_FLYING;
    Anm_StartScriptAtOrigin(&knife->vms[0], (i & 1) + M_DOLL_FIRST_SCRIPT);
    knife->angle = (float)i * MATH_TWO_PI / 96.0f - MATH_PI;
    knife->speed = Random_F32() * 1.0f + 0.5f;
    knife->speed_step = Random_F32() * 0.1f + 0.03f;
    // Draws below 1, so every knife spins the negative way.
    knife->acceleration.x =
        Random_U16InRange(1) != 0 ? 0.15707964f : -0.15707964f;
    X87_SinCosScale(
        knife->angle, 24.0f, &knife->velocity.x, &knife->velocity.y);
    knife->pos = Vec3_Add(bomb->player_pos, knife->velocity);
    Timer_Set(&knife->timer, 0);
    knife->velocity.z = 0.0f;
    bomb->damage_boxes[i].damage_dealt = 0;
}

// Flies knife i out, spins it in place from its frame 30 to 70, then sends
// it at the homing target at speed 14. Its box acts until its first hit,
// which bursts it.
static void M_MoveDollKnife(BOMB *const bomb, const int32_t i)
{
    BOMB_PART *const knife = &bomb->parts[i];
    BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
    if (knife->timer.current < 30 || knife->timer.current >= 70) {
        if (Timer_HasTicked(&knife->timer) && knife->timer.current == 70) {
            const VEC3 target = bomb->target;
            if (target.x > BOMB_NO_TARGET) {
                knife->angle = Angle_AddNormalize(
                    X87_Atan2(target.y - knife->pos.y, target.x - knife->pos.x),
                    0.0f);
            }
            knife->speed = 14.0f;
        }
        knife->speed += knife->speed_step;
        X87_SinCosScale(
            knife->angle, knife->speed, &knife->velocity.x, &knife->velocity.y);
    } else {
        knife->angle = Angle_AddNormalize(knife->angle, knife->acceleration.x);
        knife->velocity.x = 0.0f;
        knife->velocity.y = 0.0f;
    }
    if (box->damage_dealt == 0) {
        knife->pos = Vec3_Add(
            knife->pos, Vec3_Scale(knife->velocity, GameTime_GetSpeed()));
        Bomb_AddClearCircle(knife->pos, 32.0f, 0.0f, 0, ITEM_STAR);
        box->size.x = 24.0f;
        box->size.y = 24.0f;
        box->pos = knife->pos;
        box->damage = 22;
    } else if (box->damage_dealt < M_KNIFE_SPENT) {
        Anm_StartScriptAtOrigin(&knife->vms[0], M_KNIFE_HIT_SCRIPT);
        box->damage_dealt = M_KNIFE_SPENT;
        EffectPool_Spawn(EFFECT_EXPLOSION, knife->pos, 1, M_COLOR_KNIFE_HIT);
    }
    Anm_Step(&knife->vms[0]);
    Timer_TickAt(&knife->timer, GameTime_GetSpeed());
}

// Throws a ring of 96 knives from the player, two every 2 frames from frame
// 20, and slows the player.
static void M_SakuyaAFocused(BOMB *const bomb)
{
    const TIMER *const timer = &bomb->timer;
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 250;
        bomb->invulnerable_frames = 290;
        for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
            bomb->parts[i].state = BOMB_PART_FREE;
        }
        Bomb_SetDrain(bomb, 6500, 0.29f);
        bomb->speed_scale = 0.3f;
        M_SpawnKnifeEffect(bomb);
    }
    if (timer->current >= 0 && timer->current <= 60) {
        bomb->parts[0].effect->pos = bomb->player_pos;
    }
    if (timer->current >= 20 && timer->current < 116) {
        for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
            if (Bomb_HasTickedTo(bomb, i % 48 * 2 + 20)) {
                M_ThrowDollKnife(bomb, i);
            }
        }
        // Restarts on each call, not each frame.
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
        ScreenEffect_Shake(120, 4, 1);
    }
    for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
        if (bomb->parts[i].state != BOMB_PART_FREE) {
            M_MoveDollKnife(bomb, i);
        }
    }
    Bomb_FinishFrame(bomb);
}

// Stops every enemy bullet at frames 0, 60 and 120, puts four sprites in
// the corners around the center, hits the whole play area every 4 frames,
// and speeds the player up. Clears the play area as it ends.
static void M_SakuyaB(BOMB *const bomb)
{
    const TIMER *const timer = &bomb->timer;
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        Bomb_AddClearCircle(bomb->player_pos, 800.0f, 0.0f, 0, ITEM_STAR);
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 160;
        bomb->invulnerable_frames = 260;
        for (int32_t i = 0; i < M_SQUARE_COUNT; i++) {
            bomb->parts[i].state = BOMB_PART_FREE;
        }
        Sound_PlayEffect(SOUND_EFFECT_SPARK);
        Bomb_SetDrain(bomb, 5500, 0.26f);
        bomb->speed_scale = 2.0f;
        BulletPool_StopAll();
    }
    if (Bomb_HasTickedTo(bomb, 60)) {
        BulletPool_StopAll();
    }
    if (Bomb_HasTickedTo(bomb, 120)) {
        BulletPool_StopAll();
    }
    if (Bomb_HasTickedTo(bomb, 30)) {
        for (int32_t i = 0; i < M_SQUARE_COUNT; i++) {
            BOMB_PART *const part = &bomb->parts[i];
            ANM_VM *const vm = &part->vms[0];
            part->state = BOMB_PART_FLYING;
            Anm_StartScriptAtOrigin(vm, i + M_SQUARE_FIRST_SCRIPT);
            vm->pos.x = 192.0f + ((i & 1) != 0 ? 128.0f : -128.0f);
            vm->pos.y = 224.0f + (i / 2 != 0 ? 128.0f : -128.0f);
            vm->pos.z = 0.49f;
            part->velocity.z = 0.0f;
        }
    }
    // Acts on the frames that are multiples of 4, unlike the other bombs.
    if (timer->current >= 30 && Timer_HasTicked(timer)
        && timer->current % 4 == 0) {
        BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[0];
        box->pos.x = 192.0f;
        box->pos.y = 224.0f;
        box->size.x = 352.0f;
        box->size.y = 416.0f;
        box->damage = 3;
    }
    if (Bomb_HasTickedTo(bomb, 40)) {
        ScreenEffect_Shake(60, 1, 7);
    }
    if (Bomb_HasTickedTo(bomb, 100)) {
        ScreenEffect_Shake(70, 24, 0);
    }
    for (int32_t i = 0; i < M_SQUARE_COUNT; i++) {
        if (bomb->parts[i].state != BOMB_PART_FREE) {
            Anm_Step(&bomb->parts[i].vms[0]);
        }
    }
    Bomb_FinishFrame(bomb);
}

// Sends two sprites out from the player that are pulled back to it, each
// trailing its last 32 positions. Stops every enemy bullet at frames 40 and
// 100, speeds the player up, and clears the play area as it ends.
static void M_SakuyaBFocused(BOMB *const bomb)
{
    BOMB_PART *const first = &bomb->parts[0];
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        Bomb_AddClearCircle(bomb->player_pos, 800.0f, 0.0f, 0, ITEM_STAR);
        // Overwrites the first clear area, whichever bomb set it.
        BOMB_CLEAR_AREA *const area = &bomb->clear_areas[0];
        area->x = 192.0f;
        area->y = 224.0f;
        area->width = 448.0f;
        area->height = 512.0f;
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 300;
        bomb->invulnerable_frames = 420;
        bomb->flat_star_score = false;
        for (int32_t i = 0; i < M_PRIVATE_SQUARE_COUNT; i++) {
            BOMB_PART *const part = &bomb->parts[i];
            part->state = BOMB_PART_FLYING;
            Anm_StartScriptAtOrigin(
                &part->vms[0], i + M_PRIVATE_SQUARE_FIRST_SCRIPT);
            part->pos = bomb->player_pos;
            for (int32_t k = BOMB_TRAIL_COUNT - 1; k >= 0; k--) {
                part->trail[k] = part->pos;
            }
            part->velocity = (VEC3) {};
            part->acceleration = (VEC3) { 0.0f, -0.008f, 0.0f };
        }
        bomb->speed_scale = 1.5f;
        Sound_PlayEffect(SOUND_EFFECT_SPARK);
        Bomb_SetDrain(bomb, 6000, 0.29f);
    }
    // Acts on each call, not each frame.
    Bomb_AddClearCircle(first->pos, 96.0f, 0.0f, 0, ITEM_STAR);
    BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[0];
    box->pos.x = first->pos.x;
    box->pos.y = first->pos.y;
    box->size.x = 160.0f;
    box->size.y = 160.0f;
    box->damage = 1;
    if (Bomb_HasTickedTo(bomb, 40)) {
        ScreenEffect_Shake(60, 1, 7);
        BulletPool_StopAll();
    }
    if (Bomb_HasTickedTo(bomb, 100)) {
        BulletPool_StopAll();
        ScreenEffect_Shake(70, 24, 0);
    }
    for (int32_t i = 0; i < M_PRIVATE_SQUARE_COUNT; i++) {
        BOMB_PART *const part = &bomb->parts[i];
        if (part->state == BOMB_PART_FREE) {
            continue;
        }
        part->acceleration = Vec3_Scale(
            Vec3_Scale(Vec3_Sub(bomb->player_pos, part->pos), 1.0f / 1700.0f),
            GameTime_GetSpeed());
        part->velocity = Vec3_Add(
            part->velocity,
            Vec3_Scale(part->acceleration, GameTime_GetSpeed()));
        for (int32_t k = BOMB_TRAIL_COUNT - 1; k > 0; k--) {
            part->trail[k] = part->trail[k - 1];
        }
        part->trail[0] = part->pos;
        part->pos = Vec3_Add(
            part->pos, Vec3_Scale(part->velocity, GameTime_GetSpeed()));
        Anm_Step(&part->vms[0]);
    }
    Bomb_FinishFrame(bomb);
}

static void M_DrawSakuyaA(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
        BOMB_PART *const knife = &bomb->parts[i];
        if (knife->state == 0) {
            continue;
        }
        ANM_VM *const vm = &knife->vms[0];
        Bomb_Turn(vm, Angle_AddNormalize(knife->angle, MATH_HALF_PI));
        // Leaves out the play area's offset, unlike the focused bomb.
        vm->pos = knife->pos;
        vm->pos.z = 0.0f;
        Anm_Draw(vm, draw);
    }
}

static void M_DrawSakuyaAFocused(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
        BOMB_PART *const knife = &bomb->parts[i];
        if (knife->state == 0) {
            continue;
        }
        ANM_VM *const vm = &knife->vms[0];
        Bomb_Turn(vm, Angle_AddNormalize(knife->angle, MATH_HALF_PI));
        Bomb_Place(vm, knife->pos);
        Anm_Draw(vm, draw);
    }
}

// Draws each square at its stored position, moved into the play area and
// back.
static void M_DrawSakuyaB(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_SQUARE_COUNT; i++) {
        BOMB_PART *const square = &bomb->parts[i];
        if (square->state == 0) {
            continue;
        }
        ANM_VM *const vm = &square->vms[0];
        Bomb_Place(vm, vm->pos);
        Anm_Draw(vm, draw);
        vm->pos.x -= g_Playfield->area.x;
        vm->pos.y -= g_Playfield->area.y;
    }
}

// Draws each square, then every fourth position of its trail, fading out.
static void M_DrawSakuyaBFocused(BOMB *const bomb, const ANM_DRAW *const draw)
{
    ANM_DRAW trail = *draw;
    for (int32_t i = 0; i < M_PRIVATE_SQUARE_COUNT; i++) {
        BOMB_PART *const square = &bomb->parts[i];
        if (square->state == 0) {
            continue;
        }
        ANM_VM *const vm = &square->vms[0];
        const int32_t alpha = (int32_t)(vm->color >> 24);
        Bomb_Place(vm, square->pos);
        trail.part = 0;
        Anm_Draw(vm, &trail);
        for (int32_t k = 3; k < BOMB_TRAIL_COUNT; k += 4) {
            Anm_SetAlpha(vm, alpha - alpha * k / 32);
            Bomb_Place(vm, square->trail[k]);
            trail.part = (uint32_t)k;
            Anm_Draw(vm, &trail);
        }
        Anm_SetAlpha(vm, alpha);
    }
}

const BOMB_STRATEGY g_BombSakuya[SHOT_TYPE_COUNT * 2] = {
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_SAKUYA_A_UNFOCUSED,
        .update = M_SakuyaA,
        .draw = M_DrawSakuyaA,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_SAKUYA_A_FOCUSED,
        .update = M_SakuyaAFocused,
        .draw = M_DrawSakuyaAFocused,
    },
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_SAKUYA_B_UNFOCUSED,
        .update = M_SakuyaB,
        .draw = M_DrawSakuyaB,
    },
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_SAKUYA_B_FOCUSED,
        .update = M_SakuyaBFocused,
        .draw = M_DrawSakuyaBFocused,
    },
};
