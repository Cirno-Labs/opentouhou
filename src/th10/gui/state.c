#include "th10/gui/state.h"

#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/game_time.h"
#include "th10/gui/draw.h"
#include "th10/player.h"
#include "th10/progress.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "core/base/assert.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 0x18
#define M_LAYER 15
#define M_FULL_POWER_SCRIPT 73
#define M_EXTEND_SCRIPT 75
#define M_FIRST_STAGE_SCRIPT 79
#define M_DIFFICULTY_SCRIPT 107
#define M_PRACTICE_SCRIPT 113
#define M_SCORE_STEP_MAX 0x8d55e
// Shows the ninth digit once a row reaches it, in units of ten.
#define M_NINTH_DIGIT_SCORE 100000000
#define M_HIGH_SCORE_FRAME 20
#define M_TEXT_BOX_SCRIPT 0x5a
#define M_PLAYER_PORTRAIT_SCRIPT 0x1d
#define M_BOSS_PORTRAIT_SCRIPT 0x1e
#define M_LAST_BOSS_PORTRAIT_SCRIPT 0x20
#define M_EXTRA_BOSS_PORTRAIT_SCRIPT 0x25
#define M_HIDE_INTERRUPT 1
#define M_FOCUS_INTERRUPT 2
#define M_UNFOCUS_INTERRUPT 3
#define M_DIM_INTERRUPT 7
#define M_FAST_FADE_SECONDS 2.0f
#define M_SLOW_FADE_SECONDS 8.0f
#define M_BONUS_SCRIPT 71
#define M_FAILED_SCRIPT 72
#define M_BONUS_DIGIT_SCRIPT 39
#define M_DIGIT_SPRITE 8

// Hold the scores, in units of ten, that give the next extend, outside and
// in the Extra stage. The last of each is out of reach.
static const int32_t m_ExtendScores[] = {
    2000000, 4000000, 8000000, 15000000, 1000000000,
};

static const int32_t m_ExtraExtendScores[] = {
    3000000,
    10000000,
    1000000000,
};

// Names the two children of a portrait that show its face, by their
// scripts, and the sprites of face 0 on each.
typedef struct {
    int16_t scripts[2];
    int32_t sprites[2];
} M_FACE;

static const M_FACE m_PlayerFaces[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = { { 0x17, 0x1a }, { 0x34, 0x3c } },
    [CHARACTER_MARISA] = { { 0x17, 0x1a }, { 0x2d, 0x35 } },
};

static const M_FACE m_BossFaces[STAGE_EXTRA + 1] = {
    [STAGE_1] = { { 24, 27 }, { 0x0f, 0x17 } },
    [STAGE_2] = { { 24, 27 }, { 0x15, 0x1e } },
    [STAGE_3] = { { 24, 27 }, { 0x22, 0x2b } },
    [STAGE_4] = { { 24, 27 }, { 0x25, 0x2e } },
    [STAGE_5] = { { 24, 27 }, { 0x16, 0x1f } },
    [STAGE_6] = { { 28, 31 }, { 0x30, 0x39 } },
    [STAGE_EXTRA] = { { 33, 36 }, { 0x44, 0x4d } },
};

// Holds the face of the Extra stage's boss from its second script.
static const M_FACE m_ExtraLaterFace = { { 24, 27 }, { 0x2e, 0x37 } };

// Numbers the scripts of the boss's title in GUI_MSG_BOSS_SLOT.
static const int32_t m_BossTitleScripts[STAGE_EXTRA + 1] = {
    [STAGE_1] = 0x0d, [STAGE_2] = 0x10, [STAGE_3] = 0x14,     [STAGE_4] = 0x15,
    [STAGE_5] = 0x0e, [STAGE_6] = 0x23, [STAGE_EXTRA] = 0x1d,
};

// Places the lines of each speaker, and colors them.
static const VEC3 m_LinePositions[GUI_MSG_SIDE_COUNT] = {
    { 8.0f, 0.0f, 0.0f },
    { 24.0f, 0.0f, 0.0f },
};

