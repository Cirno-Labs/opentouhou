#include "th11/gui/state.h"

#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/gui/dialogue.h"
#include "th11/gui/draw.h"
#include "th11/screen_effect.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/assert.h"
#include "core/base/hook.h"

#include <string.h>

#define M_LAYER 22
#define M_GAUGE_FLAGS 0x1c0u
#define M_MARKER_FLAGS 6u
#define M_SCORE_STEP_MAX 578910
#define M_SCORE_EXTEND 1000000000
#define M_STAGE_CLEAR_HOLD_FRAMES 120

static GUI m_Gui;
static GUI_MSG_FILE m_CachedMsg;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_FrontElem;
static CHAIN_ELEM m_DrawElem;

const GUI *const g_Gui = &m_Gui;

static int32_t M_Add(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left + (uint32_t)right);
}

static int32_t M_Subtract(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left - (uint32_t)right);
}

static int32_t M_Multiply(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left * (uint32_t)right);
}

static ANM_ID M_Spawn(const int32_t slot, const int32_t script)
{
    return Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, slot, script, M_LAYER);
}

static void M_ReleaseEmbedded(void)
{
    Anm_InitVm(&m_Gui.marker);
    for (int32_t i = 3; i >= 0; i--) {
        Anm_InitVm(&m_Gui.gauges[i]);
    }
    for (int32_t i = 1; i >= 0; i--) {
        Anm_InitVm(&m_Gui.timer_digits[i]);
    }
    for (int32_t i = GUI_LIVES_MAX - 1; i >= 0; i--) {
        Anm_InitVm(&m_Gui.lives[i]);
    }
}

