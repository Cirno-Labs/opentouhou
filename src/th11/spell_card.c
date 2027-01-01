#include "th11/spell_card.h"

#include "th11/ascii.h"
#include "th11/bomb.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/file.h"
#include "th11/engine_config.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/playfield.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_time.h"
#include "th11/stage.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/math/common.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 22
#define M_DRAW_PRIORITY 9
#define M_LAYER 22
#define M_TEXT_SLOT 0 // text.anm
#define M_ENEMY_FILE 2 // the ecl/file.h file of the stage's backgrounds
#define M_NAME_SCRIPT 0x4a // of text.anm
#define M_RING_SCRIPT 0x8b // of bullet.anm
#define M_RING_FIRST_PART 0x89 // and the next, of bullet.anm
#define M_FLASH_SCRIPT 0x95 // of bullet.anm
#define M_RECORD_OFFSET 0x3c // of the replay's stage record
#define M_BONUS_LIMIT 100000000
#define M_LAST_PROGRESS 24
#define M_BANNER_END 1
#define M_BANNER_UNDIM 2
#define M_BANNER_DIM 3
#define M_SHOT_MARISA_NITORI (CHARACTER_MARISA * PARTNER_COUNT + 2)

typedef struct {
    int32_t background;
    int32_t caption;
    int32_t effect;
} M_STAGE_SCRIPTS;

// Holds each stage's background scripts, of the M_ENEMY_FILE ANM.
// An effect of -1 spawns no effect.
static const M_STAGE_SCRIPTS m_StageScripts[STAGE_EXTRA + 1] = {
    [STAGE_1] = { 7, 8, 0xb },         [STAGE_2] = { 7, 8, 0xa },
    [STAGE_3] = { 8, 9, 0xb },         [STAGE_4] = { 0xc, 0xd, 0xf },
    [STAGE_5] = { 0x10, 0x11, -1 },    [STAGE_6] = { 0x15, 0x16, 0x17 },
    [STAGE_EXTRA] = { 0xb, 0xc, 0xd },
};

// Hold the scripts of the cards from M_LAST_PROGRESS on.
static const M_STAGE_SCRIPTS m_StageSixLast = { 0x12, 0x11, 0x14 };
static const M_STAGE_SCRIPTS m_ExtraLast = { 7, 8, 0xa };

static SPELL_CARD m_Card;
const SPELL_CARD *const g_SpellCard = &m_Card;

// Points at the player position that the banner dims for.
static const VEC3 *m_PlayerPos;
// Points at the boss position that the ring follows.
static const VEC3 *m_BossPos;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static RESULT M_RequireScript(const int32_t slot, const int32_t script)
{
    const ANM_FILE *const file = Anm_GetFile(slot);
    FAIL_IF(
        file == nullptr || script < 0 || script >= file->script_count
            || file->scripts[script].count == 0,
        "spell animation %d:%d is missing", slot, script);
    return OK;
}

static RESULT M_RequireCommonScripts(void)
{
    MUST(M_RequireScript(ASCII_SLOT, 1));
    MUST(M_RequireScript(ASCII_SLOT, 2));
    MUST(M_RequireScript(M_TEXT_SLOT, M_NAME_SCRIPT));
    MUST(M_RequireScript(ECL_ANM_SLOT_BULLET, M_RING_SCRIPT));
    MUST(M_RequireScript(ECL_ANM_SLOT_BULLET, M_RING_FIRST_PART));
    MUST(M_RequireScript(ECL_ANM_SLOT_BULLET, M_RING_FIRST_PART + 1));
    MUST(M_RequireScript(ECL_ANM_SLOT_BULLET, M_FLASH_SCRIPT));
    return OK;
}

static ANM_ID M_Spawn(const int32_t slot, const int32_t script)
{
    return Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, slot, script, M_LAYER);
}

static void M_PlaceRing(void)
{
    ANM_VM *const vm = Anm_Find(m_Card.ring);
    if (vm != nullptr) {
        Anm_PlaceAt(vm, Playfield_ToScreen(m_Card.ring_pos));
    }
}

static void M_SetRingDuration(const int32_t script, const int32_t frames)
{
    for (ANM_VM *vm = Anm_Find(m_Card.ring); vm != nullptr;
         vm = vm->next_child) {
        if (vm->script_index == script) {
            vm->int_vars[2] = frames;
            return;
        }
    }
    LOG_FATAL("spell ring child %d is missing", script);
}

