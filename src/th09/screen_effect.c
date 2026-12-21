#include "th09/screen_effect.h"

#include "th09/anm.h"
#include "th09/game_time.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/math/x87.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/timer.h"

#define M_CALC_PRIORITY 3
#define M_DRAW_PRIORITY 0x23
#define M_LOADING_DRAW_PRIORITY 1
#define M_LOADING_FRAMES 60
#define M_LOADING_END_FRAMES 8

typedef enum {
    M_AREA_SCREEN,
    M_AREA_PLAY_AREAS, // both sides
} M_AREA;

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    TIMER timer;
    SIDE_ID side;
    int32_t duration;
    int32_t alpha;
    uint32_t color;
    M_AREA area;
    int32_t shake_from;
    int32_t shake_to;
    bool finishing; // the loading fade lightens
} M_EFFECT;

static int32_t m_StopFrames;
static M_EFFECT *m_LoadingFade;
static M_EFFECT *m_DialogueFade;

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
    if (m_DialogueFade == effect) {
        m_DialogueFade = nullptr;
    }
    Mem_Free(effect);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const M_EFFECT *const effect = arg;
    const uint32_t color = (uint32_t)effect->alpha << 24 | effect->color;
    if (effect->area == M_AREA_SCREEN) {
        Anm_DrawRect((GFX_RECT) { 0, 0, 640, 480 }, color);
    } else {
        Anm_DrawRect((GFX_RECT) { 16, 16, 288, 448 }, color);
        Anm_DrawRect((GFX_RECT) { 336, 16, 288, 448 }, color);
    }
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
    // session: holds still while the pause or the continue menu is open.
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

static CHAIN_STATUS M_Shake(void *const arg)
{
    M_EFFECT *const effect = arg;
    // Holds still, drawing no random numbers, while the side is frozen or
    // held.
    if (g_Session->match.frozen[effect->side] || Session_IsHeld()) {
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
    const float x = M_ShakeAxis(shake);
    const float y = M_ShakeAxis(shake);
    Playfield_SetShake(effect->side, (VEC2) { x, y });
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_LoadingFade(void *const arg)
{
    M_EFFECT *const effect = arg;
    const float time = Timer_GetFloat(&effect->timer);
    if (!effect->finishing) {
        if (effect->duration != 0
            && effect->timer.current <= effect->duration) {
            effect->alpha = X87_Ftol(time * 255.0f / (float)effect->duration);
        } else {
            effect->alpha = 0xff;
        }
    } else if (effect->timer.current <= M_LOADING_END_FRAMES) {
        effect->alpha =
            0x80 - X87_Ftol(time * 255.0f / (float)M_LOADING_END_FRAMES);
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
    // Unbounded, as the original's.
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
    const SIDE_ID side, const int32_t duration, const int32_t from,
    const int32_t to)
{
    M_Start(
        M_Shake, false, M_DRAW_PRIORITY,
        &(M_EFFECT) { .side = side,
                      .duration = duration,
                      .shake_from = from,
                      .shake_to = to });
}

void ScreenEffect_FadeOutScreen(const int32_t duration, const uint32_t color)
{
    M_Start(
        M_FadeOut, true, M_DRAW_PRIORITY,
        &(M_EFFECT) { .duration = duration, .color = color });
}

void ScreenEffect_StartDialogueFade(void)
{
    m_DialogueFade = M_Start(
        M_LoadingFade, true, M_DRAW_PRIORITY,
        &(M_EFFECT) { .duration = 300, .color = 0xffffff });
}

void ScreenEffect_EndDialogueFade(void)
{
    if (m_DialogueFade != nullptr) {
        m_DialogueFade->finishing = true;
        Timer_Set(&m_DialogueFade->timer, 0);
        m_DialogueFade = nullptr;
    }
}

void ScreenEffect_StartLoadingFade(const bool play_areas)
{
    if (m_LoadingFade == nullptr) {
        const M_AREA area = play_areas ? M_AREA_PLAY_AREAS : M_AREA_SCREEN;
        m_LoadingFade = M_Start(
            M_LoadingFade, true, M_LOADING_DRAW_PRIORITY,
            &(M_EFFECT) { .duration = M_LOADING_FRAMES, .area = area });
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