static void M_Delete(void *const arg)
{
    Gui_Remove(false);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    Gui_Update();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawFront(void *const arg)
{
    Gui_DrawFront(&m_Gui);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    Gui_Draw(&m_Gui);
    return CHAIN_CONTINUE;
}

static void M_UpdateGauge(void)
{
    if ((m_Gui.flags & GUI_FLAG_GAUGE_DIMMED) == 0) {
        if (m_Gui.player_pos->y > 416.0 && m_Gui.player_pos->x < -64.0f) {
            for (int32_t i = 0; i < 4; i++) {
                m_Gui.gauges[i].pending_interrupt = 3;
            }
            m_Gui.flags |= GUI_FLAG_GAUGE_DIMMED;
        }
    } else if (m_Gui.player_pos->y < 400.0 || m_Gui.player_pos->x > -64.0f) {
        for (int32_t i = 0; i < 4; i++) {
            m_Gui.gauges[i].pending_interrupt = 2;
        }
        m_Gui.flags &= ~GUI_FLAG_GAUGE_DIMMED;
    }
    for (int32_t i = 0; i < 4; i++) {
        Anm_Step(&m_Gui.gauges[i]);
    }
    int32_t percent = M_Multiply(g_Session->gauge.value, 100) / 10000;
    if (m_Gui.timer.current >= 20) {
        const uint32_t phase = percent < 100 //
            ? 0u
            : percent < 110 //
                ? 0x40u
                : percent < 120 //
                    ? 0x80u
                    : 0xc0u;
        if ((m_Gui.flags & M_GAUGE_FLAGS) != phase) {
            const int16_t event = percent < 100 //
                ? 7
                : percent < 110 //
                    ? 8
                    : percent < 120 //
                        ? 9
                        : 10;
            m_Gui.gauges[1].pending_interrupt = event;
            m_Gui.gauges[2].pending_interrupt = event;
        }
        m_Gui.flags = (m_Gui.flags & ~M_GAUGE_FLAGS) | phase;
    }
    percent = g_Session->gauge.value >= 10000
        ? 100
        : M_Multiply(g_Session->gauge.value, 100) / 10000;
    const int32_t tens = percent / 10;
    double right = tens * 4.0 * 0.001953125;
    right += m_Gui.gauges[1].uv[0].x + 0.017578125;
    m_Gui.gauges[1].uv[1].x = (float)right;
    m_Gui.gauges[1].uv[3].x = (float)right;
    m_Gui.gauges[1].sprite_width = (float)(tens * 4 + 9.0);
    m_Gui.gauges[1].scale_changed = true;
    m_Gui.gauges[2].sprite_width = 0.0f;
    m_Gui.gauges[2].scale_changed = true;
}

static void M_UpdateCountdown(void)
{
    const int32_t seconds = m_Gui.boss.seconds;
    const int32_t previous = m_Gui.boss.previous_seconds;
    int16_t event = 0;
    if (seconds < previous) {
        if (seconds < 5) {
            event = 9;
            Sound_PlayEffect(0x24);
        } else if (seconds < 10) {
            event = 8;
            Sound_PlayEffect(0x1b);
        }
    } else if (seconds > previous) {
        event = 7;
    }
    if (event != 0) {
        m_Gui.timer_digits[0].pending_interrupt = event;
        m_Gui.timer_digits[1].pending_interrupt = event;
    }
    if (seconds != previous) {
        Anm_SetSprite(&m_Gui.timer_digits[0], seconds / 10 + 0xf3);
        Anm_SetSprite(&m_Gui.timer_digits[1], seconds % 10 + 0xf3);
    }
    m_Gui.boss.previous_seconds = seconds;
}

static int32_t M_GetNameScript(void)
{
    const bool late = g_Session->timeline.base >= 24;
    switch (g_Session->run.stage) {
    case STAGE_1:
        return late ? 0x6a : 0x69;
    case STAGE_2:
        return late ? 0x6b : -1;
    case STAGE_3:
        return late ? 0x6c : -1;
    case STAGE_4:
        return late ? 0x6d : -1;
    case STAGE_5:
        return late ? 0x6e : -1;
    case STAGE_6:
        return late ? 0x6f : 0x6e;
    case STAGE_EXTRA:
        return late ? 0x71 : 0x70;
    default:
        return 0x69;
    }
}

static void M_UpdateBoss(void)
{
    if (!m_Gui.boss.present || m_Gui.boss.blocked || Gui_IsMsgRunning()) {
        Anm_Interrupt(m_Gui.boss.name, 1);
        m_Gui.boss.name = 0;
        m_Gui.boss.gauge = 0;
        for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
            m_Gui.boss.sections[i].ratio = 0;
        }
        return;
    }
    m_Gui.boss.target = (float)m_Gui.boss.life / m_Gui.boss.maximum;
    if (m_Gui.boss.gauge < m_Gui.boss.target) {
        m_Gui.boss.gauge = (float)(m_Gui.boss.gauge + (double)0.025f);
    }
    if (m_Gui.boss.gauge > m_Gui.boss.target) {
        m_Gui.boss.gauge = m_Gui.boss.target;
    }
    int16_t event = 0;
    if ((m_Gui.flags & GUI_FLAG_BOSS_DIMMED) != 0) {
        if (m_Gui.player_pos->y >= 80.0f || m_Gui.player_pos->x > 0.0f) {
            event = 2;
            m_Gui.flags &= ~GUI_FLAG_BOSS_DIMMED;
        }
    } else if (m_Gui.player_pos->y <= 64.0f && m_Gui.player_pos->x < -64.0f) {
        event = 3;
        m_Gui.flags |= GUI_FLAG_BOSS_DIMMED;
    }
    if (event != 0) {
        for (int32_t i = 0; i < m_Gui.boss.lives; i++) {
            Anm_Interrupt(m_Gui.boss.stars[i], event);
        }
        Anm_Interrupt(m_Gui.boss.name, event);
    }
    if (m_Gui.boss.name == 0) {
        const int32_t script = M_GetNameScript();
        if (script >= 0) {
            m_Gui.boss.name = M_Spawn(GUI_SLOT, script);
        }
    }
    for (int32_t i = 0; i < GUI_BOSS_LIVES_MAX; i++) {
        if (i < m_Gui.boss.lives) {
            if (m_Gui.boss.stars[i] == 0) {
                m_Gui.boss.stars[i] = M_Spawn(GUI_SLOT, i + 0x2e);
            }
        } else if (m_Gui.boss.stars[i] != 0) {
            Anm_Interrupt(m_Gui.boss.stars[i], 1);
            m_Gui.boss.stars[i] = 0;
        }
    }
}

