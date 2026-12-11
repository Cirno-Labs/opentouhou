#include "th08/player/shots.h"

#include "th08/buttons.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/player/character.h"
#include "th08/session.h"

#include "stg/timer.h"

#define M_FIRE_FRAMES 20
#define M_FIRST_STAGE_FRAME 20

void Player_StartFiring(PLAYER *const player)
{
    if (player->shots.fire_timer.current < 0) {
        Timer_Set(&player->shots.fire_timer, 0);
    }
}

void Player_UpdateFiring(PLAYER *const player)
{
    TIMER *const timer = &player->shots.fire_timer;
    if (g_Session->run.stage_frames < M_FIRST_STAGE_FRAME
        || timer->current < 0) {
        return;
    }
    Timer_TickAt(timer, GameTime_GetSpeed());
    if (timer->current >= M_FIRE_FRAMES) {
        Timer_Set(timer, -1);
    }
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(g_Buttons->play_word);
    if (held.shoot && timer->current < 0 && !Gui_IsMsgRunning()) {
        Timer_Set(timer, 0);
    }
    if (player->state.value == PLAYER_DYING
        || player->state.value == PLAYER_RESPAWNING) {
        Timer_Set(timer, -1);
    }
}
