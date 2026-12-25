#include "th10/gui/state.h"

#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/pool.h"
#include "th10/engine_config.h"
#include "th10/game_time.h"
#include "th10/gui/draw.h"
#include "th10/hint.h"
#include "th10/player.h"
#include "th10/progress.h"
#include "th10/scene.h"
#include "th10/screen_effect.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/stage.h"

#include "core/base/assert.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 0x18
#define M_LAYER 15
#define M_TEXT_SLOT 0 // text.anm
#define M_FULL_POWER_SCRIPT 73
#define M_EXTEND_SCRIPT 75
#define M_FIRST_STAGE_SCRIPT 79
#define M_DIFFICULTY_CAPTION_SCRIPT 102
// Moves the difficulty caption to the top of the play area, where it blinks.
#define M_DIFFICULTY_CAPTION_INTERRUPT 3
#define M_DIFFICULTY_SCRIPT 107
#define M_SCORE_STEP_MAX 0x8d55e
// Shows the ninth digit once a row reaches it, in units of ten.
#define M_NINTH_DIGIT_SCORE 100000000
#define M_HIGH_SCORE_FRAME 20
#define M_TEXT_BOX_SCRIPT 0x5a
#define M_STAGE_CLEAR_SCRIPT 0x4c
#define M_FAITH_CLEAR_BONUS 1000
#define M_ENDING_FADE_PRIORITY 0x31
#define M_ENDING_DELAY 120 // frames from a stage 6 clear to the ending
#define M_PLAYER_PORTRAIT_SCRIPT 0x1d
#define M_BOSS_PORTRAIT_SCRIPT 0x1e
#define M_LAST_BOSS_PORTRAIT_SCRIPT 0x20
#define M_EXTRA_BOSS_PORTRAIT_SCRIPT 0x25
#define M_BOSS_MUSIC_SCRIPT 2 // of the stage's logo ANM: the boss song's title
#define M_BOSS_FILE 2 // the ecl/file.h file of the boss's portraits and title
#define M_HIDE_INTERRUPT 1
#define M_FOCUS_INTERRUPT 2
#define M_UNFOCUS_INTERRUPT 3
#define M_DIM_INTERRUPT 7
#define M_FAST_FADE_SECONDS 2.0f
#define M_SLOW_FADE_SECONDS 8.0f

#define M_GAUGE_STEP 0.025f
#define M_BOSS_LIVES_SCRIPT 0x5b
#define M_BONUS_SCRIPT 71
#define M_FAILED_SCRIPT 72
#define M_BONUS_DIGIT_SCRIPT 39
#define M_DIGIT_SPRITE 8
// The progress from which a stage's boss shows its own name in place of
// the midboss's.
#define M_BOSS_PROGRESS 0x18
#define M_DEFAULT_NAME_SCRIPT 0x85
// The interrupts of the name, the stars and the timer.
#define M_LEAVE_INTERRUPT 1
#define M_SHOWN_INTERRUPT 2
#define M_DIMMED_INTERRUPT 3
#define M_TIMER_INTERRUPT 7
#define M_TIMER_10_INTERRUPT 8
#define M_TIMER_5_INTERRUPT 9
#define M_MARKER_INTERRUPT 7 // and up, as the marker blinks faster
#define M_MARKER_RANGE 64.0
#define M_MARKER_FADE (-2.984375f)
#define M_MARKER_EDGE 192.0f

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
// scripts, and the sprites of face 0 on each: of the player's file for the
// player, of M_BOSS_FILE for the boss.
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

// Numbers the scripts of the boss's title in M_BOSS_FILE.
static const int32_t m_BossTitleScripts[STAGE_EXTRA + 1] = {
    [STAGE_1] = 0x0d, [STAGE_2] = 0x10, [STAGE_3] = 0x14,     [STAGE_4] = 0x15,
    [STAGE_5] = 0x0e, [STAGE_6] = 0x23, [STAGE_EXTRA] = 0x1d,
};

