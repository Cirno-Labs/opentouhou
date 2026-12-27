#include "th095/screen_effect.h"

#include "th095/anm.h"
#include "th095/frame_timer.h"
#include "th095/game_time.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#define M_CALC_PRIORITY 2

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    FRAME_TIMER timer;
    int32_t duration;
    int32_t alpha;
    uint32_t color;
    int32_t flashes; // left to run
} M_EFFECT;

static RESULT M_Added(void *const arg)
{
    M_EFFECT *const effect = arg;
    FrameTimer_Reset(&effect->timer);
    return OK;
}

static void M_Deleted(void *const arg)
{
    M_EFFECT *const effect = arg;
    Chain_Remove(&effect->draw);
    Mem_Free(effect);
}

static CHAIN_STATUS M_DrawFlash(void *const arg)
{
    const M_EFFECT *const effect = arg;
    const GFX_RECT play_area = { 128, 16, 384, 448 };
    const uint32_t color = effect->color & 0xffffff;
    Anm_DrawRect(play_area, (uint32_t)effect->alpha << 24 | color);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Flash(void *const arg)
{
    M_EFFECT *const effect = arg;
    const int32_t start = (int32_t)(effect->color >> 24);
    if (effect->timer.current < effect->duration) {
        const float faded =
            (float)start * effect->timer.elapsed / (float)effect->duration;
        effect->alpha = start - X87_Ftol(faded);
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    } else {
        effect->alpha = 0;
        if (--effect->flashes <= 0) {
            return CHAIN_REMOVE;
        }
        FrameTimer_Set(&effect->timer, 0);
    }
    FrameTimer_Tick(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

void ScreenEffect_Flash(
    const int16_t priority, const int32_t duration, const int32_t count,
    const uint32_t color)
{
    // Unbounded, as the original's.
    M_EFFECT *const effect = Mem_Alloc(sizeof(*effect));
    *effect = (M_EFFECT) {
        .duration = duration,
        .flashes = count,
        .color = color,
    };
    Chain_InitElem(&effect->calc, M_Flash, effect);
    effect->calc.added = M_Added;
    effect->calc.deleted = M_Deleted;
    Chain_InitElem(&effect->draw, M_DrawFlash, effect);
    ASSERT(IS_OK(Chain_AddCalc(&effect->calc, M_CALC_PRIORITY)));
    ASSERT(IS_OK(Chain_AddDraw(&effect->draw, priority)));
}