static const uint32_t m_LineColors[GUI_MSG_SIDE_COUNT] = {
    0xfff8f08fu,
    0xff8088ffu,
};

static GUI m_Gui;
static GUI_MSG_FILE m_Msg;
static CHAIN_ELEM m_CalcElem;

const GUI *const g_Gui = &m_Gui;

static void M_ClimbScore(void)
{
    const int32_t score = g_Session->score.value;
    if (score == m_Gui.displayed_score) {
        return;
    }
    const int32_t old_displayed = m_Gui.displayed_score;
    int32_t step = (score - m_Gui.displayed_score) / 32;
    if (step >= M_SCORE_STEP_MAX) {
        step = M_SCORE_STEP_MAX;
    } else if (step == 0) {
        step = 1;
    }
    if (m_Gui.score_velocity < step) {
        m_Gui.score_velocity = step;
    }
    if (m_Gui.score_velocity > score - m_Gui.displayed_score) {
        m_Gui.score_velocity = score - m_Gui.displayed_score;
    }
    m_Gui.displayed_score += m_Gui.score_velocity;
    if (m_Gui.displayed_score >= score) {
        m_Gui.score_velocity = 0;
    }
    if (m_Gui.displayed_score >= M_NINTH_DIGIT_SCORE
        && old_displayed < M_NINTH_DIGIT_SCORE) {
        Gui_ShowNinthDigit(false);
    }
}

// Raises the high score to the score shown once past it, and shows the
// ninth digit of either row as it reaches it.
static void M_KeepHighScore(void)
{
    if (g_Session->score.high < m_Gui.displayed_score) {
        Session_RaiseHighScore(m_Gui.displayed_score);
    }
    if (m_Gui.timer.current < M_HIGH_SCORE_FRAME) {
        return;
    }
    const int32_t high = g_Session->score.high;
    if (high >= M_NINTH_DIGIT_SCORE
        && m_Gui.previous_high_score < M_NINTH_DIGIT_SCORE) {
        Gui_ShowNinthDigit(true);
    }
    m_Gui.previous_high_score = high;
}

static void M_ShowBanner(const int32_t script)
{
    Anm_Remove(&m_Gui.banner);
    m_Gui.banner = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, script, M_LAYER);
}

// Gives an extend once the score shown reaches the next extend score,
// outside practice. Below the most lives, an extend plays its sound and
// shows its banner.
static void M_Extend(void)
{
    if (g_Session->run.practice) {
        return;
    }
    const bool extra = g_Session->run.difficulty == DIFFICULTY_EXTRA;
    const int32_t *const scores = extra ? m_ExtraExtendScores : m_ExtendScores;
    if (m_Gui.displayed_score < scores[g_Session->player.extends]) {
        return;
    }
    const bool full = g_Session->player.lives >= SESSION_LIVES_MAX;
    Session_Extend();
    if (!full) {
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        M_ShowBanner(M_EXTEND_SCRIPT);
    }
}

static ANM_ID M_Spawn(const int32_t slot, const int32_t script)
{
    return Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, slot, script, M_LAYER);
}

static void M_Interrupt(const ANM_ID id, const int16_t interrupt)
{
    Anm_Interrupt(id, interrupt);
}

static void M_Hide(ANM_ID *const id)
{
    M_Interrupt(*id, M_HIDE_INTERRUPT);
    *id = 0;
}

// Writes text on line, in the speaker's color.
static void M_SetLine(const int32_t line, const char *const text)
{
    ANM_VM *const vm = Anm_Find(m_Gui.msg.lines[line]);
    if (vm == nullptr) {
        m_Gui.msg.lines[line] = 0;
        return;
    }
    const uint32_t color = m_LineColors[m_Gui.msg.speaker];
    Result_Log(Anm_RenderText(vm, color, "%s", text), LOG_LEVEL_WARNING);
}