static M_STAGE_SCRIPTS M_GetStageScripts(const int32_t card)
{
    const int32_t stage = g_Session->run.stage;
    M_STAGE_SCRIPTS scripts = m_StageScripts[stage];
    if (stage == STAGE_1 && card >= 2) {
        scripts.effect = 0xa;
    } else if (stage == STAGE_5 && card >= 0x7a) {
        scripts.effect = 0x13;
    } else if (g_Session->timeline.base >= M_LAST_PROGRESS) {
        if (stage == STAGE_6) {
            scripts = m_StageSixLast;
        } else if (stage == STAGE_EXTRA) {
            scripts = m_ExtraLast;
        }
    }
    return scripts;
}

// Nitori's special runs as a bomb but keeps the capture.
static bool M_IsBombPending(void)
{
    const int32_t shot =
        g_Session->run.character * PARTNER_COUNT + g_Session->run.partner;
    return g_Bomb->running && shot != M_SHOT_MARISA_NITORI;
}

static void M_PublishTime(void)
{
    Gui_SetSpellTime(
        m_Card.registered, m_Card.completed_frames, m_Card.record_code);
}

static void M_Dim(void)
{
    int16_t event = 0;
    if (!m_Card.dimmed) {
        if (m_PlayerPos->y < 96.0f) {
            event = M_BANNER_DIM;
            m_Card.dimmed = true;
        }
    } else if (m_PlayerPos->y > 128.0f) {
        event = M_BANNER_UNDIM;
        m_Card.dimmed = false;
    }
    if (event != 0) {
        for (int32_t i = 0; i < SPELL_CARD_BANNER_COUNT; i++) {
            Anm_Interrupt(m_Card.banners[i], event);
        }
    }
}

static void M_FollowBoss(void)
{
    const VEC3 boss = *m_BossPos;
    const VEC3 delta = {
        boss.x - m_Card.ring_pos.x,
        boss.y - m_Card.ring_pos.y,
        boss.z - m_Card.ring_pos.z,
    };
    const VEC3 scaled = {
        (float)(delta.x * 0.05),
        (float)(delta.y * 0.05),
        (float)(delta.z * 0.05),
    };
    m_Card.ring_pos.x = (float)(m_Card.ring_pos.x + scaled.x);
    m_Card.ring_pos.y = (float)((double)m_Card.ring_pos.y + scaled.y);
    m_Card.ring_pos.z = (float)((double)scaled.z + m_Card.ring_pos.z);
    M_PlaceRing();
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (!m_Card.active) {
        return CHAIN_CONTINUE;
    }
    m_Card.active_frames++;
    if (m_Card.timer.current >= 60) {
        Stage_HideObjects(true);
    }
    // From the fifth second on, the bonus falls evenly to a tenth of
    // start_bonus at the end of the card's frames.
    if (m_Card.timer.current >= 300 && !m_Card.bonus_frozen) {
        const int32_t divisor = m_Card.frames - 300;
        ASSERT(divisor != 0);
        const int32_t reduction =
            (m_Card.start_bonus - m_Card.start_bonus / 10) / divisor;
        const int32_t score = m_Card.bonus - reduction;
        m_Card.bonus = score - score % 10;
    }
    Anm_Step(&m_Card.background);
    Anm_Step(&m_Card.caption);
    FrameTimer_Tick(&m_Card.timer, GameTime_GetSpeed());
    if (m_Card.timer.current >= 120) {
        M_Dim();
    }
    M_FollowBoss();
    if (m_Card.bomb_pending && !g_Bomb->running) {
        m_Card.bomb_pending = false;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (!m_Card.active) {
        return CHAIN_CONTINUE;
    }
    Anm_DrawSprite(&m_Card.background, Render_GetDraw());
    Anm_DrawSprite(&m_Card.caption, Render_GetDraw());
    const ANM_VM *const vm = Anm_Find(m_Card.banners[2]);
    if (vm == nullptr) {
        m_Card.banners[2] = 0;
        return CHAIN_CONTINUE;
    }
    Ascii_SetOverlay(true);
    Ascii_SetFont(ASCII_FONT_NUMBER);
    Ascii_SetColor(
        (g_AsciiText->color & 0x00ffffffu) | (vm->color & 0xff000000u));
    if (m_Card.capture) {
        Ascii_AddFormat((VEC3) { 265, 51, 0 }, "%.8d", m_Card.bonus);
    } else {
        Ascii_AddString((VEC3) { 279, 51, 0 }, "$");
    }
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->run.character, g_Session->run.partner);
    const SPELL_CARD_HISTORY *const history = &record->spell_cards[m_Card.card];
    Ascii_AddFormat(
        (VEC3) { 360, 51, 0 }, "%.2d/%.2d", history->captures,
        history->attempts);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    Ascii_SetOverlay(false);
    Ascii_SetColor(g_AsciiText->color | 0xff000000u);
    return CHAIN_CONTINUE;
}

