#include "tests/th02/fakes/player.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

PLAYER fake_Player;
const PLAYER *const g_Player = &fake_Player;

MISS fake_Miss;
const MISS *const g_Miss = &fake_Miss;

void Player_Init(void)
{
    Fake_Called("Player_Init");
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_Miss, 0, sizeof(fake_Miss));
}

void Player_ResetStage(uint8_t type)
{
    Fake_Called("Player_ResetStage");
}

void Player_ResetPosition(void)
{
    Fake_Called("Player_ResetPosition");
}

void Player_Move(uint8_t back, int16_t dx, int16_t dy)
{
    Fake_Called("Player_Move");
}

void Player_Invalidate(PLAYFIELD_PAGES pages, bool reduce_effects)
{
    Fake_Called("Player_Invalidate");
}

void Player_Controls(PLAYFIELD_PAGES pages, uint16_t keys)
{
    Fake_Called("Player_Controls");
}

bool Player_Update(
    PLAYFIELD_PAGES pages, uint32_t frame, bool reduce_effects,
    const PATTERN_BANK *patterns, uint8_t start_bombs)
{
    Fake_Called("Player_Update");
    return Fake_GetReturn("Player_Update", 0) != 0;
}

void Player_Hit(void)
{
    Fake_Called("Player_Hit");
    fake_Player.hit = 1;
}

void Player_ClearHit(void)
{
    Fake_Called("Player_ClearHit");
}

void Player_Kill(void)
{
    Fake_Called("Player_Kill");
    fake_Player.hit = 255;
}

void Player_BeginInvincibility(uint8_t frames)
{
    Fake_Called("Player_BeginInvincibility");
}

void Player_SetPower(uint8_t power)
{
    Fake_Called("Player_SetPower");
}

void Player_AddPower(int16_t delta)
{
    Fake_Called("Player_AddPower");
}

void Player_Respawn(void)
{
    Fake_Called("Player_Respawn");
}

void Player_SyncOptions(uint8_t from, uint8_t to)
{
    Fake_Called("Player_SyncOptions");
}

void Player_BeginBomb(void)
{
    Fake_Called("Player_BeginBomb");
}

void Player_EndBomb(void)
{
    Fake_Called("Player_EndBomb");
}

void Player_SyncPositionY(uint8_t page)
{
    Fake_Called("Player_SyncPositionY");
}

void Player_PlaceOption(uint8_t page)
{
    Fake_Called("Player_PlaceOption");
}

void Player_SyncCurrent(uint8_t back)
{
    Fake_Called("Player_SyncCurrent");
}

void Player_MoveMissY(uint8_t back, int16_t dy)
{
    Fake_Called("Player_MoveMissY");
}

void Player_InitMiss(void)
{
    Fake_Called("Player_InitMiss");
}

void Player_ResetMissStage(void)
{
    Fake_Called("Player_ResetMissStage");
}

void Player_ClearMissGameOver(void)
{
    Fake_Called("Player_ClearMissGameOver");
}

void Player_UpdateMiss(
    PLAYFIELD_PAGES pages, const PATTERN_BANK *patterns, uint8_t start_bombs)
{
    Fake_Called("Player_UpdateMiss");
}

void Player_DrawScene(const PATTERN_BANK *const patterns)
{
    Fake_Called("Player_DrawScene");
}