static void M_UpdateMarker(void)
{
    if (!m_Gui.boss.present || !m_Gui.boss.marker.shown) {
        return;
    }
    const int32_t phase = (int32_t)((m_Gui.flags >> 1) & 3u);
    const int32_t life = m_Gui.boss.marker.life_to_interrupt;
    const bool spell = m_Gui.boss.marker.spell_card;
    bool change = false;
    if (phase == 0) {
        change = life < (spell ? 2000 : 700);
    } else if (phase == 1) {
        change = life < (spell ? 1000 : 400);
    } else if (phase == 2) {
        change = life < (spell ? 400 : 200);
    } else {
        change = life > (spell ? 400 : 200);
    }
    if (change) {
        m_Gui.marker.pending_interrupt = (int16_t)(phase + 7);
        m_Gui.flags =
            (m_Gui.flags & ~M_MARKER_FLAGS) | (uint32_t)((phase + 1) % 4) << 1;
    }
    Anm_Step(&m_Gui.marker);
    m_Gui.marker.pos_offset.x = (float)(m_Gui.boss.marker.x + 32.0 + 192.0);
    m_Gui.marker.pos_offset.y = 480.0f;
    float distance = m_Gui.boss.marker.x - m_Gui.player_pos->x;
    if (distance < 0) {
        distance = -distance;
    }
    uint8_t alpha = 255;
    if (distance < 64.0f) {
        const int8_t delta = (int8_t)(distance * -191.0 * 0.015625);
        alpha = (uint8_t)(0x40 - delta);
    }
    if (m_Gui.boss.marker.x < -192.0f || m_Gui.boss.marker.x > 192.0f) {
        alpha = 0;
    }
    m_Gui.marker.color =
        (m_Gui.marker.color & 0xffffffu) | (uint32_t)alpha << 24;
}

static void M_ShowBanner(ANM_ID *const id, const int32_t script)
{
    Anm_Remove(id);
    *id = M_Spawn(GUI_SLOT, script);
}

static void M_ShowSpellCaption(const int32_t script)
{
    M_ShowBanner(&m_Gui.caption, script);
    m_Gui.spell_time_shown = true;
    m_Gui.spell_time_caption = M_Spawn(GUI_SLOT, 0x47);
}

RESULT Gui_Register(const VEC3 *const player_pos)
{
    if (m_Gui.registered) {
        Gui_Remove(false);
    }
    FAIL_IF(player_pos == nullptr, "HUD player position is missing");
    FAIL_IF(
        Anm_GetFile(ASCII_SLOT) == nullptr || Anm_GetFile(0) == nullptr,
        "HUD common animation files are missing");
    const bool had_front = Anm_GetFile(GUI_SLOT) != nullptr;
    const bool had_logo = Anm_GetFile(GUI_LOGO_SLOT) != nullptr;
    memset(&m_Gui, 0, sizeof(m_Gui));
    m_Gui.player_pos = player_pos;
    m_Gui.enemy_anm_slot = -1;
    RESULT result = Anm_LoadCached(GUI_SLOT, "front.anm");
    if (IS_OK(result)) {
        result = Gui_LoadStage();
    }
    if (!IS_OK(result)) {
        GuiMsg_Free(&m_Gui.msg.file);
        if (!had_front) {
            Anm_Free(GUI_SLOT);
        }
        if (!had_logo) {
            Anm_Free(GUI_LOGO_SLOT);
        }
        memset(&m_Gui, 0, sizeof(m_Gui));
        return result;
    }
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    Chain_InitElem(&m_FrontElem, M_DrawFront, nullptr);
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_Gui.registered = true;
    result = Chain_AddCalc(&m_CalcElem, 24);
    if (IS_OK(result)) {
        result = Chain_AddDraw(&m_FrontElem, 57);
    }
    if (IS_OK(result)) {
        result = Chain_AddDraw(&m_DrawElem, 42);
    }
    if (!IS_OK(result)) {
        Gui_Remove(false);
        if (!had_front) {
            Anm_Free(GUI_SLOT);
        }
        if (!had_logo) {
            Anm_Free(GUI_LOGO_SLOT);
        }
        return result;
    }
    m_CalcElem.deleted = M_Delete;
    return OK;
}

