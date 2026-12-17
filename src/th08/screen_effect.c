#include "th08/screen_effect.h"

#include "th08/anm.h"
#include "th08/game_time.h"
#include "th08/scene.h"
#include "th08/session.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/x87.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_CALC_PRIORITY 3
#define M_DRAW_PRIORITY 21
#define M_LOADING_DRAW_PRIORITY 1
#define M_LOADING_FRAMES 60
#define M_LOADING_END_FRAMES 8

typedef enum {
    M_AREA_SCREEN,
    M_AREA_PLAY,
} M_AREA;

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    TIMER timer;
    int32_t duration;
    int32_t alpha;
    uint32_t color;
    M_AREA area;
    int32_t shake_from;
    int32_t shake_to;
    int32_t flashes; // left to run
    int32_t flash_alpha; // where each flash starts
    int32_t rise;
    int32_t hold;
    int32_t fall;
    bool finishing; // the loading fade lightens
} M_EFFECT;

static int32_t m_StopFrames;
static M_EFFECT *m_LoadingFade;

static RESULT M_Added(void *const arg)
{
    M_EFFECT *const effect = arg;
    Timer_Set(&effect->timer, 0);
    return OK;
}

static void M_Deleted(void *const arg)
{
    M_EFFECT *const effect = arg;
    Chain_Remove(&effect->draw);
    if (m_LoadingFade == effect) {
        m_LoadingFade = nullptr;
    }
    Mem_Free(effect);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const M_EFFECT *const effect = arg;
    Anm_DrawRect(
        effect->area == M_AREA_PLAY //
            ? (GFX_RECT) { 32, 16, 384, 448 }
            : (GFX_RECT) { 0, 0, 640, 480 },
        (uint32_t)effect->alpha << 24 | effect->color);
    return CHAIN_CONTINUE;
}

static void M_SetFadeAlpha(M_EFFECT *const effect, const bool in)
{
    if (effect->duration != 0) {
        const float faded =
            Timer_GetFloat(&effect->timer) * 255.0f / (float)effect->duration;
        effect->alpha = X87_Ftol(in ? 255.0f - faded : faded);
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    }
}

