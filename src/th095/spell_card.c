#include "th095/spell_card.h"

#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/engine_config.h"
#include "th095/frame_timer.h"
#include "th095/game_time.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/saves.h"
#include "th095/session.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 16
#define M_TEXT_SLOT 0 // text.anm
#define M_BAR_SCRIPT 1 // of ascii.anm
#define M_CAPTION_SCRIPT 30 // of text.anm
#define M_FINISH_INTERRUPT 1
#define M_NAME_KEY 0xaa
#define M_NAME_COLOR 0xffffffu
// The clears stop from this frame of the card, once its background covers
// the play area; the banner leaves over the frames of the finish.
#define M_CLEARS_STOP_FRAME 60
#define M_FINISH_FRAMES 40
// The banner fades to an alpha of 0x40 as Aya comes from y 128 to y 64,
// over 64 pixels.
#define M_DIMMED_ALPHA 0x40
#define M_OPAQUE_ALPHA 0xff
#define M_DIMMED_Y 64.0f
#define M_OPAQUE_Y 128.0f
#define M_FADE_SHIFT 6

// The state that no other module reads.
typedef struct {
    FRAME_TIMER timer; // since the card started or began to finish
    // The clear color while the card stops the clears, restored as it
    // ends.
    uint32_t clear_color;
    // The bar of ascii.anm and the name of text.anm.
    ANM_ID bar;
    ANM_ID caption;
} M_CARD;

static SPELL_CARD m_Card;
static M_CARD m_Private;
static CHAIN_ELEM m_CalcElem;

const SPELL_CARD *const g_SpellCard = &m_Card;

static void M_ShowName(void)
{
    ANM_VM *const vm = Anm_Find(m_Private.caption);
    if (vm == nullptr) {
        return;
    }
    const int32_t card =
        g_Session->level * SCORE_SCENE_STRIDE + g_Session->scene;
    const char *const translated =
        EngineConfig_GetSpellName(card, card, nullptr);
    if (translated != nullptr) {
        Result_Log(
            Anm_RenderTextRightAligned(vm, M_NAME_COLOR, 0, "%s", translated),
            LOG_LEVEL_WARNING);
        return;
    }
    const char *const end = memchr(m_Card.name, '\0', SPELL_CARD_NAME_SIZE);
    const size_t length =
        end == nullptr ? SPELL_CARD_NAME_SIZE : (size_t)(end - m_Card.name);
    char *utf8;
    if (!Result_Log(
            Cp932_DecodeText(m_Card.name, length, &utf8), LOG_LEVEL_WARNING)) {
        return;
    }
    Result_Log(
        Anm_RenderTextRightAligned(vm, M_NAME_COLOR, 0, "%s", utf8),
        LOG_LEVEL_WARNING);
    Mem_Free(utf8);
}

// Returns the banner's alpha for Aya's position.
static uint32_t M_Alpha(void)
{
    const float y = g_Player->pos.y;
    if (y < M_DIMMED_Y) {
        return M_DIMMED_ALPHA;
    }
    if (y < M_OPAQUE_Y) {
        const uint32_t above = (uint32_t)X87_Ftol(y - M_DIMMED_Y);
        return ((above * (M_OPAQUE_ALPHA - M_DIMMED_ALPHA)) >> M_FADE_SHIFT)
            + M_DIMMED_ALPHA;
    }
    return M_OPAQUE_ALPHA;
}

static void M_SetBanner(const ANM_ID id, const bool shown, const uint32_t alpha)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm == nullptr) {
        return;
    }
    vm->shown = shown;
    vm->color = (vm->color & 0x00ffffffu) | alpha << 24;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (m_Card.state == SPELL_CARD_INACTIVE || Anm_IsPhotoTransition()) {
        return CHAIN_CONTINUE;
    }
    if (m_Card.state == SPELL_CARD_FINISHING
        && m_Private.timer.current > M_FINISH_FRAMES) {
        m_Card.state = SPELL_CARD_INACTIVE;
        return CHAIN_CONTINUE;
    }
    if (m_Card.state != SPELL_CARD_FINISHING
        && m_Private.timer.current >= M_CLEARS_STOP_FRAME) {
        const uint32_t color = Render_GetClearColor();
        if (color != 0) {
            m_Private.clear_color = color;
        }
        Render_SetClearColor(0);
    }
    // The banner hides from the captured photo.
    const bool shown = !PhotoPrint_IsCaptureFrame();
    const uint32_t alpha = shown ? M_Alpha() : M_OPAQUE_ALPHA;
    M_SetBanner(m_Private.bar, shown, alpha);
    M_SetBanner(m_Private.caption, shown, alpha);
    FrameTimer_Tick(&m_Private.timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

RESULT SpellCard_Register(void)
{
    memset(&m_Card, 0, sizeof(m_Card));
    memset(&m_Private, 0, sizeof(m_Private));
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void SpellCard_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    if (m_Card.state != SPELL_CARD_INACTIVE) {
        Anm_Remove(&m_Private.bar);
        Anm_Remove(&m_Private.caption);
    }
    memset(&m_Card, 0, sizeof(m_Card));
    memset(&m_Private, 0, sizeof(m_Private));
}

void SpellCard_Start(const uint8_t *const encoded, const VEC3 at)
{
    if (m_Card.state == SPELL_CARD_ACTIVE) {
        Anm_Remove(&m_Private.bar);
        Anm_Remove(&m_Private.caption);
    }
    memset(&m_Card, 0, sizeof(m_Card));
    memset(&m_Private, 0, sizeof(m_Private));
    for (int32_t i = 0; i < SPELL_CARD_NAME_SIZE; i++) {
        m_Card.name[i] = (char)(encoded[i] ^ M_NAME_KEY);
    }
    m_Card.state = SPELL_CARD_ACTIVE;
    m_Private.bar = Anm_SpawnAt(ASCII_SLOT, M_BAR_SCRIPT, at);
    m_Private.caption = Anm_SpawnAt(M_TEXT_SLOT, M_CAPTION_SCRIPT, at);
    M_ShowName();
    m_Private.clear_color = Render_GetClearColor();
}

void SpellCard_End(void)
{
    if (m_Card.state != SPELL_CARD_ACTIVE) {
        return;
    }
    Anm_Interrupt(m_Private.bar, M_FINISH_INTERRUPT);
    Anm_Interrupt(m_Private.caption, M_FINISH_INTERRUPT);
    m_Card.state = SPELL_CARD_FINISHING;
    FrameTimer_Reset(&m_Private.timer);
    Render_SetClearColor(m_Private.clear_color);
}
