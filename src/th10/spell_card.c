#include "th10/spell_card.h"

#include "th10/ascii.h"
#include "th10/bullet_pool.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/pool.h"
#include "th10/engine_config.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/player.h"
#include "th10/playfield.h"
#include "th10/progress.h"
#include "th10/render.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 22
#define M_DRAW_PRIORITY 14
#define M_DIGITS_DRAW_PRIORITY 37
#define M_LAYER 15
#define M_TEXT_SLOT 0 // text.anm
#define M_ENEMY_FILE 2 // the ecl/file.h file of the stage's backgrounds
#define M_NAME_COLOR COLOR_ARGB(0, 0xff, 0xff, 0xff)
#define M_BAR_SCRIPT 1 // of ascii.anm, then the bonus bar
#define M_BONUS_BAR_SCRIPT 2
#define M_NAME_SCRIPT 72 // of text.anm
#define M_RING_SCRIPT 417 // of bullet.anm
#define M_RING_PART_SCRIPTS 415 // and 416, which count the time limit
#define M_RING_TIME_VAR 2
#define M_FLASH_SCRIPT 427
#define M_BONUS_DIGIT_SCRIPT 58 // of front.anm
#define M_HISTORY_DIGIT_SCRIPT 66
#define M_DIGIT_SPRITE 30
#define M_NO_BONUS_SPRITE 41
#define M_NO_BONUS_DIGIT 2 // shows M_NO_BONUS_SPRITE once the bonus is lost
#define M_HISTORY_MAX 99
#define M_BONUS_MAX 99999999
#define M_BONUS_LIMIT 100000000
// The frames from which the stage's objects hide, the bonus falls, the
// banner fades under the player and the capture can be lost.
#define M_HIDE_FRAME 60
#define M_FALL_FRAME 300
#define M_DIM_FRAME 120
#define M_LOSE_FRAME 60
#define M_DIM_Y 96.0f
#define M_UNDIM_Y 128.0f
#define M_DIMMED_INTERRUPT 3
#define M_SHOWN_INTERRUPT 2
#define M_END_INTERRUPT 1
#define M_RING_FOLLOW 0.05f
// The progress from which the Extra stage's boss shows its second
// background.
#define M_EXTRA_PROGRESS 24

// Holds the scripts of the stage's enemy ANM file that a card starts: the
// background, its caption, -1 for none, and the effect over them.
typedef struct {
    int32_t background;
    int32_t caption;
    int32_t effect;
} M_STAGE_SCRIPTS;

static const M_STAGE_SCRIPTS m_StageScripts[STAGE_COUNT] = {
    [STAGE_1] = { 12, 11, 15 },     [STAGE_2] = { 14, 15, 17 },
    [STAGE_3] = { 18, 19, 21 },     [STAGE_4] = { 19, 20, 22 },
    [STAGE_5] = { 12, 13, 15 },     [STAGE_6] = { 33, 34, 36 },
    [STAGE_EXTRA] = { 27, 28, 30 },
};

// Holds the Extra stage's scripts before M_EXTRA_PROGRESS.
static const M_STAGE_SCRIPTS m_ExtraFirstScripts = { 38, -1, 40 };

// Holds the effect of stage 1's cards from the third on, and how many
// cards come before it.
#define M_STAGE_1_LATER_EFFECT 14
#define M_STAGE_1_EARLY_CARDS 2

static SPELL_CARD m_Card;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_DigitsDrawElem;

const SPELL_CARD *const g_SpellCard = &m_Card;

static ANM_ID M_Spawn(const int32_t slot, const int32_t script)
{
    return Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, slot, script, M_LAYER);
}

// Moves the ring and its children to pos in the play area.
static void M_MoveRing(void)
{
    ANM_VM *const vm = Anm_Find(m_Card.ring);
    if (vm == nullptr) {
        return;
    }
    Anm_PlaceAt(vm, Playfield_ToScreen(m_Card.ring_pos));
}

// Sets variable M_RING_TIME_VAR of the ring's VM that runs script, itself
// or a child, to frames.
static void M_SetRingTime(const int32_t script, const int32_t frames)
{
    for (ANM_VM *vm = Anm_Find(m_Card.ring); vm != nullptr;
         vm = vm->next_child) {
        if (vm->script_index == script) {
            vm->int_vars[M_RING_TIME_VAR] = frames;
            return;
        }
    }
}

