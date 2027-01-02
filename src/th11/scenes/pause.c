#include "th11/scenes/pause.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/frame_timing.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/menu.h"
#include "th11/player/character.h"
#include "th11/progress.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/strings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"

#include <string.h>

#define M_CALC_PRIORITY 9
#define M_DRAW_PRIORITY 58
#define M_TEXT_SLOT 0
#define M_BACKDROP_SCRIPT 75
#define M_TINT_SCRIPT 79
#define M_LIVE_SCRIPT 89
#define M_REPLAY_SCRIPT 90
#define M_REPLAY_END_SCRIPT 91
#define M_CONTINUE_SCRIPT 98
#define M_OVER_SCRIPT 103
#define M_PRACTICE_SCRIPT 104
#define M_CLOSE_INTERRUPT 1
#define M_PREPARE_INTERRUPT 2
#define M_ROWS_INTERRUPT 3
#define M_CHOSEN_INTERRUPT 6
#define M_CHOICE_INTERRUPT 7
#define M_OPEN_INTERRUPT 14
#define M_ANSWER_INTERRUPT 15
#define M_QUIT_CHILD 78
#define M_SAVE_CHILD 79
#define M_RETRY_CHILD 80
#define M_YES_CHILD 87
#define M_NO_CHILD 88
#define M_RESULT_CHILD 94
#define M_OPEN_FRAMES 10
#define M_PROMPT_FRAMES 20
#define M_ANSWER_FRAMES 30
#define M_RESOLVE_FRAMES 20
#define M_CLOSE_FRAMES 12
#define M_IDLE_FRAMES 30
#define M_STAGE_SIX_AUDIO_FRAMES 300

typedef enum {
    M_IDLE = 0,
    M_PAUSE_OPEN = 1,
    M_REPLAY_END_OPEN = 2,
    M_PAUSE_CHOICES = 3,
    M_PAUSE_CLOSE = 4,
    M_CONFIRM_EXIT = 5,
    M_RESOLVE_EXIT = 6,
    M_CONFIRM_SAVE = 7,
    M_RESOLVE_SAVE = 8,
    M_PAUSE_SLOTS = 9,
    M_PAUSE_EDITOR = 10,
    M_PAUSE_UNUSED = 11,
    M_CONTINUE_WAIT = 12,
    M_CONTINUE_PREPARE = 13,
    M_CONTINUE_CHOICES = 14,
    M_CONTINUE_UNUSED = 15,
    M_CONTINUE_SLOTS = 16,
    M_CONTINUE_EDITOR = 17,
    M_CONTINUE_NAME = 18,
    M_CONTINUE_CLOSE = 19,
    M_OVER_WAIT = 20,
    M_OVER_PREPARE = 21,
    M_OVER_CHOICES = 22,
    M_OVER_SLOTS = 23,
    M_OVER_EDITOR = 24,
    M_OVER_NAME = 25,
    M_OVER_CLOSE = 26,
    M_FINISHED = 27,
} M_PHASE;

typedef enum {
    M_RESUME,
    M_TITLE,
    M_SAVE,
    M_RETRY,
} M_PAUSE_CHOICE;

typedef struct {
    PAUSE_GAME game;
    bool registered;
    bool active;
    bool replay_end;
    bool save_mode;
    bool no_record;
    M_PHASE phase;
    FRAME_TIMER time;
    FRAME_TIMER secondary_time;
    MENU_CURSOR selection;
    MENU_CURSOR keyboard;
    MENU_NAME name;
    ANM_ID root;
    ANM_ID backdrop;
    // Set once the backdrop has its close interrupt, so M_ClearOverlay leaves
    // it to play out its fade.
    bool backdrop_closing;
    float saved_speed;
    int32_t saved_audio;
    int64_t timestamp;
    REPLAY_CALENDAR calendar;
    REPLAY_CALENDAR editor_calendar;
    REPLAY_CALENDAR rows[HIGH_SCORE_LIST_SIZE];
    int64_t row_dates[HIGH_SCORE_LIST_SIZE];
    int32_t date_shot;
    int32_t date_difficulty;
} M_SESSION;

static void M_Continue(void *arg, void *data);
static void M_OpenStageClear(void *arg, void *data);
static void M_OpenGameOver(void *arg, void *data);

static const HOOK_SUBSCRIPTION m_Subscriptions[] = {
    { GUI_EVENT_CONTINUE, M_Continue, nullptr },
    { PLAYER_EVENT_OUT_OF_LIVES, M_OpenGameOver, nullptr },
    { GUI_EVENT_CLEAR_MENU, M_OpenStageClear, nullptr },
};

static M_SESSION m_Pause;
static CHAIN_ELEM m_Calc;
static CHAIN_ELEM m_Draw;

static bool M_AreChoicesValid(void)
{
    return g_Session->run.character >= 0
        && g_Session->run.character < SCORE_CHARACTER_COUNT
        && g_Session->run.partner >= 0
        && g_Session->run.partner < SCORE_PARTNER_COUNT
        && g_Session->run.difficulty >= 0
        && g_Session->run.difficulty < SCORE_DIFFICULTY_COUNT
        && g_Session->run.stage >= 0 && g_Session->run.stage <= STAGE_EXTRA;
}

static ANM_ID M_Spawn(const int32_t slot, const int32_t script)
{
    return Anm_Spawn(ANM_SPAWN_SECONDARY_BACK, slot, script, 0);
}

static ANM_VM *M_FindChild(
    const ANM_ID id, const int32_t slot, const int32_t script)
{
    const ANM_FILE *const file = Anm_GetFile(slot);
    if (file == nullptr || script < 0 || script >= file->script_count) {
        return nullptr;
    }
    ANM_VM *const root = Anm_Find(id);
    for (ANM_VM *vm = root; vm != nullptr; vm = vm->next_child) {
        if (vm->script == &file->scripts[script]) {
            return vm;
        }
        if (root->prev_child != nullptr) {
            break;
        }
    }
    return nullptr;
}