static void M_Focus(const GUI_MSG_SIDE speaker)
{
    const GUI_MSG_SIDE other = speaker == GUI_MSG_SIDE_PLAYER
        ? GUI_MSG_SIDE_BOSS
        : GUI_MSG_SIDE_PLAYER;
    M_Interrupt(m_Gui.msg.portraits[other], M_UNFOCUS_INTERRUPT);
    M_Interrupt(m_Gui.msg.portraits[speaker], M_FOCUS_INTERRUPT);
    m_Gui.msg.speaker = speaker;
    for (int32_t i = 0; i < 2; i++) {
        ANM_VM *const vm = Anm_Find(m_Gui.msg.lines[i]);
        if (vm != nullptr) {
            vm->pos = m_LinePositions[speaker];
        }
    }
    m_Gui.msg.second_line_next = false;
}

// Writes text as the next line: the first after clearing both, then the
// second.
static void M_AddLine(const char *const text)
{
    if (!m_Gui.msg.second_line_next) {
        M_SetLine(0, " ");
        M_SetLine(1, " ");
        M_SetLine(0, text);
        M_Interrupt(m_Gui.msg.lines[0], M_FOCUS_INTERRUPT);
        M_Interrupt(m_Gui.msg.lines[1], M_UNFOCUS_INTERRUPT);
        m_Gui.msg.second_line_next = true;
    } else {
        M_SetLine(1, text);
        M_Interrupt(m_Gui.msg.lines[1], M_FOCUS_INTERRUPT);
        m_Gui.msg.second_line_next = false;
    }
}

// Shows face on the children of the portrait of side that show it.
static void M_SetFace(
    const GUI_MSG_SIDE side, const M_FACE *const face, const int32_t value)
{
    ANM_VM *const portrait = Anm_Find(m_Gui.msg.portraits[side]);
    if (portrait == nullptr) {
        return;
    }
    for (int32_t i = 0; i < 2; i++) {
        for (ANM_VM *child = portrait->next_child; child != nullptr;
             child = child->next_child) {
            if (child->script_index == face->scripts[i]) {
                Anm_SetSprite(child, face->sprites[i] + value);
                break;
            }
        }
    }
}

static const M_FACE *M_GetBossFace(void)
{
    const int32_t stage = g_Session->run.stage;
    if (stage == STAGE_EXTRA && m_Gui.msg.index >= 1) {
        return &m_ExtraLaterFace;
    }
    return &m_BossFaces[stage];
}

static void M_ShowBoss(void)
{
    const int32_t stage = g_Session->run.stage;
    ANM_ID *const id = &m_Gui.msg.portraits[GUI_MSG_SIDE_BOSS];
    if (stage == STAGE_6) {
        *id = M_Spawn(GUI_MSG_BOSS_SLOT, M_LAST_BOSS_PORTRAIT_SCRIPT);
    } else if (stage == STAGE_EXTRA && m_Gui.msg.index < 1) {
        *id = M_Spawn(GUI_MSG_BOSS_SLOT, M_EXTRA_BOSS_PORTRAIT_SCRIPT);
    } else {
        *id = M_Spawn(PLAYER_ANM_SLOT, M_BOSS_PORTRAIT_SCRIPT);
    }
}

static void M_PlayBossMusic(void)
{
    const SESSION_STAGE_ROUTE *const route = Session_GetRoute();
    Sound_PlayMusic(route->music_paths[1]);
    Progress_MarkBgmHeard(route->bgm[1]);
}

// Returns whether the wait at instr holds the script: until the shoot or
// confirm button, the skip button of a skippable script, or its frames
// pass.
static bool M_Wait(const GUI_MSG_INSTR *const instr)
{
    if (m_Gui.msg.wait.current <= 0) {
        FrameTimer_Set(&m_Gui.msg.wait, instr->value);
    }
    FrameTimer_Advance(&m_Gui.msg.wait, -1.0f, GameTime_GetSpeed());
    const uint16_t advance = BUTTONS_MASK_shoot | BUTTONS_MASK_confirm;
    if (!Buttons_IsPressed(advance) && m_Gui.msg.wait.current > 0) {
        const bool skip = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
        if (!m_Gui.msg.skippable || !skip) {
            return true;
        }
    } else {
        Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
    }
    FrameTimer_Set(&m_Gui.msg.wait, 0);
    m_Gui.msg.second_line_next = false;
    return false;
}

