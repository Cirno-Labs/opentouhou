#include "th01/extend.h"

#include "th01/audio.h"
#include "th01/hud.h"
#include "th01/pellet_pool.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/stage.h"

#include "pc98/zun/math16.h"

// Holds the extend threshold index.
static int16_t m_Next;

// Reconstructs the threshold from the signed resident score bits: signed
// division by 400000 plus one, wrapped to 16 bits.
void Extend_Reset(const uint32_t score)
{
    const int64_t signed_score =
        score <= INT32_MAX ? score : (int64_t)score - INT64_C(4294967296);
    m_Next = Math16_Wrap((int32_t)(signed_score / 400000 + 1));
}

// Advances the threshold and reports whether the score reached the wrapped
// 32-bit product of the signed threshold index and 400000.
static bool M_Step(const uint32_t score)
{
    const uint32_t threshold = (uint32_t)(int32_t)m_Next * UINT32_C(400000);
    if (score < threshold) {
        return false;
    }
    m_Next = Math16_Wrap(m_Next + 1);
    return true;
}

void Extend_Update(void)
{
    if (!M_Step(g_Score->value)) {
        return;
    }
    if (g_Session->lives < 6) {
        Session_AddLife();
        Session_StoreResidentLives();
        Hud_LivesPut((int16_t)(g_Session->lives - 1));
        Audio_PlayEffect(AUDIO_EFFECT_ITEM);
        PelletPool_SpeedRaise(1);
    }
}