static void M_MarkChosen(const int32_t script)
{
    ANM_VM *const child = M_FindChild(m_Pause.root, GUI_SLOT, script);
    if (child != nullptr) {
        Anm_Interrupt(child->id, M_CHOSEN_INTERRUPT);
    }
}

// Shows or hides the pause rows until the next call. It sets shown, which
// an interrupt leaves alone; taking one sets visible again.
static void M_Show(const bool shown)
{
    ANM_VM *const root = Anm_Find(m_Pause.root);
    for (ANM_VM *vm = root; vm != nullptr; vm = vm->next_child) {
        vm->shown = shown;
        if (root->prev_child != nullptr) {
            break;
        }
    }
}

static void M_SignalChoice(const int16_t base)
{
    Anm_Interrupt(m_Pause.root, (int16_t)(base + m_Pause.selection.selection));
}

static void M_SetPhase(const M_PHASE phase)
{
    m_Pause.phase = phase;
    FrameTimer_Set(&m_Pause.time, 0);
}

static bool M_MoveVertical(void)
{
    const int32_t old = m_Pause.selection.selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        MenuCursor_MoveBy(&m_Pause.selection, -1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        MenuCursor_MoveBy(&m_Pause.selection, 1);
    }
    return old != m_Pause.selection.selection;
}

static void M_CloseBackdrop(void)
{
    Anm_Interrupt(m_Pause.backdrop, M_CLOSE_INTERRUPT);
    m_Pause.backdrop_closing = true;
}

static void M_CloseAnimations(void)
{
    M_CloseBackdrop();
    Anm_Interrupt(m_Pause.root, M_CLOSE_INTERRUPT);
}

// A closing backdrop is left to fade out over whatever comes next, as the
// original never removes it. While the pause stays registered, its draw
// keeps taking the tint from the fading backdrop.
static void M_ClearOverlay(void)
{
    Anm_Remove(&m_Pause.root);
    if (!m_Pause.backdrop_closing) {
        Anm_Remove(&m_Pause.backdrop);
    }
    m_Pause.active = false;
    m_Pause.phase = M_IDLE;
}

static bool M_UsesPauseMusic(void)
{
    return g_Session->run.stage != STAGE_6
        || *m_Pause.game.frames >= M_STAGE_SIX_AUDIO_FRAMES;
}

static void M_ExitTitle(void)
{
    m_Pause.game.exit(
        (*m_Pause.game.runtime_flags & PAUSE_RUNTIME_DEMO_RETURN) != 0
            ? PAUSE_RESULT_DEMO_RETURN
            : PAUSE_RESULT_TITLE);
}

static void M_Resume(void)
{
    m_Pause.game.set_paused(false);
    if (M_UsesPauseMusic()) {
        Sound_ResumeMusic();
    }
    GameTime_SlowDown(m_Pause.saved_speed);
    m_Pause.game.set_audio_state(m_Pause.saved_audio);
    Scene_Notify(SCENE_EVENT_RESUME_GAME);
}

static void M_Escape(void)
{
    if (Buttons_IsPressed(BUTTONS_MASK_menu)) {
        MenuCursor_Select(&m_Pause.selection, M_RESUME);
        M_CloseAnimations();
        M_SetPhase(M_PAUSE_CLOSE);
    }
}

static void M_OpenSlots(const M_PHASE phase)
{
    M_SetPhase(phase);
    M_Show(false);
    MenuCursor_Push(&m_Pause.selection);
    m_Pause.selection.count = SAVED_REPLAY_NUMBERED_COUNT;
    m_Pause.selection.clamp = false;
    MenuCursor_Select(&m_Pause.selection, 0);
}

static void M_SetName(void)
{
    MenuName_Set(
        &m_Pause.name, &m_Pause.keyboard, g_Progress->settings.last_name);
}

static LAST_NAME M_GetLastName(void)
{
    LAST_NAME name;
    memcpy(name.name, m_Pause.name.name, sizeof(name.name));
    return name;
}

static void M_SaveReplay(void)
{
    char *name = nullptr;
    if (Result_Log(
            Cp932_Decode(
                (const char *)m_Pause.name.name, MENU_NAME_LENGTH, &name),
            LOG_LEVEL_WARNING)) {
        const REPLAY_SAVE_INFO info = {
            .name = name,
            .continued = m_Pause.phase == M_PAUSE_EDITOR,
            .calendar = &m_Pause.editor_calendar,
        };
        WRITER writer;
        Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
        const RESULT result = Replay_Save(&writer, &info);
        size_t size = 0;
        uint8_t *const data = Writer_TakeBuffer(&writer, &size);
        Result_Ignore(Writer_Close(&writer));
        if (Result_Log(result, LOG_LEVEL_WARNING)) {
            Result_Log(
                Saves_PutReplayFile(
                    m_Pause.selection.selection, data, size,
                    &m_Pause.editor_calendar),
                LOG_LEVEL_WARNING);
        } else {
            Allocator_Free(&g_HeapAllocator, data, size);
        }
    }
    Mem_Free(name);
    const LAST_NAME last_name = M_GetLastName();
    Progress_SetLastName(&last_name);
    Progress_Save();
}

