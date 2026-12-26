#include "th09/buttons.h"
#include "th09/player.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#define M_SHOOT_BIT 0
#define M_SHOOT_FRAMES_MAX 8

static void M_Init(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
}

static void M_Start(const SIDE_ID side, [[maybe_unused]] const float release)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
}

static void M_Reset(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
}

static PLAYER_INPUT M_Control(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    const BUTTONS *const buttons = &g_Buttons[side];
    const uint16_t shoot_frames = buttons->held_frames[M_SHOOT_BIT];
    return (PLAYER_INPUT) {
        .held = buttons->word,
        .pressed = buttons->pressed,
        .shoot_frames = MIN(shoot_frames, M_SHOOT_FRAMES_MAX),
    };
}

const PLAYER_STRATEGY g_PlayerHuman = {
    .init = M_Init,
    .start = M_Start,
    .reset = M_Reset,
    .control = M_Control,
};