void Gui_Remove(const bool keep_stage_resources)
{
    m_CalcElem.deleted = nullptr;
    if (m_Gui.registered) {
        Gui_EndStage(keep_stage_resources);
        Chain_Remove(&m_CalcElem);
        Chain_Remove(&m_FrontElem);
        Chain_Remove(&m_DrawElem);
        Anm_Remove(&m_Gui.replay_caption);
        Anm_Remove(&m_Gui.transition_caption);
        for (int32_t i = 0; i < GUI_BONUS_DIGITS; i++) {
            Anm_Remove(&m_Gui.bonus_digits[i]);
        }
        Anm_RemoveFile(GUI_SLOT);
        M_ReleaseEmbedded();
        memset(&m_Gui, 0, sizeof(m_Gui));
    } else if (!keep_stage_resources) {
        GuiMsg_Free(&m_Gui.msg.file);
        Anm_Free(GUI_LOGO_SLOT);
    }
    if (!keep_stage_resources) {
        GuiMsg_Free(&m_CachedMsg);
    }
}

void Gui_EndStage(const bool keep_stage_resources)
{
    if (keep_stage_resources) {
        Anm_RemoveFile(GUI_LOGO_SLOT);
    } else {
        Anm_Free(GUI_LOGO_SLOT);
    }
    Gui_EndMsg(&m_Gui);
    if (keep_stage_resources) {
        if (m_Gui.msg.file.scripts != nullptr) {
            GuiMsg_Free(&m_CachedMsg);
            m_CachedMsg = m_Gui.msg.file;
            memset(&m_Gui.msg.file, 0, sizeof(m_Gui.msg.file));
        }
    } else {
        GuiMsg_Free(&m_Gui.msg.file);
        GuiMsg_Free(&m_CachedMsg);
    }
    m_CalcElem.disabled = false;
    Anm_Remove(&m_Gui.caption);
    Anm_Remove(&m_Gui.status);
    Anm_Remove(&m_Gui.boss.name);
    memset(m_Gui.boss.stars, 0, sizeof(m_Gui.boss.stars));
    for (int32_t i = 0; i < GUI_BONUS_DIGITS; i++) {
        Anm_Remove(&m_Gui.bonus_digits[i]);
    }
    m_Gui.flags |= M_GAUGE_FLAGS;
    m_Gui.boss.lives = 0;
}

void Gui_ClearStageResources(const bool keep_stage_resources)
{
    Gui_EndMsg(&m_Gui);
    if (!keep_stage_resources) {
        Anm_Free(GUI_LOGO_SLOT);
        GuiMsg_Free(&m_Gui.msg.file);
        GuiMsg_Free(&m_CachedMsg);
    }
}

RESULT Gui_LoadStage(void)
{
    FAIL_IF(
        m_Gui.msg.script != nullptr,
        "end the running dialogue before loading its stage");
    const SESSION_STAGE_ROUTE *const route = Session_GetRoute();
    FAIL_IF(
        route == nullptr || route->logo_anm_path == nullptr,
        "HUD stage route is missing");
    MUST(Anm_LoadCached(GUI_LOGO_SLOT, route->logo_anm_path));
    GuiMsg_Free(&m_Gui.msg.file);
    if (m_CachedMsg.scripts != nullptr) {
        m_Gui.msg.file = m_CachedMsg;
        memset(&m_CachedMsg, 0, sizeof(m_CachedMsg));
    } else {
        MUST(GuiMsg_Load(
            g_Session->run.stage, g_Session->run.character,
            g_Session->run.partner, &m_Gui.msg.file));
    }
    FrameTimer_Reset(&m_Gui.timer);
    m_Gui.displayed_score = g_Session->score.value;
    m_Gui.boss.seconds = -1;
    m_Gui.boss.previous_seconds = -1;
    return OK;
}