static void M_EndMsg(void)
{
    m_Gui.msg.progress = 0;
    m_Gui.msg.script = nullptr;
    Anm_Remove(&m_Gui.msg.portraits[GUI_MSG_SIDE_PLAYER]);
    Anm_Remove(&m_Gui.msg.portraits[GUI_MSG_SIDE_BOSS]);
    Anm_Remove(&m_Gui.msg.text_box);
    Anm_Remove(&m_Gui.msg.lines[0]);
    Anm_Remove(&m_Gui.msg.lines[1]);
    Anm_Remove(&m_Gui.msg.boss_title);
}

// Runs instr. Returns whether the script goes on to the next instruction
// in this frame.
static bool M_RunInstr(const GUI_MSG_INSTR *const instr, GUI_RESULT *result)
{
    const int32_t stage = g_Session->run.stage;
    switch (instr->opcode) {
    case GUI_MSG_OP_END:
        M_EndMsg();
        result->msg_ended = true;
        return false;
    case GUI_MSG_OP_SHOW_PLAYER:
        m_Gui.msg.portraits[GUI_MSG_SIDE_PLAYER] =
            M_Spawn(PLAYER_ANM_SLOT, M_PLAYER_PORTRAIT_SCRIPT);
        break;
    case GUI_MSG_OP_SHOW_BOSS:
        M_ShowBoss();
        break;
    case GUI_MSG_OP_SHOW_TEXT_BOX:
        m_Gui.msg.text_box = M_Spawn(GUI_SLOT, M_TEXT_BOX_SCRIPT);
        break;
    case GUI_MSG_OP_HIDE_PLAYER:
        M_Hide(&m_Gui.msg.portraits[GUI_MSG_SIDE_PLAYER]);
        break;
    case GUI_MSG_OP_HIDE_BOSS:
        M_Hide(&m_Gui.msg.portraits[GUI_MSG_SIDE_BOSS]);
        M_Interrupt(m_Gui.msg.boss_title, M_HIDE_INTERRUPT);
        break;
    case GUI_MSG_OP_HIDE_TEXT_BOX:
        M_Interrupt(m_Gui.msg.text_box, M_HIDE_INTERRUPT);
        M_Interrupt(m_Gui.msg.lines[0], M_HIDE_INTERRUPT);
        M_Interrupt(m_Gui.msg.lines[1], M_HIDE_INTERRUPT);
        break;
    case GUI_MSG_OP_FOCUS_PLAYER:
        M_Focus(GUI_MSG_SIDE_PLAYER);
        break;
    case GUI_MSG_OP_FOCUS_BOSS:
        M_Focus(GUI_MSG_SIDE_BOSS);
        break;
    case GUI_MSG_OP_SKIPPABLE:
        m_Gui.msg.skippable = (instr->value & 1) != 0;
        break;
    case GUI_MSG_OP_WAIT:
        if (M_Wait(instr)) {
            return false;
        }
        break;
    case GUI_MSG_OP_RELEASE_TIMELINE:
        m_Gui.msg.release_frames = 1;
        break;
    case GUI_MSG_OP_PLAYER_FACE: {
        const M_FACE *const face = &m_PlayerFaces[g_Session->run.character];
        M_SetFace(GUI_MSG_SIDE_PLAYER, face, instr->value);
        break;
    }
    case GUI_MSG_OP_BOSS_FACE:
        M_SetFace(GUI_MSG_SIDE_BOSS, M_GetBossFace(), instr->value);
        break;
    case GUI_MSG_OP_FIRST_LINE:
        M_SetLine(0, instr->text);
        M_Interrupt(m_Gui.msg.lines[0], M_FOCUS_INTERRUPT);
        break;
    case GUI_MSG_OP_SECOND_LINE:
        M_SetLine(1, instr->text);
        M_Interrupt(m_Gui.msg.lines[1], M_FOCUS_INTERRUPT);
        break;
    case GUI_MSG_OP_TEXT:
        M_AddLine(instr->text);
        break;
    case GUI_MSG_OP_CLEAR_TEXT:
        M_Interrupt(m_Gui.msg.lines[0], M_UNFOCUS_INTERRUPT);
        M_Interrupt(m_Gui.msg.lines[1], M_UNFOCUS_INTERRUPT);
        break;
    case GUI_MSG_OP_BOSS_MUSIC:
        M_PlayBossMusic();
        break;
    case GUI_MSG_OP_BOSS_TITLE:
        m_Gui.msg.boss_title =
            M_Spawn(GUI_MSG_BOSS_SLOT, m_BossTitleScripts[stage]);
        break;
    case GUI_MSG_OP_STAGE_CLEAR:
        result->stage_cleared = true;
        break;
    case GUI_MSG_OP_FADE_OUT_MUSIC: {
        const bool last = stage == STAGE_6;
        Sound_FadeOutMusic(last ? M_SLOW_FADE_SECONDS : M_FAST_FADE_SECONDS);
        break;
    }
    case GUI_MSG_OP_DIM_PLAYER:
        M_Interrupt(m_Gui.msg.portraits[GUI_MSG_SIDE_PLAYER], M_DIM_INTERRUPT);
        break;
    case GUI_MSG_OP_DIM_BOSS:
        M_Interrupt(m_Gui.msg.portraits[GUI_MSG_SIDE_BOSS], M_DIM_INTERRUPT);
        break;
    case GUI_MSG_OP_COUNT:
        break;
    }
    return true;
}