static void M_Delete(void *const arg)
{
    for (int32_t i = 0; i < SPELL_CARD_BANNER_COUNT; i++) {
        Anm_Remove(&m_Card.banners[i]);
    }
    Chain_Remove(&m_DrawElem);
    Anm_InitVm(&m_Card.background);
    Anm_InitVm(&m_Card.caption);
    memset(&m_Card, 0, sizeof(m_Card));
    M_PublishTime();
}

RESULT SpellCard_Register(const VEC3 *const player_pos)
{
    SpellCard_Remove();
    FAIL_IF(player_pos == nullptr, "spell card player position is missing");
    MUST(M_RequireCommonScripts());
    memset(&m_Card, 0, sizeof(m_Card));
    m_PlayerPos = player_pos;
    FrameTimer_Reset(&m_Card.timer);
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.disabled = true;
    m_CalcElem.deleted = M_Delete;
    RESULT result = Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
    if (!IS_OK(result)) {
        SpellCard_Remove();
        return result;
    }
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_DrawElem.disabled = true;
    result = Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
    if (!IS_OK(result)) {
        SpellCard_Remove();
        return result;
    }
    m_Card.registered = true;
    M_PublishTime();
    return OK;
}

void SpellCard_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void SpellCard_SetEnabled(const bool enabled)
{
    m_CalcElem.disabled = !enabled;
    m_DrawElem.disabled = !enabled;
}

void SpellCard_Start(
    const int32_t card, const int32_t base, const char *const name,
    const int32_t frames, const VEC3 *const boss_pos)
{
    ASSERT(boss_pos != nullptr);
    ASSERT(card >= 0 && card < SPELL_CARD_COUNT);
    ASSERT(
        g_Session->run.stage >= STAGE_1 && g_Session->run.stage <= STAGE_EXTRA);
    const char *const end = memchr(name, 0, SPELL_CARD_NAME_SIZE);
    ASSERT(end != nullptr);
    const size_t length = (size_t)(end - name);
    const int32_t slot = EnemyEcl_GetAnmSlot(M_ENEMY_FILE);
    const M_STAGE_SCRIPTS scripts = M_GetStageScripts(card);
    char *utf8 = nullptr;
    Result_Log(Cp932_Decode(name, length, &utf8), LOG_LEVEL_WARNING);
    FrameTimer_Reset(&m_Card.timer);
    m_Card.card = card;
    memcpy(m_Card.name, name, length + 1);
    m_Card.bonus_frozen = false;
    m_Card.ring_stopped = false;
    m_Card.active = true;
    m_Card.capture = true;
    if (!g_Session->run.in_replay) {
        Progress_CountSpellAttempt(
            g_Session->run.character, g_Session->run.partner, card, name);
    }
    m_Card.bomb_pending = false;
    if (M_IsBombPending()) {
        m_Card.bomb_pending = true;
    }
    m_Card.clock_set = false;
    m_Card.active_frames = 1;
    m_Card.banners[0] = M_Spawn(ASCII_SLOT, 1);
    m_Card.banners[1] = M_Spawn(M_TEXT_SLOT, M_NAME_SCRIPT);
    m_Card.banners[2] = M_Spawn(ASCII_SLOT, 2);
    ANM_VM *const name_vm = Anm_Find(m_Card.banners[1]);
    ASSERT(name_vm != nullptr);
    const char *const translated =
        EngineConfig_GetSpellName(card, base, nullptr);
    if (translated != nullptr) {
        Result_Log(
            Anm_RenderText(
                name_vm, ANM_TEXT_RIGHT_BY_WIDTH, 0, 0xffffffu, 0,
                ANM_TEXT_GOTHIC, 0, translated),
            LOG_LEVEL_WARNING);
        Mem_Free(utf8);
    } else if (utf8 != nullptr) {
        Result_Log(
            Anm_RenderText(
                name_vm, ANM_TEXT_RIGHT, 0, 0xffffffu, 0, ANM_TEXT_GOTHIC, 0,
                utf8),
            LOG_LEVEL_WARNING);
        Mem_Free(utf8);
    }
    Sound_PlayEffect(SOUND_EFFECT_CARD);
    m_Card.ring = M_Spawn(ECL_ANM_SLOT_BULLET, M_RING_SCRIPT);
    m_BossPos = boss_pos;
    m_Card.ring_pos = *boss_pos;
    M_PlaceRing();
    M_SetRingDuration(M_RING_FIRST_PART, frames);
    M_SetRingDuration(M_RING_FIRST_PART + 1, frames);
    m_Card.frames = frames;
    m_Card.bonus = (g_Session->run.difficulty + g_Session->run.stage) * 1000000;
    m_Card.start_bonus = m_Card.bonus;
    if (m_Card.start_bonus >= M_BONUS_LIMIT) {
        m_Card.start_bonus = M_BONUS_LIMIT - 1;
    }
    M_Spawn(ECL_ANM_SLOT_BULLET, M_FLASH_SCRIPT);
    Anm_StartScript(&m_Card.background, slot, scripts.background);
    Anm_StartScript(&m_Card.caption, slot, scripts.caption);
    if (scripts.effect >= 0) {
        M_Spawn(slot, scripts.effect);
    }
}