static void M_UpdateSlots(
    const M_PHASE editor, const M_PHASE back, const int32_t count)
{
    if (m_Pause.time.current < M_OPEN_FRAMES) {
        return;
    }
    if (M_MoveVertical()) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_SetPhase(editor);
        M_SetName();
        const int32_t completion = m_Pause.save_mode
                && (*m_Pause.game.stage_flags & PAUSE_STAGE_PRACTICE) == 0
            ? 1
            : 0;
        Replay_PrepareSave(m_Pause.timestamp, completion);
        m_Pause.editor_calendar = m_Pause.calendar;
        Sound_PlayEffect(SOUND_EFFECT_OK);
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_SetPhase(back);
        if (back != M_PAUSE_CLOSE) {
            M_Show(true);
        }
        MenuCursor_Pop(&m_Pause.selection);
        m_Pause.selection.count = count;
        m_Pause.selection.clamp = false;
        M_SignalChoice(M_CHOICE_INTERRUPT);
        if (back == M_PAUSE_CLOSE) {
            MenuCursor_Select(&m_Pause.selection, M_TITLE);
        }
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
}

static void M_UpdateEditor(const M_PHASE slots)
{
    if (m_Pause.time.current < M_OPEN_FRAMES) {
        return;
    }
    if (MenuName_Move(&m_Pause.keyboard)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        const int32_t key = m_Pause.keyboard.selection;
        if (key <= MENU_NAME_SPACE) {
            MenuName_Type(&m_Pause.name, &m_Pause.keyboard);
        } else if (key == MENU_NAME_BACK) {
            if (m_Pause.name.cursor > 0) {
                MenuName_Erase(&m_Pause.name);
                Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            }
            return;
        } else {
            Sound_PlayEffect(SOUND_EFFECT_EXTEND);
            M_SaveReplay();
            M_SetPhase(slots);
            return;
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        if (m_Pause.name.cursor == 0) {
            M_SetPhase(slots);
            return;
        }
        MenuName_Erase(&m_Pause.name);
    }
}

static void M_UpdatePauseChoices(void)
{
    if (M_MoveVertical()) {
        M_SignalChoice(M_CHOICE_INTERRUPT);
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        switch ((M_PAUSE_CHOICE)m_Pause.selection.selection) {
        case M_RESUME:
            M_CloseAnimations();
            m_Pause.phase = M_PAUSE_CLOSE;
            break;
        case M_TITLE:
            M_MarkChosen(M_QUIT_CHILD);
            m_Pause.phase = *m_Pause.game.mode != PAUSE_MODE_LIVE
                ? M_PAUSE_CLOSE
                : M_CONFIRM_EXIT;
            break;
        case M_SAVE:
            M_MarkChosen(M_SAVE_CHILD);
            m_Pause.phase = M_CONFIRM_SAVE;
            break;
        case M_RETRY:
            M_MarkChosen(M_RETRY_CHILD);
            m_Pause.phase = *m_Pause.game.mode != PAUSE_MODE_LIVE
                ? M_PAUSE_CLOSE
                : M_CONFIRM_EXIT;
            break;
        }
        FrameTimer_Set(&m_Pause.time, 0);
    }
    if (!m_Pause.replay_end && Buttons_IsPressed(BUTTONS_MASK_retry)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_MarkChosen(M_RETRY_CHILD);
        M_SetPhase(M_PAUSE_CLOSE);
        MenuCursor_Select(&m_Pause.selection, M_RETRY);
        M_CloseBackdrop();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_quit)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_MarkChosen(M_QUIT_CHILD);
        M_SetPhase(M_PAUSE_CLOSE);
        MenuCursor_Select(&m_Pause.selection, M_TITLE);
    }
    if (!m_Pause.replay_end) {
        M_Escape();
    }
}

static void M_Confirm(void)
{
    if (m_Pause.time.current < M_PROMPT_FRAMES) {
        return;
    }
    if (m_Pause.time.current == M_PROMPT_FRAMES) {
        MenuCursor_Push(&m_Pause.selection);
        m_Pause.selection.count = 2;
        m_Pause.selection.clamp = false;
        MenuCursor_Select(&m_Pause.selection, 1);
        Anm_Interrupt(m_Pause.root, M_OPEN_INTERRUPT);
    }
    if (m_Pause.time.current < M_ANSWER_FRAMES) {
        return;
    }
    if (m_Pause.time.current == M_ANSWER_FRAMES) {
        M_SignalChoice(M_ANSWER_INTERRUPT);
    }
    if (M_MoveVertical()) {
        M_SignalChoice(M_ANSWER_INTERRUPT);
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        if (m_Pause.selection.selection == 0) {
            M_MarkChosen(M_YES_CHILD);
            M_SetPhase(
                m_Pause.phase == M_CONFIRM_SAVE //
                    ? M_RESOLVE_SAVE
                    : M_RESOLVE_EXIT);
        } else {
            M_MarkChosen(M_NO_CHILD);
            M_SetPhase(M_RESOLVE_EXIT);
        }
    }
    M_Escape();
}