RESULT Gui_StartMsg(const int32_t index)
{
    FAIL_IF(
        index < 0 || index >= m_Msg.count, "no dialogue script %d of %d", index,
        m_Msg.count);
    m_Gui.msg.script = &m_Msg.scripts[index];
    m_Gui.msg.index = index;
    m_Gui.msg.pc = 0;
    FrameTimer_Reset(&m_Gui.msg.timer);
    FrameTimer_Reset(&m_Gui.msg.wait);
    FrameTimer_Set(&m_Gui.msg.wait, 0);
    m_Gui.msg.release_frames = 0;
    m_Gui.msg.skippable = false;
    m_Gui.msg.second_line_next = false;
    m_Gui.msg.speaker = GUI_MSG_SIDE_PLAYER;
    m_Gui.msg.progress = index + 1;
    m_Gui.msg.portraits[GUI_MSG_SIDE_PLAYER] = 0;
    m_Gui.msg.portraits[GUI_MSG_SIDE_BOSS] = 0;
    m_Gui.msg.text_box = 0;
    m_Gui.msg.boss_title = 0;
    m_Gui.msg.lines[0] = M_Spawn(ASCII_SLOT, 0);
    m_Gui.msg.lines[1] = M_Spawn(ASCII_SLOT, 1);
    return OK;
}

bool Gui_IsMsgRunning(void)
{
    return m_Gui.msg.script != nullptr;
}

static void M_RunMsg(GUI_RESULT *const result)
{
    if (m_Gui.msg.script == nullptr) {
        return;
    }
    if (m_Gui.msg.release_frames > 0) {
        m_Gui.msg.release_frames--;
    }
    const GUI_MSG_INSTR *instr = &m_Gui.msg.script->instrs[m_Gui.msg.pc];
    const bool skip = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
    if (m_Gui.msg.skippable && skip) {
        FrameTimer_Set(&m_Gui.msg.timer, instr->time);
    }
    while (m_Gui.msg.timer.current >= instr->time) {
        if (!M_RunInstr(instr, result)) {
            return;
        }
        m_Gui.msg.pc++;
        instr = &m_Gui.msg.script->instrs[m_Gui.msg.pc];
    }
    FrameTimer_Tick(&m_Gui.msg.timer, GameTime_GetSpeed());
}

static CHAIN_STATUS M_Update(void *const arg)
{
    (void)Gui_Update();
    return CHAIN_CONTINUE;
}