void SpellCard_End(void)
{
    if (!m_Card.active) {
        return;
    }
    Stage_HideObjects(false);
    for (int32_t i = 0; i < SPELL_CARD_BANNER_COUNT; i++) {
        Anm_Interrupt(m_Card.banners[i], M_BANNER_END);
    }
    m_Card.active = false;
    m_Card.bomb_pending = false;
    Anm_Remove(&m_Card.ring);
    if (m_Card.capture) {
        Session_AddPoints(m_Card.bonus);
        Gui_ShowSpellCardBonus(m_Card.bonus);
        if (!g_Session->run.in_replay) {
            Progress_CountSpellCapture(
                g_Session->run.character, g_Session->run.partner, m_Card.card);
        }
        Sound_PlayEffect(SOUND_EFFECT_CARD_GET_LOUD);
    } else {
        Gui_ShowSpellFailedPopup();
    }
}

void SpellCard_LoseCapture(void)
{
    if (!m_Card.active) {
        return;
    }
    if (m_Card.timer.current >= 60) {
        m_Card.bonus = 0;
        m_Card.capture = false;
        m_Card.bomb_pending = false;
    } else if (M_IsBombPending()) {
        m_Card.bomb_pending = true;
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
    m_Card.ring_stopped = true;
    Anm_Remove(&m_Card.ring);
}

RESULT SpellCard_SettleTime(const double frame_seconds)
{
    FAIL_IF(!isfinite(frame_seconds), "spell clock is not finite");
    if (m_Card.active) {
        if (!m_Card.clock_set) {
            m_Card.clock_started = frame_seconds;
            m_Card.clock_set = true;
        }
        return OK;
    }
    if (!m_Card.clock_set) {
        return OK;
    }
    FAIL_IF(
        m_Card.record_index < 0 || m_Card.record_index >= SPELL_CARD_TIME_COUNT,
        "spell completion records are full");
    uint8_t *const recording = Replay_GetRecordingStage();
    const uint8_t *const replayed = Replay_GetReplayedStage();
    FAIL_IF(
        g_Session->run.in_replay ? replayed == nullptr : recording == nullptr,
        "spell replay stage record is missing");
    m_Card.completed_frames = m_Card.active_frames;
    const double elapsed = frame_seconds - m_Card.clock_started;
    const double residue = Math_FmodDouble(elapsed, 0.0167);
    double rounded = elapsed - residue;
    if (residue >= 0.00835) {
        rounded += 0.0167;
    }
    const double whole = Math_FloorDouble(rounded);
    int32_t seconds = (int32_t)whole;
    if (seconds >= 1000) {
        seconds = 999;
    }
    const int32_t hundredths = (int32_t)((rounded - whole) * 100.0);
    m_Card.clock_set = false;
    m_Card.record_code = SpellTime_Encode(seconds, hundredths);
    const size_t offset = M_RECORD_OFFSET + (size_t)m_Card.record_index * 4;
    if (!g_Session->run.in_replay) {
        const uint32_t code = (uint32_t)m_Card.record_code;
        for (size_t i = 0; i < 4; i++) {
            recording[offset + i] = (uint8_t)(code >> (i * 8));
        }
    } else {
        uint32_t code = 0;
        for (size_t i = 0; i < 4; i++) {
            code |= (uint32_t)replayed[offset + i] << (i * 8);
        }
        m_Card.record_code = SpellTime_IsValid((int32_t)code)
            ? (int32_t)code
            : SPELL_TIME_INVALID_CODE;
    }
    m_Card.record_index++;
    M_PublishTime();
    return OK;
}