// Draws the name into the banner's name sprite: the engine config's for
// the card or base, placed by its width, or else the card's own,
// converted from Shift-JIS.
static void M_ShowName(const int32_t base)
{
    ANM_VM *const vm = Anm_Find(m_Card.banners[1]);
    if (vm == nullptr) {
        return;
    }
    const char *const translated =
        EngineConfig_GetSpellName(m_Card.card, base, nullptr);
    if (translated != nullptr) {
        Result_Ignore(Anm_RenderTextRightAlignedByWidth(
            vm, M_NAME_COLOR, "%s", translated));
        return;
    }
    char *utf8 = nullptr;
    const char *const end = memchr(m_Card.name, 0, sizeof(m_Card.name));
    const size_t length =
        end != nullptr ? (size_t)(end - m_Card.name) : sizeof(m_Card.name);
    if (!Result_Ignore(Cp932_DecodeText(m_Card.name, length, &utf8))) {
        return;
    }
    Result_Ignore(Anm_RenderTextRightAligned(vm, M_NAME_COLOR, "%s", utf8));
    Mem_Free(utf8);
}

static const M_STAGE_SCRIPTS *M_GetStageScripts(void)
{
    const int32_t stage = g_Session->run.stage;
    if (stage < STAGE_1 || stage > STAGE_EXTRA) {
        return nullptr;
    }
    if (stage == STAGE_EXTRA && g_Gui->msg.progress < M_EXTRA_PROGRESS) {
        return &m_ExtraFirstScripts;
    }
    return &m_StageScripts[stage];
}

// Starts the stage's spell background, its caption and its effect.
static void M_StartBackground(void)
{
    const M_STAGE_SCRIPTS *const scripts = M_GetStageScripts();
    const int32_t slot = EnemyEcl_GetAnmSlot(M_ENEMY_FILE);
    if (scripts == nullptr || slot < 0) {
        return;
    }
    Anm_StartScript(&m_Card.background, slot, scripts->background);
    if (scripts->caption >= 0) {
        Anm_StartScript(&m_Card.caption, slot, scripts->caption);
    }
    int32_t effect = scripts->effect;
    if (g_Session->run.stage == STAGE_1
        && m_Card.card >= M_STAGE_1_EARLY_CARDS) {
        effect = M_STAGE_1_LATER_EFFECT;
    }
    M_Spawn(slot, effect);
}

// Fades the banner and the digits while the player stands under the
// banner, and shows them again once the player leaves a wider band.
static void M_Dim(void)
{
    int16_t interrupt = 0;
    if (!m_Card.dimmed && g_Player->pos.y < M_DIM_Y) {
        interrupt = M_DIMMED_INTERRUPT;
        m_Card.dimmed = true;
    } else if (m_Card.dimmed && g_Player->pos.y > M_UNDIM_Y) {
        interrupt = M_SHOWN_INTERRUPT;
        m_Card.dimmed = false;
    }
    if (interrupt == 0) {
        return;
    }
    for (int32_t i = 0; i < SPELL_CARD_BANNER_COUNT; i++) {
        Anm_Interrupt(m_Card.banners[i], interrupt);
    }
    for (int32_t i = 0; i < SPELL_CARD_BONUS_DIGITS; i++) {
        m_Card.bonus_digits[i].pending_interrupt = interrupt;
    }
    for (int32_t i = 0; i < SPELL_CARD_HISTORY_DIGITS; i++) {
        m_Card.history_digits[i].pending_interrupt = interrupt;
    }
}

static void M_SetDigit(ANM_VM *const vm, const int32_t digit)
{
    Anm_SetSprite(vm, M_DIGIT_SPRITE + digit);
}

// Shows the bonus while the capture holds, or else the sprite of a lost
// bonus.
static void M_StepBonus(void)
{
    if (!m_Card.capture) {
        ANM_VM *const vm = &m_Card.bonus_digits[M_NO_BONUS_DIGIT];
        Anm_SetSprite(vm, M_NO_BONUS_SPRITE);
        Anm_Step(vm);
        return;
    }
    int32_t value = m_Card.bonus;
    int32_t divisor = 10000000;
    for (int32_t i = 0; i < SPELL_CARD_BONUS_DIGITS; i++) {
        M_SetDigit(&m_Card.bonus_digits[i], value / divisor);
        Anm_Step(&m_Card.bonus_digits[i]);
        value %= divisor;
        divisor /= 10;
    }
}

