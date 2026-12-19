#include "tests/th04/fakes/player.h"

PLAYER fake_PlayerState;
const PLAYER *const g_Player = &fake_PlayerState;

void Player_Begin(const PLAYER_ASSETS *assets)
{
}

void Player_End(void)
{
}

void Player_ResetStage(void)
{
}

void Player_MarkHit(void)
{
}

void Player_SetBombDisabled(bool disabled)
{
}

void Player_SetInvincibility(uint8_t frames)
{
}

PLAYER_UPDATE Player_Update(
    INPUT_FRAME input, MATH16_VECTOR homing, SHOT_TAIL_VALUES *tail)
{
    return (PLAYER_UPDATE) {};
}

void Player_Invalidate(void)
{
}

void Player_Draw(uint16_t frame, bool scroll_active)
{
}
