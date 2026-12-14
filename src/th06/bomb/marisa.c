#include "th06/anm.h"
#include "th06/bomb.h"
#include "th06/item_pool.h"
#include "th06/playfield.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/strings.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#define M_STAR_COUNT 8
#define M_STAR_FIRST_SCRIPT 0x405
#define M_BEAM_SPRITES 4
#define M_BEAM_FIRST_SCRIPT 0x408
#define M_BEAM_SPEED_SCALE 0.3f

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
        bomb->duration = 250;
        bomb->invulnerable_frames = 300;
        for (int32_t i = 0; i < M_STAR_COUNT; i++) {
            BOMB_PART *const star = &bomb->parts[i];
            Anm_StartScriptAtOrigin(&bomb->vms[i], i % 3 + M_STAR_FIRST_SCRIPT);
            star->pos = bomb->player_pos;
            const float angle = (float)i * MATH_TWO_PI / 8.0f;
            star->velocity.x = X87_Cos(angle) * 2.0f;
            star->velocity.y = X87_Sin(angle) * 2.0f;
            star->velocity.z = 0.0f;
        }
        Sound_PlayEffect(SOUND_EFFECT_POWER_1);
        ScreenEffect_Shake(120, 4, 1);
    } else {
        for (int32_t i = 0; i < M_STAR_COUNT; i++) {
            BOMB_PART *const star = &bomb->parts[i];
            star->pos = Vec3_Add(star->pos, star->velocity);
            if (Bomb_IsBoxFrame(bomb, 3)) {
                BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[i];
                bomb->clear_areas[i] = (BOMB_CLEAR_AREA) {
                    star->pos.x,
                    star->pos.y,
                    128.0f,
                    128.0f,
                };
                box->size.x = 128.0f;
                box->size.y = 128.0f;
                box->pos = star->pos;
                box->damage = 8;
            }
            Anm_Step(&bomb->vms[i]);
        }
    }
    Bomb_FinishFrame(bomb);
}

// Fires a beam from the player to the top of the play area, and slows
// the player while it runs. Its box acts three frames in four.
static void M_MarisaB(BOMB *const bomb)
{
    if (Bomb_EndIfOver(bomb)) {
        bomb->speed_scale = 1.0f;
        return;
    }
    if (Bomb_IsStarting(bomb)) {
        ItemPool_CollectAll();
        Bomb_ShowName();
        bomb->duration = 300;
        bomb->invulnerable_frames = 360;
        for (int32_t i = 0; i < M_BEAM_SPRITES; i++) {
            Anm_StartScriptAtOrigin(&bomb->vms[i], i + M_BEAM_FIRST_SCRIPT);
            bomb->parts[i].pos = bomb->player_pos;
        }
        Sound_PlayEffect(SOUND_EFFECT_SPARK);
        bomb->speed_scale = M_BEAM_SPEED_SCALE;
    } else {
        if (bomb->timer.current == BOMB_SHAKE_FRAME) {
            ScreenEffect_Shake(60, 1, 7);
        } else if (bomb->timer.current == 120) {
            ScreenEffect_Shake(200, 24, 0);
        }
        if (Bomb_IsBoxFrame(bomb, 4)) {
            BOMB_CLEAR_AREA *const area = &bomb->clear_areas[0];
            BOMB_DAMAGE_BOX *const box = &bomb->damage_boxes[0];
            *area = (BOMB_CLEAR_AREA) {
                192.0f,
                bomb->player_pos.y / 2.0f,
                384.0f,
                bomb->player_pos.y,
            };
            box->size.x = 384.0f;
            box->size.y = bomb->player_pos.y;
            box->pos.x = area->x;
            box->pos.y = area->y;
            box->damage = 12;
        }
        for (int32_t i = 0; i < M_BEAM_SPRITES; i++) {
            Anm_Step(&bomb->vms[i]);
        }
    }
    Bomb_FinishFrame(bomb);
}

static void M_DrawMarisaA(BOMB *const bomb, const ANM_DRAW *const draw)
{
    ANM_DRAW trail = *draw;
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        ANM_VM *const vm = &bomb->vms[i];
        Bomb_Place(vm, bomb->parts[i].pos, false);
        vm->scale_x = 3.2f;
        vm->scale_y = 3.2f;
        trail.part = 0;
        Anm_Draw(vm, &trail);
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(bomb->parts[i].velocity, 6.0f));
        vm->pos.x += -32.0f;
        vm->pos.y += -32.0f;
        vm->pos.z = 0.0f;
        vm->scale_x = 2.2f;
        vm->scale_y = 2.2f;
        trail.part = 1;
        Anm_Draw(vm, &trail);
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(bomb->parts[i].velocity, 2.0f));
        vm->pos.x += 64.0f;
        vm->pos.y += 64.0f;
        vm->pos.z = 0.0f;
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(bomb->parts[i].velocity, 2.0f));
        vm->pos.x += -32.0f;
        vm->pos.y += -32.0f;
        vm->pos.z = 0.0f;
        vm->scale_x = 1.0f;
        vm->scale_y = 1.0f;
        trail.part = 2;
        Anm_Draw(vm, &trail);
    }
}

static void M_DrawMarisaB(BOMB *const bomb, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < 4; i++) {
        ANM_VM *const vm = &bomb->vms[i];
        if (vm->sprite_data == nullptr) {
            continue;
        }
        float angle = MATH_PI_RATIO(1, 5) * (float)i / 3.0f - MATH_PI
            + MATH_PI_RATIO(2, 5);
        vm->pos = bomb->player_pos;
        vm->pos.x +=
            X87_Cos(angle) * vm->sprite_data->height * vm->scale_y / 2.0f;
        vm->pos.y +=
            X87_Sin(angle) * vm->sprite_data->height * vm->scale_y / 2.0f;
        angle = MATH_HALF_PI - angle;
        vm->rotation.z = Angle_AddNormalize(angle, MATH_PI);
        vm->pos.x += g_Playfield->area.x;
        vm->pos.y += g_Playfield->area.y;
        vm->pos.z = 0.0f;
        Anm_Draw(vm, draw);
    }
}

const BOMB_STRATEGY g_BombMarisa[SHOT_TYPE_COUNT] = {
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_NAME_MARISA_A,
        .update = M_MarisaA,
        .draw = M_DrawMarisaA,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_NAME_MARISA_B,
        .update = M_MarisaB,
        .draw = M_DrawMarisaB,
    },
};