// Shows the captures and the attempts of the card in the history of the
// player's shot, each up to 99.
static void M_StepHistory(void)
{
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->run.character, g_Session->run.shot_type);
    const SPELL_CARD_HISTORY *const history = &record->spell_cards[m_Card.card];
    const int32_t captures = MIN(history->captures, M_HISTORY_MAX);
    M_SetDigit(&m_Card.history_digits[0], captures / 10);
    M_SetDigit(&m_Card.history_digits[1], captures % 10);
    const int32_t attempts = MIN(history->attempts, M_HISTORY_MAX);
    M_SetDigit(&m_Card.history_digits[3], attempts / 10);
    M_SetDigit(&m_Card.history_digits[4], attempts % 10);
    for (int32_t i = 0; i < SPELL_CARD_HISTORY_DIGITS; i++) {
        Anm_Step(&m_Card.history_digits[i]);
    }
}

// Moves the ring a 20th of the way to boss 0.
static void M_FollowBoss(void)
{
    const ENEMY *const boss = g_EnemyPool->bosses[0];
    if (boss == nullptr) {
        return;
    }
    const VEC3 pos = boss->final.pos;
    m_Card.ring_pos.x += (pos.x - m_Card.ring_pos.x) * M_RING_FOLLOW;
    m_Card.ring_pos.y += (pos.y - m_Card.ring_pos.y) * M_RING_FOLLOW;
    m_Card.ring_pos.z += (pos.z - m_Card.ring_pos.z) * M_RING_FOLLOW;
    M_MoveRing();
}

// Runs a frame of the active card: hides the stage's objects after a
// second, lets the bonus fall after five, and steps the banner, the
// digits and the ring.
static CHAIN_STATUS M_Update(void *const arg)
{
    if (!m_Card.active) {
        return CHAIN_CONTINUE;
    }
    if (m_Card.timer.current >= M_HIDE_FRAME) {
        Stage_HideObjects(true);
    }
    if (m_Card.timer.current >= M_FALL_FRAME && !m_Card.bonus_frozen) {
        const int32_t fall = m_Card.start_bonus - m_Card.start_bonus / 10;
        m_Card.bonus -= fall / (m_Card.frames - M_FALL_FRAME);
        m_Card.bonus -= m_Card.bonus % 10;
    }
    Anm_Step(&m_Card.background);
    Anm_Step(&m_Card.caption);
    FrameTimer_Tick(&m_Card.timer, GameTime_GetSpeed());
    if (m_Card.timer.current >= M_DIM_FRAME) {
        M_Dim();
    }
    M_StepBonus();
    M_StepHistory();
    M_FollowBoss();
    return CHAIN_CONTINUE;
}

static void M_Draw(ANM_VM *const vm)
{
    Anm_DrawSprite(vm, Render_GetDraw());
}