void Gui_StartStage(
    const bool skip_logo, const bool show_replay_caption,
    const int32_t stage_bonus)
{
    Gui_SetEnabled(false);
    if (m_Gui.frame == 0) {
        m_Gui.frame = M_Spawn(GUI_SLOT, 0);
    }
    if (!m_Gui.lives[0].visible) {
        for (int32_t i = 0; i < GUI_LIVES_MAX; i++) {
            Anm_StartScript(&m_Gui.lives[i], GUI_SLOT, i + 10);
        }
        for (int32_t i = 0; i < 4; i++) {
            Anm_StartScript(&m_Gui.gauges[i], GUI_SLOT, i + 0x20);
        }
        for (int32_t i = 0; i < 2; i++) {
            Anm_StartScript(&m_Gui.timer_digits[i], ASCII_SLOT, i + 3);
        }
    }
    Gui_RefreshLives();
    if (!skip_logo && !g_Session->run.in_demo) {
        M_Spawn(GUI_LOGO_SLOT, 0);
        M_Spawn(GUI_LOGO_SLOT, 1);
    }
    if (g_Session->run.in_demo) {
        M_Spawn(GUI_SLOT, 0x46);
    }
    Anm_StartScript(&m_Gui.marker, ASCII_SLOT, 0);
    if (g_Session->run.stage == STAGE_1 && !g_Session->run.in_replay
        && stage_bonus == 0) {
        M_Spawn(GUI_SLOT, 0x2c);
    }
    if (show_replay_caption) {
        m_Gui.replay_caption =
            M_Spawn(GUI_SLOT, g_Session->run.difficulty + 0x39);
        Anm_Interrupt(m_Gui.replay_caption, 3);
    }
    m_Gui.difficulty_caption =
        M_Spawn(GUI_SLOT, g_Session->run.difficulty + 0x3e);
    Anm_Interrupt(m_Gui.replay_caption, 3);
    m_Gui.boss.lives = 0;
}

void Gui_SetEnabled(const bool enabled)
{
    m_CalcElem.disabled = !enabled;
    m_FrontElem.disabled = !enabled;
    m_DrawElem.disabled = !enabled;
}

void Gui_Update(void)
{
    ASSERT(m_Gui.player_pos != nullptr);
    Gui_TickStageClear();
    if ((m_Gui.flags & GUI_FLAG_ENDING) != 0) {
        m_Gui.clear_frames = M_Add(m_Gui.clear_frames, 1);
        if (m_Gui.clear_frames == 180) {
            ScreenEffect_FadeOut(67, 200, 0);
        }
        if (m_Gui.clear_frames >= 380) {
            Hook_Call(GUI_EVENT_CLEAR_FINISHED, nullptr);
        }
    }
    if (m_Gui.spell_time_shown
        && Anm_Find(m_Gui.spell_time_caption) == nullptr) {
        m_Gui.spell_time_caption = 0;
        m_Gui.spell_time_shown = false;
    }
    for (int32_t i = 0; i < GUI_LIVES_MAX; i++) {
        Anm_Step(&m_Gui.lives[i]);
    }
    for (int32_t i = 0; i < 2; i++) {
        Anm_Step(&m_Gui.timer_digits[i]);
    }
    M_UpdateGauge();
    if (m_Gui.boss.present && !m_Gui.boss.blocked && !Gui_IsMsgRunning()
        && m_Gui.boss.seconds >= 0) {
        M_UpdateCountdown();
    }
    M_UpdateBoss();
    if (Gui_IsMsgRunning()) {
        if (Gui_RunMsg(&m_Gui)) {
            Gui_EndMsg(&m_Gui);
        } else {
            FrameTimer_Tick(&m_Gui.msg.elapsed, GameTime_GetSpeed());
        }
    }
    M_UpdateMarker();
    FrameTimer_Tick(&m_Gui.timer, GameTime_GetSpeed());
}

