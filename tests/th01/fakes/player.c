#include "tests/th01/fakes/player.h"

#include "tests/th01/fakes/fake.h"
#include "th01/player.h"

#include <string.h>

PLAYER fake_Player;

const PLAYER *const g_Player = &fake_Player;

void Player_Init(void)
{
    Fake_Called("Player_Init");
    memset(&fake_Player, 0, sizeof(fake_Player));
}

void Player_Hit(void)
{
    Fake_Called("Player_Hit");
    fake_Player.is_hit = true;
}

void Player_ClearHit(void)
{
    Fake_Called("Player_ClearHit");
    fake_Player.is_hit = false;
}

void Player_EndInvincibility(void)
{
    Fake_Called("Player_EndInvincibility");
    fake_Player.invincible = false;
    fake_Player.invincibility_time = 0;
}

void Player_TickInvincibility(void)
{
    Fake_Called("Player_TickInvincibility");
}

void Player_EndBomb(void)
{
    Fake_Called("Player_EndBomb");
    fake_Player.invincibility_time = 100;
    fake_Player.bomb_damaging = false;
}

void Player_StopActions(void)
{
    Fake_Called("Player_StopActions");
    fake_Player.deflecting = false;
    fake_Player.bomb_damaging = false;
}

void Player_Center(void)
{
    Fake_Called("Player_Center");
    fake_Player.left = 304;
}

void Player_MoveTo(const int16_t left)
{
    Fake_Called("Player_MoveTo");
    fake_Player.left = left;
}

void Player_BecomeInvincible(void)
{
    Fake_Called("Player_BecomeInvincible");
    fake_Player.invincible = true;
}

void Player_ResumeInvincibility(void)
{
    Fake_Called("Player_ResumeInvincibility");
}

void Player_GrantInvincibility(const int16_t frames)
{
    Fake_Called("Player_GrantInvincibility");
    fake_Player.invincibility_time = frames;
}

void Player_StartBombDamage(void)
{
    Fake_Called("Player_StartBombDamage");
    fake_Player.bomb_damaging = true;
}

void Player_SetBombFrame(const uint32_t frame)
{
    Fake_Called("Player_SetBombFrame");
    fake_Player.bomb_frame = frame;
}

void Player_AdvanceBombFrame(void)
{
    Fake_Called("Player_AdvanceBombFrame");
    fake_Player.bomb_frame++;
}

void Player_SetBombs(const int16_t count)
{
    Fake_Called("Player_SetBombs");
    fake_Player.remaining_bombs = count;
}

void Player_GainBomb(void)
{
    Fake_Called("Player_GainBomb");
    fake_Player.remaining_bombs++;
}

RESULT Player_ValidateSprites(const PLAYER_SPRITES *const sprites)
{
    Fake_Called("Player_ValidateSprites");
    return OK;
}

void Player_Reset(const int32_t difficulty)
{
    Fake_Called("Player_Reset");
}

void Player_MoveAndClamp(const int16_t delta)
{
    Fake_Called("Player_MoveAndClamp");
}

PLAYER_UPDATE Player_BeginUpdate(
    PLAYER_BOMB_CONTINUATION *const continuation,
    const PLAYER_SPRITES *const sprites)
{
    Fake_Called("Player_BeginUpdate");
    return (PLAYER_UPDATE)Fake_GetReturn(
        "Player_BeginUpdate", PLAYER_UPDATE_DONE);
}

void Player_FinishBombUpdate(
    PLAYER_BOMB_CONTINUATION *const continuation,
    const PLAYER_SPRITES *const sprites, const bool done)
{
    Fake_Called("Player_FinishBombUpdate");
}