static void M_UpdatePause(void)
{
    switch (m_Pause.phase) {
    case M_PAUSE_OPEN:
    case M_REPLAY_END_OPEN:
        if (m_Pause.time.current < M_OPEN_FRAMES) {
            break;
        }
        m_Pause.replay_end = m_Pause.phase == M_REPLAY_END_OPEN;
        m_Pause.phase = M_PAUSE_CHOICES;
        m_Pause.selection.count = 4;
        if (*m_Pause.game.mode != PAUSE_MODE_LIVE || m_Pause.replay_end) {
            MenuCursor_Disable(&m_Pause.selection, M_SAVE);
        }
        if (m_Pause.replay_end) {
            MenuCursor_Disable(&m_Pause.selection, M_RESUME);
        }
        m_Pause.selection.clamp = false;
        MenuCursor_Select(
            &m_Pause.selection, m_Pause.replay_end ? M_TITLE : M_RESUME);
        M_SignalChoice(M_CHOICE_INTERRUPT);
        break;
    case M_PAUSE_CHOICES:
        M_UpdatePauseChoices();
        break;
    case M_CONFIRM_EXIT:
    case M_CONFIRM_SAVE:
        M_Confirm();
        break;
    case M_RESOLVE_EXIT:
        if (m_Pause.time.current < M_RESOLVE_FRAMES) {
            break;
        }
        if (m_Pause.selection.selection == 0) {
            Anm_Interrupt(m_Pause.root, M_CLOSE_INTERRUPT);
            m_Pause.phase = M_PAUSE_CLOSE;
            MenuCursor_Pop(&m_Pause.selection);
        } else {
            MenuCursor_Pop(&m_Pause.selection);
            M_SignalChoice(M_CHOICE_INTERRUPT);
            M_SetPhase(M_PAUSE_CHOICES);
            break;
        }
        FrameTimer_Set(&m_Pause.time, 0);
        break;
    case M_RESOLVE_SAVE:
        if (m_Pause.time.current >= M_RESOLVE_FRAMES) {
            M_OpenSlots(M_PAUSE_SLOTS);
        }
        break;
    case M_PAUSE_SLOTS:
        M_UpdateSlots(M_PAUSE_EDITOR, M_PAUSE_CLOSE, 4);
        break;
    case M_PAUSE_EDITOR:
        M_UpdateEditor(M_PAUSE_SLOTS);
        break;
    case M_PAUSE_CLOSE:
        if (m_Pause.time.current < M_CLOSE_FRAMES) {
            break;
        }
        m_Pause.phase = M_IDLE;
        switch ((M_PAUSE_CHOICE)m_Pause.selection.selection) {
        case M_RESUME:
            M_Resume();
            break;
        case M_TITLE:
            M_CloseAnimations();
            M_ExitTitle();
            break;
        case M_RETRY:
            M_CloseAnimations();
            m_Pause.game.exit(
                *m_Pause.game.mode != PAUSE_MODE_LIVE
                    ? PAUSE_RESULT_REPLAY_RETRY
                    : PAUSE_RESULT_RETRY);
            break;
        case M_SAVE:
            break;
        }
        break;
    default:
        break;
    }
}

static void M_OpenResultChoices(
    const M_PHASE phase, const int32_t script, const int32_t count)
{
    m_Pause.root = M_Spawn(GUI_SLOT, script);
    m_Pause.phase = phase;
    m_Pause.selection.count = count;
    m_Pause.selection.clamp = false;
    MenuCursor_Select(&m_Pause.selection, 0);
    Anm_Interrupt(m_Pause.root, M_ROWS_INTERRUPT);
    M_SignalChoice(M_CHOICE_INTERRUPT);
}

static void M_PrepareRecords(void)
{
    const HIGH_SCORE *const scores =
        Progress_GetRecord(g_Session->run.character, g_Session->run.partner)
            ->high_scores[g_Session->run.difficulty];
    if (g_Session->score.value < scores[HIGH_SCORE_LIST_SIZE - 1].score) {
        m_Pause.no_record = true;
        return;
    }
    HIGH_SCORE score = {};
    score.score = g_Session->score.value;
    score.continues = (uint8_t)g_Session->player.continues;
    const int32_t stage = g_Session->run.stage;
    if (stage == STAGE_EXTRA && m_Pause.save_mode) {
        Session_SetStage(HIGH_SCORE_CLEARED_STAGE);
    }
    score.stage = (uint8_t)g_Session->run.stage;
    score.date = m_Pause.timestamp;
    memcpy(score.name, "        ", sizeof(score.name));
    const float rate = (float)(g_FrameTiming->elapsed / g_FrameTiming->limit);
    score.slowdown = (float)(100.0 - (double)rate * 100.0);
    const int32_t row = Progress_InsertHighScore(
        g_Session->run.character, g_Session->run.partner,
        g_Session->run.difficulty, &score);
    if (stage == STAGE_EXTRA && m_Pause.save_mode) {
        Session_SetStage(stage);
    }
    m_Pause.no_record = row < 0;
    if (row >= 0) {
        for (int32_t i = HIGH_SCORE_LIST_SIZE - 1; i > row; i--) {
            m_Pause.rows[i] = m_Pause.rows[i - 1];
            m_Pause.row_dates[i] = m_Pause.row_dates[i - 1];
        }
        m_Pause.rows[row] = m_Pause.calendar;
        m_Pause.row_dates[row] = score.date;
        m_Pause.selection.count = SAVED_REPLAY_NUMBERED_COUNT;
        m_Pause.selection.clamp = false;
        MenuCursor_Select(&m_Pause.selection, row);
        M_SetName();
    }
}

static void M_PrepareResult(const bool game_over)
{
    if (m_Pause.time.current < M_OPEN_FRAMES) {
        return;
    }
    Gui_CommitScore();
    if ((*m_Pause.game.stage_flags & PAUSE_STAGE_PRACTICE) != 0) {
        Progress_KeepPracticeScore(
            g_Session->run.character, g_Session->run.partner,
            g_Session->run.difficulty, g_Session->run.stage,
            g_Session->score.value);
        M_OpenResultChoices(
            game_over ? M_OVER_CHOICES : M_CONTINUE_CHOICES,
            game_over //
                ? (m_Pause.save_mode ? M_OVER_SCRIPT : M_PRACTICE_SCRIPT)
                : M_CONTINUE_SCRIPT,
            game_over ? 3 : 4);
        return;
    }
    M_PrepareRecords();
    FrameTimer_Set(&m_Pause.time, 0);
    if (!m_Pause.no_record) {
        m_Pause.phase = game_over ? M_OVER_NAME : M_CONTINUE_NAME;
        M_Show(false);
        return;
    }
    M_OpenResultChoices(
        M_CONTINUE_CHOICES, M_CONTINUE_SCRIPT, game_over ? 3 : 4);
}

