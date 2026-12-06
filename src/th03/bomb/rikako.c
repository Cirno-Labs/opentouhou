#include "th03/audio.h"
#include "th03/bomb.h"

#include "pc98/zun/random.h"

static int16_t m_Offset;
// The offset before this frame's prepare step, where the beams draw.
static int16_t m_DrawnOffset;

static const int8_t m_BeamFactors[4] = { -1, 1, -2, 2 };

static void M_Init(void)
{
    m_Offset = 0;
    m_DrawnOffset = 0;
}

static void M_Prepare(
    const uint8_t player, const uint8_t frame, int16_t shifts[2])
{
    m_DrawnOffset = m_Offset;
    if (frame < 64) {
        Bomb_Gray(player, frame * 4);
        m_Offset = 0;
    } else if (frame < 128) {
        Bomb_Shake(player, frame, shifts);
        m_Offset = Math16_Wrap(m_Offset + 65);
        if (m_Offset >= 1152) {
            m_Offset = 0;
        }
        if (frame % 8 == 0) {
            for (int16_t x = Random_RingU16() & 1023; x <= 4608; x += 1536) {
                Bomb_Effect(player, x, 5888, shifts[player]);
            }
        }
        if (frame % 4 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
        }
    } else {
        Bomb_Fade(player, frame, shifts);
    }
}

static void M_DrawOver(const BOMB_DRAW *const draw)
{
    if (!draw->portrait) {
        return;
    }
    for (size_t i = 0; i < 4; i++) {
        const int16_t offset = m_DrawnOffset * m_BeamFactors[i];
        const int16_t x =
            Bomb_ScreenX(draw->player, Math16_Wrap(2304 + offset), draw->shift);
        Draw_BoxFill(&draw->screen, x, 8, x, 192, 15);
    }
}

const BOMB_STRATEGY g_BombRikako = {
    .sound = AUDIO_EFFECT_BOMB,
    .flash_end = 64,
    .portrait_start = 64,
    .portrait_end = 128,
    .init = M_Init,
    .prepare = M_Prepare,
    .draw_over = M_DrawOver,
};
