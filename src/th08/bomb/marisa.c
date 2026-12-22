#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/effect_pool.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/screen_effect.h"
#include "th08/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/timer.h"

#define M_BEAM_SPRITE_COUNT 5
#define M_BOMB_SCRIPT (PLAYER_FIRST_SCRIPT + 0x1e) // the first of five
#define M_LAST_WORD_SCRIPT (PLAYER_FIRST_SCRIPT + 0x23) // the first of five
#define M_RING_SCRIPT (EFFECT_FIRST_SCRIPT + 0x5c) // every other ring's
#define M_RING_INTERVAL 10
#define M_SPARK_DAMAGE 12
#define M_NO_ITEM 6
#define M_SLOW 0.2f
#define M_SPREAD 0.20943952f // between the beam's sprites

// Starts the five sprites of the beam from script on, and slows the
// player while the screen shakes.
static void M_StartBeam(BOMB *const bomb, const int32_t script)
{
    BOMB_PART *const beam = &bomb->parts[0];
    beam->pos = bomb->player_pos;
    for (int32_t i = 0; i < M_BEAM_SPRITE_COUNT; i++) {
        Anm_StartScript(&beam->vms[i], script + i);
    }
}

// Clears the play area across the player's height and strikes it with
// two boxes, on three frames of every four: one 128 wide above the player
// dealing 12, and one across the play area dealing side_damage.
static void M_Spark(BOMB *const bomb, const int32_t side_damage)
{
    if (!Timer_HasTicked(&bomb->timer) || bomb->timer.current % 4 == 0) {
        return;
    }
    VEC3 pos = bomb->player_pos;
    pos.x = 192.0f;
    pos.y /= 2.0f;
    Player_AddHitArea(pos, 384.0f, pos.y * 2.0f, M_NO_ITEM, 0);
    pos = bomb->player_pos;
    pos.y /= 2.0f;
    PLAYER_AREA *hitbox =
        Player_AddBombHitbox(pos, 128.0f, pos.y * 2.0f, M_SPARK_DAMAGE, 0);
    hitbox->laser = true;
    pos.x = 192.0f;
    hitbox = Player_AddBombHitbox(pos, 384.0f, pos.y * 2.0f, side_damage, 0);
    hitbox->laser = true;
}

// Fires a beam up from the player, slowing her to a fifth.
static void M_UpdateBomb(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 300, 350);
        Sound_PlayEffect(SOUND_EFFECT_SPARK);
        M_StartBeam(bomb, M_BOMB_SCRIPT);
        bomb->speed_scale = M_SLOW;
        ScreenEffect_ShakeRamp(16, 120, 60, 120);
    }
    M_Spark(bomb, 6);
    Anm_StepVms(bomb->parts[0].vms, M_BEAM_SPRITE_COUNT);
}

// Fans the five sprites of the beam up from the player, each turned along
// its angle and moved half its width out.
static void M_DrawBeam(BOMB *const bomb, const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, 0x80404040u);
    for (int32_t i = 0; i < M_BEAM_SPRITE_COUNT; i++) {
        ANM_VM *const vm = &bomb->parts[0].vms[i];
        float angle = (float)i * M_SPREAD - MATH_HALF_PI - M_SPREAD * 2.0f;
        if (angle < -MATH_PI) {
            angle += MATH_TWO_PI;
        }
        float x = 0.0f;
        float y = 0.0f;
        X87_SinCosScale2(angle, vm->sprite_data->width, vm->scale_x, &x, &y);
        vm->pos = bomb->player_pos;
        vm->pos.x += x / 2.0f;
        vm->pos.y += y / 2.0f;
        Bomb_Turn(vm, angle);
        vm->pos.x += g_Playfield->area.x;
        vm->pos.y += g_Playfield->area.y;
        vm->pos.z = 0.0f;
        Anm_Draw(vm, draw);
    }
}

// Fires a stronger beam, sending a ring out from the player every 10
// frames.
static void M_UpdateLastWord(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 350, 380);
        Sound_PlayEffect(SOUND_EFFECT_GUN);
        Sound_PlayEffect(SOUND_EFFECT_SPARK);
        M_StartBeam(bomb, M_LAST_WORD_SCRIPT);
        ScreenEffect_ShakeRamp(16, 120, 60, 120);
        bomb->speed_scale = M_SLOW;
        bomb->spawn_count = 0;
    }
    if (Bomb_HasTickedEvery(bomb, M_RING_INTERVAL)) {
        const int32_t script = (bomb->spawn_count & 1) != 0 ? M_RING_SCRIPT : 0;
        const VEC3 to = { 128.0f, 0.0f, 0.0f };
        Bomb_StartFadingRing(bomb, script, 0.0f, to, 32.0f, 64.0f);
    }
    M_Spark(bomb, 7);
    Anm_StepVms(bomb->parts[0].vms, M_BEAM_SPRITE_COUNT);
}

const BOMB_STRATEGY g_BombMarisa = {
    .bomb = {
        .update = M_UpdateBomb,
        .draw = M_DrawBeam,
        .name = STRING_BOMB_MARISA,
    },
    .last_word = {
        .update = M_UpdateLastWord,
        .draw = M_DrawBeam,
        .name = STRING_BOMB_MARISA_LAST_WORD,
        .banner_sprite = 1,
    },
    .face = 0,
};