static CHAIN_STATUS M_FadeIn(void *const arg)
{
    M_EFFECT *const effect = arg;
    M_SetFadeAlpha(effect, true);
    if (effect->timer.current >= effect->duration) {
        return CHAIN_REMOVE;
    }
    Timer_TickAt(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_FadeOut(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (m_StopFrames != 0) {
        return CHAIN_REMOVE;
    }
    M_SetFadeAlpha(effect, false);
    if (effect->timer.current >= effect->duration) {
        return CHAIN_REMOVE;
    }
    if (!Scene_IsOpen(SCENE_PAUSE) && !g_Session->run.out_of_lives) {
        Timer_TickAt(&effect->timer, GameTime_GetSpeed());
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Flash(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (m_StopFrames != 0) {
        return CHAIN_REMOVE;
    }
    if (effect->timer.current < effect->duration) {
        const float faded = (float)effect->flash_alpha
            * Timer_GetFloat(&effect->timer) / (float)effect->duration;
        effect->alpha = effect->flash_alpha - X87_Ftol(faded);
        if (effect->alpha < 0) {
            effect->alpha = 0;
        }
    } else {
        effect->alpha = 0;
        if (--effect->flashes <= 0) {
            return CHAIN_REMOVE;
        }
        Timer_Set(&effect->timer, 0);
    }
    // Ticks after the restart too, so each flash after the first starts
    // a frame in.
    Timer_TickAt(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static float M_ShakeAxis(const float shake)
{
    switch (Random_U32InRange(3)) {
    case 1:
        return shake;
    case 2:
        return -shake;
    default:
        return 0.0f;
    }
}

static void M_SetShake(const float shake)
{
    const float x = M_ShakeAxis(shake);
    const float y = M_ShakeAxis(shake);
    Anm_SetShake(x, y);
}

// Ends without clearing the offset; the next calc and th08/ascii's draw
// clear it.
static CHAIN_STATUS M_Shake(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (g_Session->fight.deathbomb_freeze) {
        return CHAIN_CONTINUE;
    }
    if (m_StopFrames != 0) {
        return CHAIN_REMOVE;
    }
    Timer_TickAt(&effect->timer, GameTime_GetSpeed());
    if (effect->timer.current >= effect->duration) {
        return CHAIN_REMOVE;
    }
    const float shake = Timer_GetFloat(&effect->timer)
            * (float)(effect->shake_to - effect->shake_from)
            / (float)effect->duration
        + (float)effect->shake_from;
    M_SetShake(shake);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_ShakeRamp(void *const arg)
{
    M_EFFECT *const effect = arg;
    if (g_Session->fight.deathbomb_freeze) {
        return CHAIN_CONTINUE;
    }
    if (g_Session->run.stage_frames <= 1) {
        return CHAIN_REMOVE;
    }
    Timer_TickAt(&effect->timer, GameTime_GetSpeed());
    const int32_t time = effect->timer.current;
    const int32_t end = effect->rise + effect->hold + effect->fall;
    float shake;
    if (time < effect->rise) {
        shake = Timer_GetFloat(&effect->timer) / (float)effect->rise;
    } else if (time < effect->rise + effect->hold) {
        shake = 1.0f;
    } else if (time < end) {
        shake =
            ((float)end - Timer_GetFloat(&effect->timer)) / (float)effect->fall;
    } else {
        return CHAIN_REMOVE;
    }
    M_SetShake((float)effect->duration * shake);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_LoadingFade(void *const arg)
{
    M_EFFECT *const effect = arg;
    const float time = Timer_GetFloat(&effect->timer);
    if (!effect->finishing) {
        if (effect->duration != 0
            && effect->timer.current <= effect->duration) {
            effect->alpha = X87_Ftol(time * 128.0f / (float)effect->duration);
        }
    } else if (effect->timer.current <= M_LOADING_END_FRAMES) {
        effect->alpha =
            0x80 - X87_Ftol(time * 128.0f / (float)M_LOADING_END_FRAMES);
    } else {
        return CHAIN_REMOVE;
    }
    Timer_TickAt(&effect->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static M_EFFECT *M_Start(
    CHAIN_STATUS (*const update)(void *), const bool draws,
    const int16_t draw_priority, const M_EFFECT *const setup)
{
    // Unbounded, as the original's: a bomb can start a shake every frame.
    M_EFFECT *const effect = Mem_Dup(setup, sizeof(*setup));
    Chain_InitElem(&effect->calc, update, effect);
    effect->calc.added = M_Added;
    effect->calc.deleted = M_Deleted;
    Chain_InitElem(&effect->draw, M_Draw, effect);
    ASSERT(IS_OK(Chain_AddCalc(&effect->calc, M_CALC_PRIORITY)));
    if (draws) {
        ASSERT(IS_OK(Chain_AddDraw(&effect->draw, draw_priority)));
    }
    return effect;
}

void ScreenEffect_FadeIn(const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeIn, true, M_DRAW_PRIORITY,
        &(M_EFFECT) { .duration = duration, .color = color });
}

void ScreenEffect_Shake(
    const int32_t duration, const int32_t from, const int32_t to)
{
    M_Start(
        M_Shake, false, M_DRAW_PRIORITY,
        &(M_EFFECT) {
            .duration = duration, .shake_from = from, .shake_to = to });
}

void ScreenEffect_ShakeRamp(
    const int32_t amplitude, const int32_t rise, const int32_t hold,
    const int32_t fall)
{
    M_Start(
        M_ShakeRamp, false, M_DRAW_PRIORITY,
        &(M_EFFECT) {
            .duration = amplitude, .rise = rise, .hold = hold, .fall = fall });
}

void ScreenEffect_FadeOut(const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeOut, true, M_DRAW_PRIORITY,
        &(M_EFFECT) {
            .duration = duration, .color = color, .area = M_AREA_PLAY });
}

void ScreenEffect_FadeOutScreen(const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeOut, true, M_DRAW_PRIORITY,
        &(M_EFFECT) { .duration = duration, .color = color });
}

void ScreenEffect_Flash(
    const int32_t duration, const int32_t count, const uint32_t color)
{
    M_Start(
        M_Flash, true, M_DRAW_PRIORITY,
        &(M_EFFECT) { .duration = duration,
                      .color = color & 0xffffff,
                      .flashes = count,
                      .flash_alpha = (int32_t)(color >> 24),
                      .area = M_AREA_PLAY });
}

void ScreenEffect_StartLoadingFade(void)
{
    if (m_LoadingFade == nullptr) {
        m_LoadingFade = M_Start(
            M_LoadingFade, true, M_LOADING_DRAW_PRIORITY,
            &(M_EFFECT) { .duration = M_LOADING_FRAMES });
    }
}

void ScreenEffect_EndLoadingFade(void)
{
    if (m_LoadingFade != nullptr) {
        m_LoadingFade->finishing = true;
        Timer_Set(&m_LoadingFade->timer, 0);
        m_LoadingFade = nullptr;
    }
}

void ScreenEffect_StopFor(const int32_t frames)
{
    m_StopFrames = frames;
}

void ScreenEffect_CountFrame(void)
{
    if (m_StopFrames != 0) {
        m_StopFrames--;
    }
}