void Gui_UpdateScore(void)
{
    const int32_t value = g_Session->score.value;
    if (value != m_Gui.displayed_score) {
        const int32_t difference = M_Subtract(value, m_Gui.displayed_score);
        int32_t step = difference / 32;
        if (step >= M_SCORE_STEP_MAX) {
            step = M_SCORE_STEP_MAX;
        } else if (step == 0) {
            step = 1;
        }
        if (m_Gui.score_velocity < step) {
            m_Gui.score_velocity = step;
        }
        if (m_Gui.score_velocity > difference) {
            m_Gui.score_velocity = difference;
        }
        m_Gui.displayed_score =
            M_Add(m_Gui.displayed_score, m_Gui.score_velocity);
        if (m_Gui.displayed_score >= value) {
            m_Gui.score_velocity = 0;
        }
    }
    if (g_Session->score.high < m_Gui.displayed_score) {
        Session_RaiseHighScore(m_Gui.displayed_score);
        if (!g_Session->score.raised) {
            Gui_ShowHighScoreBanner();
        }
    }
    if ((m_Gui.flags & GUI_FLAG_NO_EXTENDS) == 0
        && m_Gui.displayed_score >= M_SCORE_EXTEND) {
        const bool awarded = Session_Extend();
        if (awarded) {
            Sound_PlayEffect(0x2c);
            Gui_ShowExtendBanner();
        }
        Gui_RefreshLives();
    }
}

void Gui_ShowBoss(void)
{
    m_Gui.boss.present = true;
}

void Gui_HideBoss(void)
{
    m_Gui.boss.present = false;
}

void Gui_SetBossBlocked(const bool blocked)
{
    m_Gui.boss.blocked = blocked;
}

void Gui_ShowBossHealth(const int32_t life, const int32_t maximum)
{
    ASSERT(maximum != 0);
    m_Gui.boss.life = life;
    m_Gui.boss.maximum = maximum;
}

void Gui_ShowBossLives(const int32_t lives)
{
    ASSERT(lives >= 0 && lives <= GUI_BOSS_LIVES_MAX);
    m_Gui.boss.lives = lives;
}

void Gui_ShowBossSeconds(const int32_t seconds, const int32_t hundredths)
{
    m_Gui.boss.seconds = seconds > 99 ? 99 : seconds;
    m_Gui.boss.hundredths = seconds > 99 ? 99 : hundredths;
}

void Gui_ClearBossSections(void)
{
    memset(m_Gui.boss.sections, 0, sizeof(m_Gui.boss.sections));
}

void Gui_ShowBossSection(
    const int32_t index, const float ratio, const int32_t color)
{
    ASSERT(index >= 0 && index < GUI_BOSS_SECTION_COUNT);
    m_Gui.boss.sections[index].ratio = ratio;
    m_Gui.boss.sections[index].color = color;
}

void Gui_ShowBossMarker(
    const float x, const int32_t life_to_interrupt, const bool spell_card)
{
    m_Gui.boss.marker.shown = true;
    m_Gui.boss.marker.x = x;
    m_Gui.boss.marker.life_to_interrupt = life_to_interrupt;
    m_Gui.boss.marker.spell_card = spell_card;
}

void Gui_HideBossMarker(void)
{
    m_Gui.boss.marker.shown = false;
}

void Gui_SetSpellTime(
    const bool present, const int32_t frames, const int32_t encoded_best)
{
    m_Gui.spell.present = present;
    m_Gui.spell.frames = frames;
    m_Gui.spell.encoded_best = encoded_best;
}

void Gui_SetReplayClear(const bool cleared)
{
    m_Gui.replay_cleared = cleared;
}

void Gui_SetEnemyAnmSlot(const int32_t slot)
{
    m_Gui.enemy_anm_slot = slot;
}