static void M_UpdateResultChoices(const bool game_over)
{
    if (M_MoveVertical()) {
        M_SignalChoice(M_CHOICE_INTERRUPT);
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_MarkChosen(M_RESULT_CHILD + m_Pause.selection.selection);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_SetPhase(game_over ? M_OVER_CLOSE : M_CONTINUE_CLOSE);
        Gui_CommitScore();
        const int32_t choice = m_Pause.selection.selection;
        if (choice == (game_over ? 1 : 2)) {
            M_OpenSlots(game_over ? M_OVER_SLOTS : M_CONTINUE_SLOTS);
        } else if (game_over || choice == 1 || choice == 3) {
            M_SetPhase(game_over ? M_OVER_CLOSE : M_CONTINUE_CLOSE);
            Sound_PlayEffect(SOUND_EFFECT_OK);
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        const int32_t choice = game_over ? 0 : 1;
        if (m_Pause.selection.selection != choice) {
            MenuCursor_Select(&m_Pause.selection, choice);
            M_SignalChoice(M_CHOICE_INTERRUPT);
        }
    }
}

static void M_FinishRecordName(const bool game_over)
{
    M_OpenResultChoices(
        game_over ? M_OVER_CHOICES : M_CONTINUE_CHOICES,
        game_over ? M_OVER_SCRIPT : M_CONTINUE_SCRIPT, game_over ? 3 : 4);
    M_Show(true);
}

static void M_EditRecord(const bool game_over)
{
    if (m_Pause.time.current < M_OPEN_FRAMES) {
        return;
    }
    if (!m_Pause.no_record && MenuName_Move(&m_Pause.keyboard)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (m_Pause.no_record) {
            M_FinishRecordName(game_over);
            return;
        }
        const int32_t key = m_Pause.keyboard.selection;
        if (key <= MENU_NAME_SPACE) {
            MenuName_Type(&m_Pause.name, &m_Pause.keyboard);
        } else if (key == MENU_NAME_BACK) {
            if (m_Pause.name.cursor == 0) {
                return;
            }
            MenuName_Erase(&m_Pause.name);
        } else {
            const LAST_NAME name = M_GetLastName();
            Progress_SetHighScoreName(
                g_Session->run.character, g_Session->run.partner,
                g_Session->run.difficulty, m_Pause.selection.selection, &name);
            Progress_SetLastName(&name);
            Progress_Save();
            M_FinishRecordName(game_over);
            return;
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        if (m_Pause.selection.selection >= 0) {
            if (m_Pause.name.cursor > 0) {
                Sound_PlayEffect(SOUND_EFFECT_CANCEL);
                MenuName_Erase(&m_Pause.name);
            }
        } else {
            M_FinishRecordName(game_over);
        }
    }
}

static void M_CloseResult(const bool game_over)
{
    if (m_Pause.time.current < M_CLOSE_FRAMES) {
        return;
    }
    m_Pause.phase = M_CONTINUE_CLOSE;
    FrameTimer_Reset(&m_Pause.time);
    M_CloseAnimations();
    GameTime_SlowDown(m_Pause.saved_speed);
    m_Pause.phase = M_FINISHED;
    const int32_t choice = m_Pause.selection.selection;
    if (game_over) {
        if (choice == 2) {
            m_Pause.game.exit(PAUSE_RESULT_RETRY);
        } else {
            M_ExitTitle();
        }
    } else if (choice == 0) {
        m_Pause.game.exit(
            m_Pause.save_mode ? PAUSE_RESULT_RETRY : PAUSE_RESULT_CONTINUE);
    } else if (choice == 3) {
        m_Pause.game.exit(PAUSE_RESULT_RETRY);
    } else {
        M_ExitTitle();
    }
}

static void M_UpdateResult(void)
{
    switch (m_Pause.phase) {
    case M_CONTINUE_WAIT:
    case M_OVER_WAIT:
        if (m_Pause.time.current >= M_OPEN_FRAMES
            && Buttons_IsPressed(BUTTONS_MASK_ok)) {
            Sound_PlayEffect(SOUND_EFFECT_OK);
            Anm_Interrupt(m_Pause.root, M_PREPARE_INTERRUPT);
            M_SetPhase(
                m_Pause.phase == M_CONTINUE_WAIT //
                    ? M_CONTINUE_PREPARE
                    : M_OVER_PREPARE);
        }
        break;
    case M_CONTINUE_PREPARE:
    case M_OVER_PREPARE:
        M_PrepareResult(m_Pause.phase == M_OVER_PREPARE);
        break;
    case M_CONTINUE_CHOICES:
    case M_OVER_CHOICES:
        M_UpdateResultChoices(m_Pause.phase == M_OVER_CHOICES);
        break;
    case M_CONTINUE_SLOTS:
        M_UpdateSlots(M_CONTINUE_EDITOR, M_CONTINUE_CHOICES, 4);
        break;
    case M_OVER_SLOTS:
        M_UpdateSlots(M_OVER_EDITOR, M_OVER_CHOICES, 3);
        break;
    case M_CONTINUE_EDITOR:
        M_UpdateEditor(M_CONTINUE_SLOTS);
        break;
    case M_OVER_EDITOR:
        M_UpdateEditor(M_OVER_SLOTS);
        break;
    case M_CONTINUE_NAME:
    case M_OVER_NAME:
        M_EditRecord(m_Pause.phase == M_OVER_NAME);
        break;
    case M_CONTINUE_CLOSE:
    case M_OVER_CLOSE:
        M_CloseResult(m_Pause.phase == M_OVER_CLOSE);
        break;
    default:
        break;
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (!m_Pause.registered) {
        return CHAIN_CONTINUE;
    }
    if (m_Pause.phase == M_IDLE) {
        if (!m_Pause.active
            && (*m_Pause.game.stage_flags & PAUSE_STAGE_DEMO) == 0
            && (Buttons_IsPressed(BUTTONS_MASK_menu)
                || (*m_Pause.game.runtime_flags & PAUSE_RUNTIME_AUTO_PAUSE)
                    != 0)
            && m_Pause.game.state_flags != nullptr
            && (*m_Pause.game.state_flags & PAUSE_STATE_ALLOWED) != 0
            && *m_Pause.game.frames >= M_IDLE_FRAMES) {
            Result_Log(Pause_Open(PAUSE_ENTRY_NORMAL), LOG_LEVEL_WARNING);
        }
    } else if (m_Pause.phase <= M_PAUSE_UNUSED) {
        M_UpdatePause();
    } else if (m_Pause.phase <= M_OVER_CLOSE) {
        M_UpdateResult();
    }
    FrameTimer_Tick(&m_Pause.time, GameTime_GetSpeed());
    FrameTimer_Tick(&m_Pause.secondary_time, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static void M_DrawReplayRow(
    const int32_t slot, const VEC3 pos, const char *const name,
    const REPLAY_CALENDAR *const date, const int32_t character,
    const int32_t partner, const int32_t difficulty, const int32_t stage)
{
    const int32_t shot = character * SCORE_PARTNER_COUNT + partner;
    const char *const shot_name = g_Strings[STRING_SHOT_TYPE_REIMU_A + shot];
    const char *const rank =
        g_Strings[STRING_DIFFICULTY_INITIAL_EASY + difficulty];
    const char *const last = g_Strings[STRING_STAGE_SHORT_TEST + stage];
    if (date->valid) {
        Ascii_AddFormat(
            pos, g_Strings[STRING_REPLAY_SAVE_SLOT], slot + 1, name, date->year,
            date->month, date->day, shot_name, rank, last);
    } else {
        Ascii_AddFormat(
            pos, g_Strings[STRING_REPLAY_SAVE_UNDATED], slot + 1, name,
            shot_name, rank, last);
    }
}

static void M_DrawSlots(void)
{
    for (int32_t row = 0; row < SAVED_REPLAY_NUMBERED_COUNT; row++) {
        const VEC3 pos = { 48, (float)(64 + row * 15), 0 };
        Ascii_SetColor(
            row == m_Pause.selection.selection ? 0xffffff00 : 0xff808080);
        const SAVED_REPLAY *const entry = Saves_GetSlot(row);
        if (entry != nullptr && entry->valid) {
            const REPLAY_SUMMARY *const summary = &entry->summary;
            M_DrawReplayRow(
                row, pos, entry->display_name, &entry->calendar,
                summary->character, summary->partner, summary->difficulty,
                summary->last_stage);
        } else {
            Ascii_AddFormat(pos, g_Strings[STRING_REPLAY_SAVE_EMPTY], row + 1);
        }
    }
    Ascii_SetColor(COLOR_WHITE);
}

static void M_DrawEditor(void)
{
    const int32_t row = m_Pause.selection.selection;
    VEC3 pos = { 102, 224, 0 };
    if (m_Pause.time.current < M_OPEN_FRAMES) {
        const double start = row * 15.0 + 64.0;
        pos.y = (float)(start + (224.0 - start) * m_Pause.time.current / 10.0);
    }
    MenuName_Draw(
        &m_Pause.name, &m_Pause.keyboard, pos, (VEC3) { 112, 320, 0 });
    pos.x = 48;
    M_DrawReplayRow(
        row, pos, "        ", &m_Pause.editor_calendar, g_Replay->character,
        g_Replay->partner, g_Replay->difficulty, g_Session->run.stage);
}

static void M_DrawRanking(void)
{
    Ascii_AddString((VEC3) { 48, 64, 0 }, g_Strings[STRING_NAME_ENTRY_HEADER]);
    const int32_t selected =
        m_Pause.no_record ? -1 : m_Pause.selection.selection;
    if (!m_Pause.no_record) {
        MenuName_Draw(
            &m_Pause.name, &m_Pause.keyboard,
            (VEC3) { 75, (float)(96 + selected * 18), 0 },
            (VEC3) { 112, 320, 0 });
    }
    const HIGH_SCORE *const scores =
        Progress_GetRecord(g_Session->run.character, g_Session->run.partner)
            ->high_scores[g_Session->run.difficulty];
    for (int32_t row = 0; row < HIGH_SCORE_LIST_SIZE; row++) {
        const HIGH_SCORE *const score = &scores[row];
        const REPLAY_CALENDAR *const date = &m_Pause.rows[row];
        Ascii_SetColor(row == selected ? 0xffffff00 : 0xff808080);
        const VEC3 pos = { 48, (float)(96 + row * 18), 0 };
        char name[HIGH_SCORE_NAME_BYTES + 1];
        memcpy(name, score->name, HIGH_SCORE_NAME_BYTES);
        name[HIGH_SCORE_NAME_BYTES] = 0;
        if (score->date != 0 && score->date == m_Pause.row_dates[row]
            && date->valid) {
            const int32_t last = STRING_STAGE_EXTRA_CLEAR - STRING_STAGE_TEST;
            const int32_t stage = score->stage <= last ? score->stage : 0;
            Ascii_AddFormat(
                pos, g_Strings[STRING_NAME_ENTRY], row + 1, name,
                (long)score->score, (int8_t)score->continues, date->year,
                date->month, date->day, g_Strings[STRING_STAGE_TEST + stage]);
        } else {
            Ascii_AddFormat(
                pos, g_Strings[STRING_NAME_ENTRY_EMPTY], row + 1, name,
                (long)score->score, (int8_t)score->continues);
        }
    }
    Ascii_SetColor(COLOR_WHITE);
}

static CHAIN_STATUS M_DrawSession(void *const arg)
{
    const ASCII_FONT font = g_AsciiText->font;
    Ascii_SetShadow(true);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    if (Anm_Find(m_Pause.backdrop) == nullptr) {
        m_Pause.backdrop = 0;
        m_Pause.backdrop_closing = false;
    } else {
        const ANM_VM *const tint =
            M_FindChild(m_Pause.backdrop, M_TEXT_SLOT, M_TINT_SCRIPT);
        if (tint != nullptr) {
            Render_SetOverlayColor(tint->color | 0xff000000u);
        }
    }
    switch (m_Pause.phase) {
    case M_PAUSE_SLOTS:
    case M_CONTINUE_SLOTS:
    case M_OVER_SLOTS:
        M_DrawSlots();
        break;
    case M_PAUSE_EDITOR:
    case M_CONTINUE_EDITOR:
    case M_OVER_EDITOR:
        M_DrawEditor();
        break;
    case M_CONTINUE_NAME:
    case M_OVER_NAME:
        M_DrawRanking();
        break;
    default:
        break;
    }
    Ascii_SetFont(font);
    Ascii_SetShadow(false);
    return CHAIN_CONTINUE;
}

static RESULT M_Begin(const SCENE from)
{
    FAIL_IF(
        !m_Pause.registered || from != SCENE_GAMEPLAY
            || g_SceneStack->payload == nullptr
            || g_SceneStack->payload_size != sizeof(PAUSE_ENTRY),
        "Pause requires a bound gameplay owner and entry payload");
    const PAUSE_ENTRY entry = *(const PAUSE_ENTRY *)g_SceneStack->payload;
    FAIL_IF(
        entry < PAUSE_ENTRY_NORMAL || entry > PAUSE_ENTRY_STAGE_CLEAR,
        "Invalid pause marker entry");
    m_Pause.active = true;
    switch (entry) {
    case PAUSE_ENTRY_NORMAL:
        m_Pause.phase = M_PAUSE_OPEN;
        break;
    case PAUSE_ENTRY_REPLAY_END:
        m_Pause.phase = M_REPLAY_END_OPEN;
        break;
    case PAUSE_ENTRY_GAME_OVER:
        m_Pause.phase = (*m_Pause.game.stage_flags & PAUSE_STAGE_PRACTICE) != 0
            ? M_OVER_PREPARE
            : M_CONTINUE_PREPARE;
        break;
    case PAUSE_ENTRY_STAGE_CLEAR:
        m_Pause.phase = M_OVER_PREPARE;
        break;
    }
    FrameTimer_Reset(&m_Pause.time);
    FrameTimer_Reset(&m_Pause.secondary_time);
    m_Pause.selection.disabled_count = 0;
    m_Pause.selection.depth = 0;
    m_Pause.game.set_paused(true);
    m_Pause.backdrop = M_Spawn(M_TEXT_SLOT, M_BACKDROP_SCRIPT);
    m_Pause.backdrop_closing = false;
    const ANM_VM *const backdrop = Anm_Find(m_Pause.backdrop);
    if (backdrop != nullptr && backdrop->sprite_data != nullptr) {
        const ANM_SPRITE *const sprite = backdrop->sprite_data;
        Anm_RequestScreenCopy(
            sprite->texture, (GFX_RECT) { 32, 16, 384, 448 },
            (GFX_RECT) {
                (int32_t)sprite->x0,
                (int32_t)sprite->y0,
                (int32_t)sprite->width,
                (int32_t)sprite->height,
            });
    }
    if (entry == PAUSE_ENTRY_NORMAL || entry == PAUSE_ENTRY_REPLAY_END) {
        int32_t script = M_REPLAY_END_SCRIPT;
        if (entry != PAUSE_ENTRY_REPLAY_END) {
            const bool live = *m_Pause.game.mode == PAUSE_MODE_LIVE;
            script = live ? M_LIVE_SCRIPT : M_REPLAY_SCRIPT;
        }
        m_Pause.root = M_Spawn(GUI_SLOT, script);
        Anm_Interrupt(m_Pause.root, M_ROWS_INTERRUPT);
        if (entry == PAUSE_ENTRY_NORMAL) {
            Sound_PlayEffect(SOUND_EFFECT_PAUSE);
        }
        if (M_UsesPauseMusic()) {
            Sound_PauseMusic();
        }
    } else {
        Sound_PrepareMusic(0, "bgm/th10_17.wav");
        Sound_PlayPreparedMusic(0);
        Progress_MarkBgmHeard(17);
        m_Pause.save_mode = false;
    }
    m_Pause.saved_speed = GameTime_GetSpeed();
    GameTime_Resume();
    m_Pause.saved_audio = *m_Pause.game.audio_state;
    m_Pause.game.set_audio_state(entry <= PAUSE_ENTRY_REPLAY_END ? 0 : 1);
    return OK;
}

static void M_End(const SCENE next)
{
    if (g_SceneStack->event == SCENE_EVENT_RESUME_GAME && m_Pause.registered
        && m_Pause.phase == M_IDLE) {
        m_Pause.active = false;
        m_Pause.phase = M_IDLE;
    } else {
        M_ClearOverlay();
    }
}

static void M_Continue(void *const arg, void *const data)
{
    Result_Log(Pause_Open(PAUSE_ENTRY_REPLAY_END), LOG_LEVEL_WARNING);
}

static void M_OpenStageClear(void *const arg, void *const data)
{
    Result_Log(Pause_Open(PAUSE_ENTRY_STAGE_CLEAR), LOG_LEVEL_WARNING);
}

// Opens the game over menu, or in a replay the menu at its end.
static void M_OpenGameOver(void *const arg, void *const data)
{
    const bool replay =
        m_Pause.game.mode != nullptr && *m_Pause.game.mode == PAUSE_MODE_REPLAY;
    const PAUSE_ENTRY entry =
        replay ? PAUSE_ENTRY_REPLAY_END : PAUSE_ENTRY_GAME_OVER;
    Result_Log(Pause_Open(entry), LOG_LEVEL_WARNING);
}

static void M_Deleted(void *const arg)
{
    Pause_Remove();
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .end = M_End,
};

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .end = M_End,
};

RESULT Pause_Register(const PAUSE_GAME *const game)
{
    FAIL_IF(
        game == nullptr || game->runtime_flags == nullptr
            || game->stage_flags == nullptr || game->mode == nullptr
            || game->frames == nullptr || game->audio_state == nullptr
            || game->set_paused == nullptr || game->set_audio_state == nullptr
            || game->exit == nullptr,
        "Pause requires a complete gameplay view");
    const PAUSE_GAME binding = *game;
    if (!m_Pause.registered) {
        MUST(Hook_SubscribeAll(m_Subscriptions, ARRAY_SIZE(m_Subscriptions)));
    } else {
        if (Scene_IsOpen(SCENE_PAUSE) || Scene_IsOpen(SCENE_GAME_OVER)) {
            Scene_Notify(SCENE_EVENT_RESUME_GAME);
        }
        M_ClearOverlay();
        m_Calc.deleted = nullptr;
        Chain_Remove(&m_Calc);
        Chain_Remove(&m_Draw);
    }
    memset(&m_Pause, 0, sizeof(m_Pause));
    m_Pause.game = binding;
    m_Pause.registered = true;
    m_Pause.date_shot = -1;
    m_Pause.date_difficulty = -1;
    FrameTimer_Reset(&m_Pause.time);
    FrameTimer_Reset(&m_Pause.secondary_time);
    Chain_InitElem(&m_Calc, M_Update, nullptr);
    m_Calc.deleted = M_Deleted;
    Chain_InitElem(&m_Draw, M_DrawSession, nullptr);
    MUST(Chain_AddCalc(&m_Calc, M_CALC_PRIORITY));
    return Chain_AddDraw(&m_Draw, M_DRAW_PRIORITY);
}

void Pause_Remove(void)
{
    if (!m_Pause.registered) {
        return;
    }
    m_Pause.registered = false;
    m_Calc.deleted = nullptr;
    Chain_Remove(&m_Calc);
    Chain_Remove(&m_Draw);
    for (size_t i = 0; i < ARRAY_SIZE(m_Subscriptions); i++) {
        Hook_Unsubscribe(
            m_Subscriptions[i].event, m_Subscriptions[i].fn,
            m_Subscriptions[i].arg);
    }
    if (Scene_IsOpen(SCENE_PAUSE) || Scene_IsOpen(SCENE_GAME_OVER)) {
        Scene_Notify(SCENE_EVENT_RESUME_GAME);
    }
    M_ClearOverlay();
    m_Pause.backdrop = 0;
    m_Pause.backdrop_closing = false;
    memset(&m_Pause.game, 0, sizeof(m_Pause.game));
}

RESULT Pause_Open(const PAUSE_ENTRY entry)
{
    FAIL_IF(!m_Pause.registered, "Pause has no gameplay binding");
    FAIL_IF(
        entry < PAUSE_ENTRY_NORMAL || entry > PAUSE_ENTRY_STAGE_CLEAR,
        "Invalid pause entry");
    FAIL_IF(
        m_Pause.active || !Scene_IsOpen(SCENE_GAMEPLAY)
            || g_SceneStack->scenes[g_SceneStack->depth - 1] != SCENE_GAMEPLAY,
        "Pause requires uncovered gameplay");
    if ((entry == PAUSE_ENTRY_GAME_OVER || entry == PAUSE_ENTRY_STAGE_CLEAR)
        && *m_Pause.game.mode == PAUSE_MODE_REPLAY) {
        // Replay playback has no game over menu: it returns to the title.
        M_ExitTitle();
        return OK;
    }
    FAIL_IF(!M_AreChoicesValid(), "Invalid pause choices");
    const ANM_FILE *const text = Anm_GetFile(M_TEXT_SLOT);
    const ANM_FILE *const front = Anm_GetFile(GUI_SLOT);
    FAIL_IF(
        text == nullptr || text->script_count <= M_BACKDROP_SCRIPT
            || front == nullptr || front->script_count <= M_PRACTICE_SCRIPT
            || Anm_GetFile(ASCII_SLOT) == nullptr,
        "Pause animation resources are not loaded");
    Saves_RequestReplayScan();
    Scene_NotifyWith(
        entry <= PAUSE_ENTRY_REPLAY_END //
            ? SCENE_EVENT_OPEN_PAUSE
            : SCENE_EVENT_OPEN_GAME_OVER,
        &entry, sizeof(entry));
    FAIL_IF(!m_Pause.active, "Pause scene did not open");
    return OK;
}

void Pause_UpdateDates(void)
{
    if (!m_Pause.registered) {
        return;
    }
    m_Pause.timestamp = Host_GetDate();
    Replay_GetCalendar(m_Pause.timestamp, &m_Pause.calendar);
    if (!M_AreChoicesValid()) {
        return;
    }
    const int32_t shot =
        g_Session->run.character * SCORE_PARTNER_COUNT + g_Session->run.partner;
    const int32_t difficulty = g_Session->run.difficulty;
    const bool changed =
        shot != m_Pause.date_shot || difficulty != m_Pause.date_difficulty;
    m_Pause.date_shot = shot;
    m_Pause.date_difficulty = difficulty;
    const HIGH_SCORE *const scores =
        g_Progress->records[shot].high_scores[difficulty];
    for (int32_t row = 0; row < HIGH_SCORE_LIST_SIZE; row++) {
        if (changed || m_Pause.row_dates[row] != scores[row].date) {
            m_Pause.row_dates[row] = scores[row].date;
            Replay_GetCalendar(scores[row].date, &m_Pause.rows[row]);
        }
    }
}
