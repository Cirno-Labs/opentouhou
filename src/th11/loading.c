#include "th11/loading.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/render.h"

#include <string.h>

#define M_CALC_PRIORITY 3
#define M_DRAW_PRIORITY 53
#define M_SIG_SLOT 1
#define M_TEXT_SLOT 0
#define M_FRONT_SLOT 5
#define M_BULLET_SLOT 6
#define M_LAYER 22
#define M_ASCII_SCRIPT 16

typedef struct {
    LOADING state;
    ANM_ID sig;
    bool registered;
    bool started_sprites;
} M_LOADING;

static M_LOADING m_Loading;

const LOADING *const g_Loading = &m_Loading.state;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static const VEC3 m_AsciiPos = { 480.0f, 392.0f, 0.0f };

static CHAIN_STATUS M_Calc(void *const arg)
{
    if (!m_Loading.state.done) {
        Render_PrepareTargets();
        Ascii_Activate();
        m_Loading.state.done = true;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (!m_Loading.started_sprites) {
        m_Loading.sig =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_SIG_SLOT, 0, M_LAYER);
        Loading_StartSprite();
        m_Loading.started_sprites = true;
    }
    m_Loading.state.frames = (int32_t)((uint32_t)m_Loading.state.frames + 1u);
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    Loading_Remove();
}

static RESULT M_Load(void)
{
    MUST(Anm_LoadCached(M_SIG_SLOT, "sig.anm"));
    MUST(Ascii_Register());
    MUST(Anm_LoadCached(M_TEXT_SLOT, "text.anm"));
    MUST(Anm_LoadCached(M_FRONT_SLOT, "front.anm"));
    MUST(Anm_LoadCached(M_BULLET_SLOT, "bullet.anm"));
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

RESULT Loading_Register(void)
{
    Loading_Remove();
    memset(&m_Loading, 0, sizeof(m_Loading));
    m_Loading.registered = true;
    const RESULT result = M_Load();
    if (!IS_OK(result)) {
        Loading_Remove();
    }
    return result;
}

void Loading_Remove(void)
{
    if (!m_Loading.registered) {
        return;
    }
    m_Loading.registered = false;
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Anm_Remove(&m_Loading.sig);
    Anm_Free(M_FRONT_SLOT);
    Anm_Free(M_BULLET_SLOT);
    Anm_Free(M_SIG_SLOT);
    Ascii_Remove();
    memset(&m_Loading, 0, sizeof(m_Loading));
}

void Loading_StartSprite(void)
{
    Ascii_StartLoadingSprite(M_ASCII_SCRIPT, m_AsciiPos);
}