void Gui_RefreshLives(void)
{
    int32_t i = 0;
    for (; i < g_Session->player.lives; i++) {
        ASSERT(i < GUI_LIVES_MAX);
        m_Gui.lives[i].shown = true;
        m_Gui.lives[i].pending_interrupt = 2;
    }
    if (i >= GUI_LIVES_MAX) {
        return;
    }
    ASSERT(i >= 0);
    m_Gui.lives[i].shown = true;
    m_Gui.lives[i].pending_interrupt =
        (int16_t)M_Add(g_Session->player.fragments, 7);
    for (i++; i < GUI_LIVES_MAX; i++) {
        m_Gui.lives[i].shown = false;
    }
}

void Gui_ShowFullPowerBanner(void)
{
    M_ShowBanner(&m_Gui.status, 0x26);
}

void Gui_ShowHighScoreBanner(void)
{
    M_ShowBanner(&m_Gui.status, 0x27);
}

void Gui_ShowExtendBanner(void)
{
    M_ShowBanner(&m_Gui.status, 0x28);
}

void Gui_ShowStageClearCaption(void)
{
    M_ShowBanner(&m_Gui.caption, 0x29);
}

void Gui_ShowSpellFailedPopup(void)
{
    M_ShowSpellCaption(0x25);
}

void Gui_EndCaption(void)
{
    Anm_Interrupt(m_Gui.caption, 1);
}

void Gui_ShowSpellCardBonus(int32_t bonus)
{
    M_ShowBanner(&m_Gui.caption, 0x24);
    bool visible = false;
    int32_t divisor = 10000000;
    for (int32_t i = 0; i < GUI_BONUS_DIGITS; i++) {
        Anm_Remove(&m_Gui.bonus_digits[i]);
        m_Gui.bonus_digits[i] = M_Spawn(ASCII_SLOT, i + 5);
        const int32_t digit = bonus / divisor;
        bonus %= divisor;
        if (digit != 0) {
            visible = true;
        }
        ANM_VM *const vm = Anm_Find(m_Gui.bonus_digits[i]);
        if (vm != nullptr) {
            Anm_SetSprite(vm, digit + 0xf3);
            vm->shown = visible;
            if (vm->prev_child == nullptr) {
                for (ANM_VM *child = vm->next_child; child != nullptr;
                     child = child->next_child) {
                    child->shown = visible;
                }
            }
        }
        divisor /= 10;
    }
    m_Gui.spell_time_shown = true;
    m_Gui.spell_time_caption = M_Spawn(GUI_SLOT, 0x47);
}

void Gui_BeginStageClear(void)
{
    m_Gui.clear_caption = M_Spawn(GUI_SLOT, 0x48);
    m_Gui.clear_bonus = Session_AddStageBonus();
    m_Gui.flags |= GUI_FLAG_STAGE_CLEAR;
    FrameTimer_Reset(&m_Gui.transition);
}

void Gui_EndStageClear(void)
{
    Anm_Interrupt(m_Gui.clear_caption, 1);
    Anm_Interrupt(m_Gui.transition_caption, 1);
    m_Gui.flags &= ~GUI_FLAG_STAGE_CLEAR;
    FrameTimer_Reset(&m_Gui.transition);
}

void Gui_TickStageClear(void)
{
    if ((m_Gui.flags & GUI_FLAG_STAGE_CLEAR) != 0) {
        FrameTimer_Tick(&m_Gui.transition, GameTime_GetSpeed());
    }
}

bool Gui_IsStageClearHeld(void)
{
    return (m_Gui.flags & GUI_FLAG_STAGE_CLEAR) != 0
        && m_Gui.transition.current < M_STAGE_CLEAR_HOLD_FRAMES;
}

RESULT Gui_StartMsg(const int32_t index)
{
    return Gui_BeginMsg(&m_Gui, index);
}

bool Gui_IsMsgRunning(void)
{
    return m_Gui.msg.script != nullptr;
}

bool Gui_IsEnding(void)
{
    return (m_Gui.flags & GUI_FLAG_ENDING) != 0;
}

int32_t Gui_GetMsgDelay(void)
{
    return m_Gui.msg.delay;
}

void Gui_SetProgress(const int32_t progress)
{
    Session_SetHintBase(progress);
}

void Gui_CommitScore(void)
{
    m_Gui.displayed_score = g_Session->score.value;
    Session_KeepHighScore();
}