// Hold the points of each life and of each unit of power that a clear of
// the game or of Extra gives, by difficulty. Extra counts the lives and
// the power as Lunatic does in the main game, but more power.
static const int32_t m_ClearLifeBonuses[DIFFICULTY_COUNT] = {
    [DIFFICULTY_EASY] = 20000000,  [DIFFICULTY_NORMAL] = 25000000,
    [DIFFICULTY_HARD] = 35000000,  [DIFFICULTY_LUNATIC] = 40000000,
    [DIFFICULTY_EXTRA] = 40000000,
};

static const int32_t m_ClearPowerBonuses[DIFFICULTY_COUNT] = {
    [DIFFICULTY_EASY] = 100000,  [DIFFICULTY_NORMAL] = 100000,
    [DIFFICULTY_HARD] = 200000,  [DIFFICULTY_LUNATIC] = 300000,
    [DIFFICULTY_EXTRA] = 400000,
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

// Hold the scripts of the bosses' names in front.anm: the midboss's and
// the boss's of each stage, 0 for no name.
static const int32_t m_BossNameScripts[STAGE_COUNT][2] = {
    [STAGE_1] = { 0x85, 0x86 },     [STAGE_2] = { 0, 0x87 },
    [STAGE_3] = { 0, 0x88 },        [STAGE_4] = { 0x89, 0x8a },
    [STAGE_5] = { 0x8b, 0x8b },     [STAGE_6] = { 0x8c, 0x8c },
    [STAGE_EXTRA] = { 0x8c, 0x8d },
};

// Hold the lives left above the next interrupt below which the marker
// blinks faster, out of a spell card and in one, at each pace; past the
// last it blinks slowly again once the life climbs above it.
static const int32_t m_MarkerLives[2][3] = {
    { 700, 400, 200 },
    { 2000, 1000, 400 },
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
    const GUI_MSG_SIDE place = g_EngineConfig->gui_layout.enemy_lines_left
        ? GUI_MSG_SIDE_PLAYER
        : speaker;
    for (int32_t i = 0; i < 2; i++) {
        ANM_VM *const vm = Anm_Find(m_Gui.msg.lines[i]);
        if (vm != nullptr) {
            Anm_PlaceAt(vm, m_LinePositions[place]);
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
    const int32_t boss = EnemyEcl_GetAnmSlot(M_BOSS_FILE);
    const int32_t slot = side == GUI_MSG_SIDE_PLAYER ? PLAYER_ANM_SLOT : boss;
    for (int32_t i = 0; i < 2; i++) {
        for (ANM_VM *child = portrait->next_child; child != nullptr;
             child = child->next_child) {
            if (child->script_index == face->scripts[i]) {
                Anm_SetSpriteFrom(child, slot, face->sprites[i] + value);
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
    const int32_t boss = EnemyEcl_GetAnmSlot(M_BOSS_FILE);
    if (stage == STAGE_6) {
        *id = M_Spawn(boss, M_LAST_BOSS_PORTRAIT_SCRIPT);
    } else if (stage == STAGE_EXTRA && m_Gui.msg.index < 1) {
        *id = M_Spawn(boss, M_EXTRA_BOSS_PORTRAIT_SCRIPT);
    } else {
        *id = M_Spawn(PLAYER_ANM_SLOT, M_BOSS_PORTRAIT_SCRIPT);
    }
}

// Plays the boss's song and shows its title from the stage's logo ANM
// (0x00415E90).
static void M_PlayBossMusic(void)
{
    const SESSION_STAGE_ROUTE *const route = Session_GetRoute();
    Sound_PlayMusic(route->music_paths[1]);
    Progress_MarkBgmHeard(route->bgm[1]);
    M_Spawn(GUI_LOGO_SLOT, M_BOSS_MUSIC_SCRIPT);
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
    const bool advanced = (g_PlayButtons->pressed & advance) != 0;
    if (!advanced && m_Gui.msg.wait.current > 0) {
        const bool skip = (g_PlayButtons->word & BUTTONS_MASK_skip) != 0;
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

// Removes the dialogue's portraits, text box, lines and boss title, as
// the original frees its running dialogue (0x004136C0).
static void M_RemoveMsgSprites(void)
{
    Anm_Remove(&m_Gui.msg.portraits[GUI_MSG_SIDE_PLAYER]);
    Anm_Remove(&m_Gui.msg.portraits[GUI_MSG_SIDE_BOSS]);
    Anm_Remove(&m_Gui.msg.text_box);
    Anm_Remove(&m_Gui.msg.lines[0]);
    Anm_Remove(&m_Gui.msg.lines[1]);
    Anm_Remove(&m_Gui.msg.boss_title);
}

static void M_EndMsg(void)
{
    Gui_SetProgress(0);
    m_Gui.msg.script = nullptr;
    M_RemoveMsgSprites();
}

// Gives the bonus of a clear of the game or of Extra: 1000 points for
// each unit of faith, then the lives and the power by difficulty.
static void M_AddGameClearBonus(void)
{
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t life_bonus = m_ClearLifeBonuses[difficulty];
    const int32_t power_bonus = m_ClearPowerBonuses[difficulty];
    Session_AddPoints(g_Session->faith.value * M_FAITH_CLEAR_BONUS);
    Session_AddPoints(g_Session->player.lives * life_bonus);
    Session_AddPoints(g_Session->player.power * power_bonus);
}

// Clears the stage, as GUI_MSG_OP_STAGE_CLEAR asks. Outside Extra, marks
// the stage cleared, which opens its practice. A practice ends there, back
// to the title. Stage 6 and Extra give their bonus; a replay then ends
// there too. Outside replays they count the clear: stage 6 fades the
// screen out and goes on to the ending M_ENDING_DELAY frames later, and
// Extra to the name entry. Any other stage shows the stage clear caption
// and moves the run on to the next stage at once, which gameplay starts
// at its next calc.
static void M_ClearStage(void)
{
    GUI *const gui = &m_Gui;
    const int32_t stage = g_Session->run.stage;
    Progress_MarkStageCleared();
    if (g_Session->run.practice) {
        Scene_Notify(SCENE_EVENT_DONE);
        return;
    }
    if (stage == STAGE_6 || stage == STAGE_EXTRA) {
        M_AddGameClearBonus();
        if (g_Session->run.in_replay) {
            Scene_Notify(SCENE_EVENT_DONE);
            return;
        }
        const int32_t character = g_Session->run.character;
        const int32_t shot_type = g_Session->run.shot_type;
        const int32_t difficulty = g_Session->run.difficulty;
        Progress_CountClear(character, shot_type, difficulty);
        if (stage == STAGE_EXTRA) {
            Scene_Notify(SCENE_EVENT_ENTER_NAME);
            return;
        }
        ScreenEffect_FadeOut(M_ENDING_FADE_PRIORITY, M_ENDING_DELAY, 0);
        gui->ending.pending = true;
        gui->ending.frames = 0;
        return;
    }
    Anm_Remove(&gui->caption);
    gui->caption = M_Spawn(GUI_SLOT, M_STAGE_CLEAR_SCRIPT);
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    Session_AdvanceStage();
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
    case GUI_MSG_OP_BOSS_TITLE: {
        const int32_t boss = EnemyEcl_GetAnmSlot(M_BOSS_FILE);
        m_Gui.msg.boss_title = M_Spawn(boss, m_BossTitleScripts[stage]);
        break;
    }
    case GUI_MSG_OP_STAGE_CLEAR:
        M_ClearStage();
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
    Gui_SetProgress(index + 1);
    m_Gui.msg.portraits[GUI_MSG_SIDE_PLAYER] = 0;
    m_Gui.msg.portraits[GUI_MSG_SIDE_BOSS] = 0;
    m_Gui.msg.text_box = 0;
    m_Gui.msg.boss_title = 0;
    m_Gui.msg.lines[0] = M_Spawn(M_TEXT_SLOT, 0);
    m_Gui.msg.lines[1] = M_Spawn(M_TEXT_SLOT, 1);
    return OK;
}

void Gui_SetProgress(const int32_t progress)
{
    m_Gui.msg.progress = progress;
    Hint_SetBase(progress);
}

bool Gui_IsMsgRunning(void)
{
    return m_Gui.msg.script != nullptr;
}

bool Gui_ShowsPlayerGauge(void)
{
    if (g_EnemyPool->bosses[0] != nullptr || Gui_IsMsgRunning()) {
        return false;
    }
    return !Scene_IsOpen(SCENE_PAUSE) && !Scene_IsOpen(SCENE_GAME_OVER);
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
    const bool skip = (g_PlayButtons->word & BUTTONS_MASK_skip) != 0;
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

static void M_InterruptBossName(const int16_t interrupt)
{
    for (int32_t i = 0; i < m_Gui.boss.lives && i < GUI_BOSS_LIVES_MAX; i++) {
        Anm_Interrupt(m_Gui.boss.stars[i], interrupt);
    }
    Anm_Interrupt(m_Gui.boss.name, interrupt);
}

// Fades the name and the stars while the player stands under them, and
// shows them again once the player leaves a wider box.
static void M_DimBossName(void)
{
    const VEC3 pos = g_Player->pos;
    if (m_Gui.boss.dimmed) {
        if (pos.y >= 80.0f || pos.x > 0.0f) {
            M_InterruptBossName(M_SHOWN_INTERRUPT);
            m_Gui.boss.dimmed = false;
        }
    } else if (pos.y <= 64.0f && pos.x < -64.0f) {
        M_InterruptBossName(M_DIMMED_INTERRUPT);
        m_Gui.boss.dimmed = true;
    }
}

static int32_t M_BossNameScript(void)
{
    const int32_t stage = g_Session->run.stage;
    if (stage < STAGE_1 || stage > STAGE_EXTRA) {
        return M_DEFAULT_NAME_SCRIPT;
    }
    const bool boss = m_Gui.msg.progress >= M_BOSS_PROGRESS;
    return m_BossNameScripts[stage][boss ? 1 : 0];
}

// Fills the gauge towards the boss's health, fades its name, and shows its
// name and a star for each of its lives.
static void M_ShowBossBar(void)
{
    const float health = m_Gui.boss.health;
    if (health > m_Gui.boss.gauge) {
        m_Gui.boss.gauge += M_GAUGE_STEP;
    }
    if (m_Gui.boss.gauge > health) {
        m_Gui.boss.gauge = health;
    }
    M_DimBossName();
    const int32_t name = m_Gui.boss.name == 0 ? M_BossNameScript() : 0;
    if (name != 0) {
        m_Gui.boss.name =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, name, M_LAYER);
    }
    for (int32_t i = 0; i < GUI_BOSS_LIVES_MAX; i++) {
        ANM_ID *const star = &m_Gui.boss.stars[i];
        if (i < m_Gui.boss.lives) {
            if (*star == 0) {
                *star = Anm_Spawn(
                    ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_BOSS_LIVES_SCRIPT + i,
                    M_LAYER);
            }
        } else if (*star != 0) {
            Anm_Interrupt(*star, M_LEAVE_INTERRUPT);
            *star = 0;
        }
    }
}

// Lets the name leave and empties the gauge and its marks.
static void M_HideBoss(void)
{
    if (m_Gui.boss.name != 0) {
        Anm_Interrupt(m_Gui.boss.name, M_LEAVE_INTERRUPT);
        m_Gui.boss.name = 0;
    }
    m_Gui.boss.gauge = 0.0f;
    for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
        m_Gui.boss.sections[i].ratio = 0.0f;
    }
}

// Shows the seconds left on the timer as they change. The digits change
// color at 10 seconds and 5 seconds, with a sound each second, and back
// when the seconds climb.
static void M_RunTimer(void)
{
    const int32_t seconds = m_Gui.boss.seconds;
    if (seconds < 0) {
        return;
    }
    const int32_t shown = m_Gui.boss.shown_seconds;
    int16_t interrupt = 0;
    if (seconds < shown) {
        if (seconds <= 5) {
            interrupt = M_TIMER_5_INTERRUPT;
            Sound_PlayEffect(SOUND_EFFECT_TIMEOUT_2);
        } else if (seconds <= 10) {
            interrupt = M_TIMER_10_INTERRUPT;
            Sound_PlayEffect(SOUND_EFFECT_TIMEOUT);
        }
    } else if (seconds > shown) {
        interrupt = M_TIMER_INTERRUPT;
    }
    if (seconds != shown) {
        Gui_ShowTimer(seconds, interrupt);
    }
    m_Gui.boss.shown_seconds = seconds;
}

// Steps the marker under the boss. It blinks faster as the life above the
// next interrupt falls, and fades while the player is under it.
static void M_RunMarker(void)
{
    GUI_BOSS_MARKER *const marker = &m_Gui.boss.marker;
    if (!marker->shown) {
        return;
    }
    const int32_t *const lives = m_MarkerLives[marker->spell_card ? 1 : 0];
    const int32_t pace = marker->pace;
    int16_t interrupt = 0;
    if (pace < 3 && marker->life_to_interrupt < lives[pace]) {
        interrupt = (int16_t)(M_MARKER_INTERRUPT + pace);
        marker->pace = pace + 1;
    } else if (pace == 3 && marker->life_to_interrupt > lives[2]) {
        interrupt = M_MARKER_INTERRUPT + 3;
        marker->pace = 0;
    }
    const float offset = fabsf(marker->x - g_Player->pos.x);
    uint8_t alpha = 0xff;
    if (offset < M_MARKER_RANGE) {
        alpha = (uint8_t)(0x40 - (int32_t)(offset * M_MARKER_FADE));
    }
    if (marker->x < -M_MARKER_EDGE || marker->x > M_MARKER_EDGE) {
        alpha = 0;
    }
    Gui_StepMarker(interrupt, marker->x, alpha);
}

// Shows the bar of a boss outside a dialogue; a dialogue hides it.
static void M_RunBossBar(void)
{
    if (m_Gui.boss.present && m_Gui.msg.script == nullptr) {
        M_ShowBossBar();
    } else {
        M_HideBoss();
    }
}

// Steps the timer of a boss outside a dialogue, and its marker.
static void M_RunBoss(void)
{
    if (!m_Gui.boss.present) {
        return;
    }
    if (m_Gui.msg.script == nullptr) {
        M_RunTimer();
    }
    M_RunMarker();
}

static CHAIN_STATUS M_Update(void *const arg)
{
    (void)Gui_Update();
    return CHAIN_CONTINUE;
}

// Spawns the captions of a stage start on the layer of the interface: the
// frame around the play area once for the run (a next stage keeps it), the
// stage logo but in a demo, the first stage's caption outside replays
// before any continue (0x00413bc0), the difficulty caption at the top of
// the play area but after a cleared stage, and the difficulty label. In
// a demo the original spawns front.anm's script 113 in place of the logo,
// the sign that gameplay shows.
static void M_SpawnCaptions(void)
{
    const bool cleared = g_Session->run.stage_cleared;
    if (!cleared) {
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, 0, M_LAYER);
    }
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, 1, M_LAYER);
    if (!g_Session->run.in_demo) {
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_LOGO_SLOT, 0, M_LAYER);
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_LOGO_SLOT, 1, M_LAYER);
    }
    const bool first = g_Session->run.stage == STAGE_1;
    if (first && !g_Session->run.in_replay
        && g_Session->player.continues == 0) {
        Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, M_FIRST_STAGE_SCRIPT, M_LAYER);
    }
    if (!cleared) {
        const int32_t caption =
            M_DIFFICULTY_CAPTION_SCRIPT + g_Session->run.difficulty;
        const ANM_ID id =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, caption, M_LAYER);
        Anm_Interrupt(id, M_DIFFICULTY_CAPTION_INTERRUPT);
    }
    const int32_t difficulty = M_DIFFICULTY_SCRIPT + g_Session->run.difficulty;
    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, GUI_SLOT, difficulty, M_LAYER);
}

