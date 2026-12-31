#include "th11/bomb.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/playfield.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/stage.h"

static uint32_t M_Gray(const int32_t shade)
{
    const uint32_t value = (uint32_t)shade;
    return (((value | 0xffffff00u) << 8 | value) << 8) | value;
}

static void M_Start(BOMB *const bomb, const BOMB_INPUT *const input)
{
    bomb->pos = input->movement->pos;
    FrameTimer_Reset(&bomb->detonation_timer);
    bomb->vm = Bomb_Spawn(58, bomb->pos);
    input->set_player_flags(0, PLAYER_FLAG_ARMED);
}

static bool M_Update(BOMB *const bomb, const BOMB_INPUT *const input)
{
    ANM_VM *const vm = Anm_Find(bomb->vm);
    if (vm == nullptr) {
        bomb->vm = 0;
    }
    const int32_t frame = bomb->timer.current;
    const int32_t detonation = bomb->detonation_timer.current;
    if (detonation > 1) {
        const int32_t numerator = (int32_t)((uint32_t)detonation * 96u);
        Stage_SetTint(M_Gray(numerator / 30 + 32));
    } else if (frame >= 890) {
        const int32_t numerator =
            (int32_t)(((uint32_t)frame * 3u - 2670u) * 32u);
        Stage_SetTint(M_Gray(numerator / 30 + 32));
    } else if (frame < 30) {
        const int32_t numerator = (int32_t)((uint32_t)frame * 96u);
        Stage_SetTint(M_Gray(128 - numerator / 30));
    } else {
        Stage_SetTint(0xff202020);
    }
    if (vm == nullptr) {
        input->set_player_flags(PLAYER_FLAG_ARMED, 0);
        Sound_PlayEffectAt(SOUND_EFFECT_BONUS, input->movement->pos.x);
        const bool capped =
            g_Session->player.power < g_Session->player.power_max
            && (int32_t)((uint32_t)g_Session->player.power + 10u)
                > g_Session->player.power_max;
        Session_AddPower(10);
        if (capped) {
            Gui_ShowFullPowerBanner();
        }
        Player_RefreshOptions(input->movement);
        return true;
    }
    bomb->pos = input->movement->pos;
    Anm_PlaceAt(vm, Playfield_ToScreen(bomb->pos));
    if ((*input->player_flags & PLAYER_FLAG_ARMED) == 0
        || *input->player_mode == PLAYER_MODE_HIT
        || *input->player_mode == PLAYER_MODE_DYING) {
        input->lose_capture();
        input->count_bomb();
        input->set_player_mode(PLAYER_MODE_ALIVE);
        if (bomb->detonation_timer.current == 0) {
            FrameTimer_Set(&bomb->detonation_timer, 1);
            Sound_PlayEffect(SOUND_EFFECT_SLASH);
            Player_AddDamageCircle(
                input->shots, bomb->pos, 32.0f, 20.0f, 30, 75);
        }
    }
    if (bomb->detonation_timer.current > 0) {
        input->set_player_flags(PLAYER_FLAG_ARMED, 0);
        Anm_Interrupt(bomb->vm, 1);
        bomb->strategy->apply_effects(bomb, input);
        bomb->radius = bomb->radius_step + bomb->radius;
        FrameTimer_Tick(&bomb->detonation_timer, GameTime_GetSpeed());
        input->set_invulnerable_frames(40);
        if (bomb->detonation_timer.current > 30) {
            input->set_player_flags(PLAYER_FLAG_ARMED, 0);
            Anm_Remove(&bomb->vm);
            return true;
        }
    }
    return false;
}

const BOMB_STRATEGY g_BombNitori = {
    .start = M_Start,
    .update = M_Update,
    .apply_effects = Bomb_ApplyEffects,
};