// Spawns the frame around the play area, the stage logo or in practice its
// caption, the first stage's
// caption before any extend or continue, and the difficulty caption on the
// layer of the interface.
static void M_SpawnCaptions(void)
{
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, 0, M_LAYER);
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, 1, M_LAYER);
    if (g_Session->run.practice) {
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_PRACTICE_SCRIPT, M_LAYER);
    } else {
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_LOGO_SLOT, 0, M_LAYER);
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_LOGO_SLOT, 1, M_LAYER);
    }
    const bool first = g_Session->run.stage == STAGE_1;
    if (first && g_Session->player.extends == 0
        && g_Session->player.continues == 0) {
        Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_FIRST_STAGE_SCRIPT, M_LAYER);
    }
    const int32_t difficulty = M_DIFFICULTY_SCRIPT + g_Session->run.difficulty;
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, difficulty, M_LAYER);
}

RESULT Gui_Register(void)
{
    MUST(Anm_LoadCached(GUI_SLOT, "front.anm"), "front.anm");
    const char *const logo = Session_GetRoute()->logo_anm_path;
    MUST(Anm_LoadCached(GUI_LOGO_SLOT, logo), "%s", logo);
    GuiMsg_Free(&m_Msg);
    MUST(GuiMsg_Load(g_Session->run.stage, g_Session->run.character, &m_Msg));
    memset(&m_Gui, 0, sizeof(m_Gui));
    m_Gui.displayed_score = g_Session->score.value;
    FrameTimer_Reset(&m_Gui.timer);
    Gui_StartPanel();
    M_SpawnCaptions();
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

GUI_RESULT Gui_Update(void)
{
    GUI_RESULT result = {};
    M_ClimbScore();
    M_KeepHighScore();
    Gui_StepPanel(m_Gui.displayed_score);
    M_Extend();
    M_RunMsg(&result);
    FrameTimer_Tick(&m_Gui.timer, GameTime_GetSpeed());
    return result;
}

void Gui_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    GuiMsg_Free(&m_Msg);
    m_Gui.msg.script = nullptr;
}

void Gui_ShowFullPowerBanner(void)
{
    M_ShowBanner(M_FULL_POWER_SCRIPT);
}

void Gui_ShowBossLives(const int32_t lives)
{
    m_Gui.boss_lives = lives;
}

void Gui_ClearBossSections(void)
{
    for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
        m_Gui.boss_sections[i] = (GUI_BOSS_SECTION) {};
    }
}

void Gui_ShowBossSection(
    const int32_t index, const float ratio, const int32_t color)
{
    ASSERT(index >= 0 && index < GUI_BOSS_SECTION_COUNT);
    m_Gui.boss_sections[index] = (GUI_BOSS_SECTION) {
        .ratio = ratio,
        .color = color,
    };
}

void Gui_ShowBossSeconds(const int32_t seconds)
{
    m_Gui.boss_seconds = seconds;
}

void Gui_ShowSpellCardBonus(const int32_t bonus)
{
    Anm_Remove(&m_Gui.caption);
    m_Gui.caption =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_BONUS_SCRIPT, M_LAYER);
    bool leading = false;
    int32_t remaining = bonus;
    int32_t divisor = 10000000;
    for (int32_t i = 0; i < GUI_BONUS_DIGITS; i++) {
        ANM_ID *const id = &m_Gui.bonus_digits[i];
        Anm_Remove(id);
        *id = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_BONUS_DIGIT_SCRIPT + i,
            M_LAYER);
        const int32_t digit = remaining / divisor;
        remaining %= divisor;
        divisor /= 10;
        if (digit != 0) {
            leading = true;
        }
        ANM_VM *const vm = Anm_Find(*id);
        if (vm != nullptr) {
            Anm_SetSprite(vm, M_DIGIT_SPRITE + digit);
            vm->shown = leading;
        }
    }
}

void Gui_ShowSpellFailedPopup(void)
{
    Anm_Remove(&m_Gui.caption);
    m_Gui.caption =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_FAILED_SCRIPT, M_LAYER);
}