// Loads the parts of the interface that the session's stage owns: its logo
// ANM and its dialogue file.
static RESULT M_LoadStage(void)
{
    const char *const logo = Session_GetRoute()->logo_anm_path;
    MUST(Anm_LoadCached(GUI_LOGO_SLOT, logo), "%s", logo);
    GuiMsg_Free(&m_Msg);
    return GuiMsg_Load(g_Session->run.stage, g_Session->run.character, &m_Msg);
}

RESULT Gui_Register(void)
{
    MUST(Anm_LoadCached(GUI_SLOT, "front.anm"), "front.anm");
    MUST(M_LoadStage());
    memset(&m_Gui, 0, sizeof(m_Gui));
    m_Gui.displayed_score = g_Session->score.value;
    m_Gui.boss.seconds = -1;
    m_Gui.boss.shown_seconds = -1;
    FrameTimer_Reset(&m_Gui.timer);
    Gui_StartPanel();
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void Gui_UpdateScore(void)
{
    M_ClimbScore();
    M_KeepHighScore();
    M_Extend();
}

GUI_RESULT Gui_Update(void)
{
    GUI_RESULT result = {};
    if (m_Gui.ending.pending && ++m_Gui.ending.frames == M_ENDING_DELAY) {
        Scene_Notify(SCENE_EVENT_GAME_CLEAR);
        Ascii_HideFrameRate(true);
    }
    Gui_StepPanel(m_Gui.displayed_score);
    M_RunBossBar();
    M_RunMsg(&result);
    M_RunBoss();
    FrameTimer_Tick(&m_Gui.timer, GameTime_GetSpeed());
    return result;
}

void Gui_EndStage(void)
{
    M_RemoveMsgSprites();
    GuiMsg_Free(&m_Msg);
    m_Gui.msg.script = nullptr;
    Anm_Free(GUI_LOGO_SLOT);
}

RESULT Gui_LoadStage(void)
{
    MUST(M_LoadStage());
    FrameTimer_Reset(&m_Gui.timer);
    Gui_SetProgress(0);
    return OK;
}

void Gui_StartStage(void)
{
    M_SpawnCaptions();
}

void Gui_EndCaption(void)
{
    Anm_Interrupt(m_Gui.caption, M_LEAVE_INTERRUPT);
}

void Gui_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Anm_RemoveFile(GUI_SLOT);
    GuiMsg_Free(&m_Msg);
    m_Gui.msg.script = nullptr;
    Anm_Free(GUI_LOGO_SLOT);
}

void Gui_ShowFullPowerBanner(void)
{
    M_ShowBanner(M_FULL_POWER_SCRIPT);
}

void Gui_ShowExtendBanner(void)
{
    M_ShowBanner(M_EXTEND_SCRIPT);
}

void Gui_ShowBossLives(const int32_t lives)
{
    m_Gui.boss.lives = lives;
}

void Gui_ClearBossSections(void)
{
    for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
        m_Gui.boss.sections[i] = (GUI_BOSS_SECTION) {};
    }
}

void Gui_ShowBossSection(
    const int32_t index, const float ratio, const int32_t color)
{
    ASSERT(index >= 0 && index < GUI_BOSS_SECTION_COUNT);
    m_Gui.boss.sections[index] = (GUI_BOSS_SECTION) {
        .ratio = ratio,
        .color = color,
    };
}

void Gui_ShowBossSeconds(const int32_t seconds)
{
    m_Gui.boss.seconds = seconds;
}

void Gui_ShowBoss(void)
{
    m_Gui.boss.present = true;
    m_Gui.boss.health = 1.0f;
}

void Gui_HideBoss(void)
{
    m_Gui.boss.present = false;
}

void Gui_ShowBossHealth(const float health)
{
    m_Gui.boss.health = health;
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