static CHAIN_STATUS M_DrawBackground(void *const arg)
{
    if (m_Card.active) {
        M_Draw(&m_Card.background);
        M_Draw(&m_Card.caption);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawDigits(void *const arg)
{
    if (!m_Card.active) {
        return CHAIN_CONTINUE;
    }
    for (int32_t i = 0; i < SPELL_CARD_BONUS_DIGITS; i++) {
        M_Draw(&m_Card.bonus_digits[i]);
    }
    for (int32_t i = 0; i < SPELL_CARD_HISTORY_DIGITS; i++) {
        M_Draw(&m_Card.history_digits[i]);
    }
    return CHAIN_CONTINUE;
}

RESULT SpellCard_Register(void)
{
    memset(&m_Card, 0, sizeof(m_Card));
    m_Card.capture = true;
    FrameTimer_Reset(&m_Card.timer);
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_DrawBackground, nullptr);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    Chain_InitElem(&m_DigitsDrawElem, M_DrawDigits, nullptr);
    return Chain_AddDraw(&m_DigitsDrawElem, M_DIGITS_DRAW_PRIORITY);
}

void SpellCard_Remove(void)
{
    for (int32_t i = 0; i < SPELL_CARD_BANNER_COUNT; i++) {
        Anm_Remove(&m_Card.banners[i]);
    }
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Chain_Remove(&m_DigitsDrawElem);
}

void SpellCard_Start(
    const int32_t card, const int32_t base, const char *const name,
    const int32_t frames)
{
    ASSERT(card >= 0 && card < SPELL_CARD_COUNT);
    const ENEMY *const boss = g_EnemyPool->bosses[0];
    ASSERT(boss != nullptr);
    FrameTimer_Set(&m_Card.timer, 0);
    m_Card.card = card;
    const char *const end = memchr(name, 0, sizeof(m_Card.name) - 1);
    const size_t length =
        end != nullptr ? (size_t)(end - name) : sizeof(m_Card.name) - 1;
    memcpy(m_Card.name, name, length);
    m_Card.name[length] = 0;
    m_Card.active = true;
    m_Card.capture = true;
    m_Card.bonus_frozen = false;
    if (!g_Session->run.in_replay) {
        Progress_CountSpellAttempt(
            g_Session->run.character, g_Session->run.shot_type, card,
            m_Card.name);
    }
    for (int32_t i = 0; i < SPELL_CARD_BONUS_DIGITS; i++) {
        const int32_t script = M_BONUS_DIGIT_SCRIPT + i;
        Anm_StartScript(&m_Card.bonus_digits[i], GUI_SLOT, script);
    }
    for (int32_t i = 0; i < SPELL_CARD_HISTORY_DIGITS; i++) {
        const int32_t script = M_HISTORY_DIGIT_SCRIPT + i;
        Anm_StartScript(&m_Card.history_digits[i], GUI_SLOT, script);
    }
    m_Card.banners[0] = M_Spawn(ASCII_SLOT, M_BAR_SCRIPT);
    m_Card.banners[1] = M_Spawn(M_TEXT_SLOT, M_NAME_SCRIPT);
    m_Card.banners[2] = M_Spawn(ASCII_SLOT, M_BONUS_BAR_SCRIPT);
    M_ShowName(base);
    Sound_PlayEffect(SOUND_EFFECT_CARD);
    m_Card.ring = M_Spawn(BULLET_ANM_SLOT, M_RING_SCRIPT);
    m_Card.ring_pos = boss->final.pos;
    M_MoveRing();
    M_SetRingTime(M_RING_PART_SCRIPTS, frames);
    M_SetRingTime(M_RING_PART_SCRIPTS + 1, frames);
    m_Card.frames = frames;
    m_Card.bonus =
        (g_Session->run.stage * 3 + 10) * g_Session->faith.value * 10;
    m_Card.start_bonus = m_Card.bonus;
    if (m_Card.bonus >= M_BONUS_LIMIT) {
        m_Card.start_bonus = M_BONUS_MAX;
    }
    M_Spawn(BULLET_ANM_SLOT, M_FLASH_SCRIPT);
    M_StartBackground();
}

void SpellCard_End(void)
{
    if (!m_Card.active) {
        return;
    }
    Stage_HideObjects(false);
    for (int32_t i = 0; i < SPELL_CARD_BANNER_COUNT; i++) {
        Anm_Interrupt(m_Card.banners[i], M_END_INTERRUPT);
    }
    m_Card.active = false;
    Anm_Remove(&m_Card.ring);
    if (!m_Card.capture) {
        Gui_ShowSpellFailedPopup();
        return;
    }
    Session_AddPoints(m_Card.bonus);
    Gui_ShowSpellCardBonus(m_Card.bonus);
    if (!g_Session->run.in_replay) {
        Progress_CountSpellCapture(
            g_Session->run.character, g_Session->run.shot_type, m_Card.card);
    }
    Sound_PlayEffect(SOUND_EFFECT_BONUS);
}

void SpellCard_LoseCapture(void)
{
    if (m_Card.timer.current < M_LOSE_FRAME) {
        return;
    }
    m_Card.bonus = 0;
    m_Card.capture = false;
    for (int32_t i = 0; i < SPELL_CARD_BONUS_DIGITS; i++) {
        if (i != M_NO_BONUS_DIGIT) {
            m_Card.bonus_digits[i].shown = false;
        }
    }
}

void SpellCard_TimeOut(void)
{
    if (!m_Card.bonus_frozen) {
        SpellCard_LoseCapture();
    }
}

void SpellCard_FreezeBonus(const bool frozen)
{
    m_Card.bonus_frozen = frozen;
}

void SpellCard_StopRing(void)
{
    Anm_Remove(&m_Card.ring);
}
