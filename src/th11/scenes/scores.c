#include "th11/scenes/scores.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/frame_timing.h"
#include "th11/menu.h"
#include "th11/progress.h"
#include "th11/replay.h"
#include "th11/scenes/title.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"

#include <string.h>
#include <time.h>

#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 54
#define M_LAYER 22
#define M_FRAME_SCRIPT 92
#define M_BACKDROP_SCRIPT 100
#define M_PORTRAIT_SCRIPT 150
#define M_SHOT_SCRIPT 152
#define M_DIFFICULTY_SCRIPT 158
#define M_LEFT_ARROW_SCRIPT 166
#define M_RIGHT_ARROW_SCRIPT 167
#define M_UP_ARROW_SCRIPT 168
#define M_DOWN_ARROW_SCRIPT 169
#define M_FOOTER_SCRIPT 18
#define M_OPEN_CALCS 6
#define M_LEAVE_CALCS 6
#define M_END 1
#define M_PRESSED 2
#define M_TEXT_SLOT 0
#define M_ROW_SCRIPT 25
#define M_ROWS 10

#define M_EDITOR_DRAW_CALCS 10
#define M_GRID_COLUMNS 13
#define M_GRID_CELLS 91
#define M_NAME_BYTES 8
#define M_SPACE_CELL 88
#define M_BACK_CELL 89
#define M_END_CELL 90
#define M_ENTRY_SCRIPT 102
#define M_SAVE_SCRIPT 103

typedef enum {
    M_PHASE_INIT,
    M_PHASE_OPEN,
    M_PHASE_BROWSE,
    M_PHASE_LEAVE,
} M_PHASE;

typedef enum {
    M_SAVE_INIT,
    M_SAVE_OPEN,
    M_SAVE_SLOTS,
    M_SAVE_EDIT,
    M_SAVE_LEAVE,
} M_SAVE_PHASE;

typedef struct {
    int64_t value;
    struct tm calendar;
    bool valid;
} M_DATE;

typedef struct {
    ANM_ID footer;
    ANM_ID rows[M_ROWS];
} M_BOARD;

typedef struct {
    LAST_NAME name;
    int32_t cursor;
    int32_t row;
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    bool handoff;
    REPLAY_CALENDAR calendar;
} M_ENTRY;

static M_ENTRY m_Entry;
static int64_t m_CurrentTimestamp;
static M_DATE m_CurrentDate;
static REPLAY_CALENDAR m_CurrentCalendar;

static const char m_NameKeys[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-=.,!?@:;[]"
    "()_/{}|~^#$%&*   ";

static const char *const m_ReplayCharacters[] = {
    "ReimuA ", "ReimuB ", "ReimuC ", "MarisaA", "MarisaB", "MarisaC",
};

static const char *const m_ReplayDifficulties[] = {
    "Easy   ", "Normal ", "Hard   ", "Lunatic", "Extra  ",
};

static const char *const m_ReplayStages[] = {
    "tst", "St1", "St2", "St3", "St4", "St5", "St6", "Ex ", "All", "ExA",
};

static M_BOARD m_Board;
static M_DATE m_Dates[SCORE_SHOT_COUNT][SCORE_DIFFICULTY_COUNT][M_ROWS];
static int32_t m_SequencePosition;
static int32_t m_SequenceFrames;
static const uint16_t m_Sequence[] = {
    22, 4, 28, 12, 15, 18, 25, 8, 5, 8, 8, 21,
};

static const int32_t m_FixedScripts[] = {
    M_LEFT_ARROW_SCRIPT,
    M_RIGHT_ARROW_SCRIPT,
    M_UP_ARROW_SCRIPT,
    M_DOWN_ARROW_SCRIPT,
    163,
    164,
    165,
    170,
};

static const char *const m_StageNames[] = {
    "test   ", "Stage 1", "Stage 2", "Stage 3", "Stage 4",
    "Stage 5", "Stage 6", "Extra  ", "Clear  ", "ExClear",
};

static int32_t M_Selected(const MENU_CURSOR_KIND cursor)
{
    return g_Menu->cursors[cursor].selection;
}

static void M_EndRows(void)
{
    for (int32_t row = 0; row < M_ROWS; row++) {
        Anm_Interrupt(m_Board.rows[row], M_END);
        m_Board.rows[row] = 0;
    }
}

static void M_Refresh(void)
{
    const int32_t shot = M_Selected(MENU_CURSOR_PRIMARY);
    const int32_t difficulty = M_Selected(MENU_CURSOR_SECONDARY);
    int32_t skip = (M_Selected(MENU_CURSOR_TERTIARY) - 1) * M_ROWS;
    int32_t card = 0;
    for (; card < SPELL_CARD_COUNT && skip > 0; card++) {
        if (Saves_GetSpellCardDifficulty(card) == difficulty) {
            skip--;
        }
    }
    for (int32_t row = 0; row < M_ROWS; row++) {
        while (card < SPELL_CARD_COUNT
               && Saves_GetSpellCardDifficulty(card) != difficulty) {
            card++;
        }
        ANM_VM *const vm = Anm_Find(m_Board.rows[row]);
        if (vm == nullptr) {
            m_Board.rows[row] = 0;
            if (card < SPELL_CARD_COUNT) {
                card++;
            }
            continue;
        }
        if (card >= SPELL_CARD_COUNT) {
            Result_Log(
                Anm_RenderText(
                    vm, ANM_TEXT_CENTER, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 0,
                    " "),
                LOG_LEVEL_WARNING);
            continue;
        }
        const SPELL_CARD_HISTORY *const total =
            &g_Progress->records[SCORE_ALL_SHOTS].spell_cards[card];
        const SPELL_CARD_HISTORY *const history =
            &g_Progress->records[shot].spell_cards[card];
        if (total->attempts != 0) {
            char name[SPELL_CARD_NAME_BYTES + 1];
            const uint8_t *const end =
                memchr(total->name, 0, sizeof(total->name));
            size_t length = end != nullptr //
                ? (size_t)(end - total->name)
                : sizeof(total->name);
            memcpy(name, total->name, length);
            if (length < 42) {
                memset(name + length, ' ', 42 - length);
                length = 42;
            }
            name[length] = 0;
            char *decoded = nullptr;
            if (Result_Log(
                    Cp932_Decode(name, length, &decoded), LOG_LEVEL_WARNING)) {
                Result_Log(
                    Anm_RenderTextFmt(
                        vm, ANM_TEXT_CENTER, 0,
                        history->captures != 0 ? 0xffff80 : 0xefefef, 0,
                        ANM_TEXT_GOTHIC, 0, "No.%3d %s %4d/%4d", card + 1,
                        decoded, history->captures, history->attempts),
                    LOG_LEVEL_WARNING);
            } else {
                Result_Log(
                    Anm_RenderText(
                        vm, ANM_TEXT_CENTER, 0, 0x808080, 0, ANM_TEXT_GOTHIC, 0,
                        " "),
                    LOG_LEVEL_WARNING);
            }
            Mem_Free(decoded);
        } else {
            Result_Log(
                Anm_RenderTextFmt(
                    vm, ANM_TEXT_CENTER, 0, 0x808080, 0, ANM_TEXT_GOTHIC, 0,
                    "No.%3d ？？？？？？？？？？？？？？？？？？？？？ %4d/%4d",
                    card + 1, history->captures, history->attempts),
                LOG_LEVEL_WARNING);
        }
        card++;
    }
}

static bool M_Watched(const uint16_t key)
{
    return (key >= 4 && key <= 43) || (key >= 45 && key <= 56 && key != 50)
        || key == 85 || key == 224 || key == 225 || key == 226 || key == 229;
}

static void M_Unlock(void)
{
    if (M_Selected(MENU_CURSOR_PRIMARY) != 3
        || M_Selected(MENU_CURSOR_SECONDARY) != SCORE_DIFFICULTY_EXTRA) {
        return;
    }
    if (Buttons_IsPressed(0x80103)) {
        m_SequencePosition = 0;
        m_SequenceFrames = 0;
    }
    const uint16_t key = Buttons_GetKeyPress();
    if (m_SequencePosition >= (int32_t)ARRAY_SIZE(m_Sequence)) {
        Progress_OpenAllPractice();
        Sound_PlayEffect(44);
        m_SequencePosition = 0;
    } else if (key == m_Sequence[m_SequencePosition]) {
        m_SequencePosition++;
        m_SequenceFrames = 0;
    } else if (M_Watched(key)) {
        m_SequencePosition = 0;
    }
    m_SequenceFrames++;
    if (m_SequenceFrames > 300) {
        m_SequencePosition = 0;
        m_SequenceFrames = 0;
    }
}

static void M_Open(void)
{
    memset(&m_Board, 0, sizeof(m_Board));
    Menu_SetCount(MENU_CURSOR_PRIMARY, SCORE_SHOT_COUNT);
    Menu_Select(MENU_CURSOR_PRIMARY, 0);
    Menu_SetCount(MENU_CURSOR_SECONDARY, SCORE_DIFFICULTY_COUNT);
    Menu_Select(MENU_CURSOR_SECONDARY, 1);
    Menu_SetClamp(MENU_CURSOR_SECONDARY, false);
    Menu_SetCount(
        MENU_CURSOR_TERTIARY, (Saves_CountSpellCards(1) + 9) / 10 + 1);
    Menu_Select(MENU_CURSOR_TERTIARY, 0);
    Menu_SetClamp(MENU_CURSOR_TERTIARY, false);
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Board.footer = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_FOOTER_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_BACKDROP_SCRIPT);
    Menu_Spawn(M_PORTRAIT_SCRIPT);
    Menu_Spawn(M_SHOT_SCRIPT);
    Menu_Spawn(M_DIFFICULTY_SCRIPT + 1);
    for (size_t i = 0; i < ARRAY_SIZE(m_FixedScripts); i++) {
        Menu_Spawn(m_FixedScripts[i]);
    }
    Menu_SetPhase(M_PHASE_OPEN);
}

static void M_Browse(void)
{
    const int32_t difficulty = M_Selected(MENU_CURSOR_SECONDARY);
    const int32_t shot = M_Selected(MENU_CURSOR_PRIMARY);
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        Menu_MoveCursorBy(MENU_CURSOR_SECONDARY, -1);
        Menu_InterruptNow(M_UP_ARROW_SCRIPT, M_PRESSED);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        Menu_MoveCursorBy(MENU_CURSOR_SECONDARY, 1);
        Menu_InterruptNow(M_DOWN_ARROW_SCRIPT, M_PRESSED);
    }
    const int32_t current_difficulty = M_Selected(MENU_CURSOR_SECONDARY);
    if (difficulty != current_difficulty) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        Menu_Release(M_DIFFICULTY_SCRIPT + difficulty);
        Menu_Spawn(M_DIFFICULTY_SCRIPT + current_difficulty);
        if (M_Selected(MENU_CURSOR_TERTIARY) > 0) {
            Menu_Select(MENU_CURSOR_TERTIARY, 1);
            M_Refresh();
        }
        Menu_SetCount(
            MENU_CURSOR_TERTIARY,
            (Saves_CountSpellCards(current_difficulty) + 9) / 10 + 1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
        Menu_InterruptNow(M_LEFT_ARROW_SCRIPT, M_PRESSED);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
        Menu_InterruptNow(M_RIGHT_ARROW_SCRIPT, M_PRESSED);
    }
    const int32_t current_shot = M_Selected(MENU_CURSOR_PRIMARY);
    if (shot != current_shot) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        if (shot / 3 != current_shot / 3) {
            Menu_Release(M_PORTRAIT_SCRIPT + shot / 3);
            Menu_Spawn(M_PORTRAIT_SCRIPT + current_shot / 3);
        }
        Menu_Release(M_SHOT_SCRIPT + shot);
        Menu_Spawn(M_SHOT_SCRIPT + current_shot);
        if (M_Selected(MENU_CURSOR_TERTIARY) > 0) {
            M_Refresh();
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (M_Selected(MENU_CURSOR_TERTIARY) == 0) {
            for (int32_t row = 0; row < M_ROWS; row++) {
                m_Board.rows[row] = Anm_Spawn(
                    ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, M_ROW_SCRIPT + row,
                    M_LAYER);
            }
        }
        Menu_MoveCursorBy(MENU_CURSOR_TERTIARY, 1);
        if (M_Selected(MENU_CURSOR_TERTIARY) == 0) {
            M_EndRows();
        } else {
            M_Refresh();
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    M_Unlock();
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Menu_SetPhase(M_PHASE_LEAVE);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Menu_Release(M_DIFFICULTY_SCRIPT + current_difficulty);
        Menu_Release(M_SHOT_SCRIPT + current_shot);
        Menu_Release(M_PORTRAIT_SCRIPT + current_shot / 3);
        for (size_t i = 0; i < ARRAY_SIZE(m_FixedScripts); i++) {
            Menu_Release(m_FixedScripts[i]);
        }
        M_EndRows();
    }
}

static void M_OpenFrame(void)
{
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Board.footer = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_FOOTER_SCRIPT, M_LAYER);
    }
}

static void M_CloseFrame(void)
{
    Menu_Release(M_FRAME_SCRIPT);
    Anm_Interrupt(m_Board.footer, M_END);
    m_Board.footer = 0;
}

static void M_InitName(void)
{
    memcpy(m_Entry.name.name, g_Progress->settings.last_name, M_NAME_BYTES);
    m_Entry.name.name[M_NAME_BYTES] = 0;
    m_Entry.cursor = M_NAME_BYTES;
    while (m_Entry.cursor > 0 && m_Entry.name.name[m_Entry.cursor - 1] == ' ') {
        m_Entry.cursor--;
    }
    Menu_SetCount(MENU_CURSOR_REPLAY, M_GRID_CELLS);
    Menu_SetClamp(MENU_CURSOR_REPLAY, false);
    Menu_Select(MENU_CURSOR_REPLAY, m_Entry.cursor == 0 ? 0 : M_END_CELL);
}

static void M_MoveName(void)
{
    const int32_t previous = M_Selected(MENU_CURSOR_REPLAY);
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        Menu_MoveCursorBy(MENU_CURSOR_REPLAY, -M_GRID_COLUMNS);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        Menu_MoveCursorBy(MENU_CURSOR_REPLAY, M_GRID_COLUMNS);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        const int32_t column = M_Selected(MENU_CURSOR_REPLAY) % M_GRID_COLUMNS;
        Menu_MoveCursorBy(
            MENU_CURSOR_REPLAY, column != 0 ? -1 : M_GRID_COLUMNS - 1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        const int32_t column = M_Selected(MENU_CURSOR_REPLAY) % M_GRID_COLUMNS;
        Menu_MoveCursorBy(
            MENU_CURSOR_REPLAY,
            column != M_GRID_COLUMNS - 1 ? 1 : 1 - M_GRID_COLUMNS);
    }
    if (previous != M_Selected(MENU_CURSOR_REPLAY)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
}

static void M_EraseName(void)
{
    m_Entry.cursor--;
    m_Entry.name.name[m_Entry.cursor] = ' ';
}

static void M_TypeName(const uint8_t value)
{
    if (m_Entry.cursor < M_NAME_BYTES) {
        m_Entry.name.name[m_Entry.cursor++] = value;
        if (m_Entry.cursor == M_NAME_BYTES) {
            Menu_Select(MENU_CURSOR_REPLAY, M_END_CELL);
        }
    } else {
        m_Entry.name.name[M_NAME_BYTES - 1] = value;
    }
}

static bool M_ValidChoices(
    const int32_t character, const int32_t partner, const int32_t difficulty)
{
    return character >= 0 && character < SCORE_CHARACTER_COUNT && partner >= 0
        && partner < SCORE_PARTNER_COUNT && difficulty >= 0
        && difficulty < SCORE_DIFFICULTY_COUNT;
}

static RESULT M_BeginEntry(const SCENE from)
{
    memset(&m_Entry, 0, sizeof(m_Entry));
    m_Entry.character = g_Session->run.character;
    m_Entry.partner = g_Session->run.partner;
    m_Entry.difficulty = g_Session->run.difficulty;
    FAIL_IF(
        !M_ValidChoices(m_Entry.character, m_Entry.partner, m_Entry.difficulty),
        "Invalid score entry choices");
    Menu_SetCount(MENU_CURSOR_PRIMARY, 30);
    Sound_PrepareMusic(0, "bgm/th10_17.wav");
    Sound_PlayPreparedMusic(0);
    Progress_MarkBgmHeard(17);
    M_OpenFrame();
    Menu_Spawn(M_ENTRY_SCRIPT);
    Menu_Spawn(M_PORTRAIT_SCRIPT + m_Entry.character);
    Menu_Spawn(M_SHOT_SCRIPT + m_Entry.character * 3 + m_Entry.partner);
    Menu_Spawn(M_DIFFICULTY_SCRIPT + m_Entry.difficulty);
    Menu_SetPhase(M_PHASE_OPEN);
    const HIGH_SCORE *const list =
        Progress_GetRecord(m_Entry.character, m_Entry.partner)
            ->high_scores[m_Entry.difficulty];
    m_Entry.row = -1;
    if (g_Session->score.value >= list[M_ROWS - 1].score) {
        HIGH_SCORE entry = {};
        entry.score = g_Session->score.value;
        entry.stage = HIGH_SCORE_CLEARED_STAGE;
        entry.continues = (uint8_t)g_Session->player.continues;
        memcpy(entry.name, "        ", sizeof(entry.name));
        entry.date = m_CurrentTimestamp;
        const float progress =
            (float)(g_FrameTiming->elapsed / g_FrameTiming->limit);
        entry.slowdown = (float)(100.0 - progress * 100.0);
        m_Entry.row = Progress_InsertHighScore(
            m_Entry.character, m_Entry.partner, m_Entry.difficulty, &entry);
        const int32_t shot = m_Entry.character * 3 + m_Entry.partner;
        for (int32_t row = M_ROWS - 1; row > m_Entry.row; row--) {
            m_Dates[shot][m_Entry.difficulty][row] =
                m_Dates[shot][m_Entry.difficulty][row - 1];
        }
        m_Dates[shot][m_Entry.difficulty][m_Entry.row] = m_CurrentDate;
        Menu_SetTimer(0);
        Menu_SetClamp(MENU_CURSOR_PRIMARY, false);
        Menu_Select(MENU_CURSOR_PRIMARY, m_Entry.row);
        M_InitName();
    } else {
        Menu_Select(MENU_CURSOR_PRIMARY, 0);
    }
    SESSION session = *g_Session;
    session.run.stage = 0;
    session.run.initial_stage = 0;
    Session_Restore(&session);
    return OK;
}

static void M_EditEntry(void)
{
    if (m_Entry.row >= 0) {
        M_MoveName();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (m_Entry.row >= 0) {
            const int32_t key = M_Selected(MENU_CURSOR_REPLAY);
            if (key <= M_SPACE_CELL) {
                M_TypeName((uint8_t)m_NameKeys[key]);
            } else if (key == M_BACK_CELL) {
                if (m_Entry.cursor == 0) {
                    return;
                }
                M_EraseName();
            } else {
                Progress_SetHighScoreName(
                    m_Entry.character, m_Entry.partner, m_Entry.difficulty,
                    m_Entry.row, &m_Entry.name);
                Progress_SetLastName(&m_Entry.name);
                Progress_Save();
                Menu_SetPhase(M_PHASE_LEAVE);
            }
        } else {
            Menu_SetPhase(M_PHASE_LEAVE);
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        if (m_Entry.row < 0) {
            Menu_SetPhase(M_PHASE_LEAVE);
            Sound_PlayEffect(SOUND_EFFECT_OK);
        } else if (m_Entry.cursor > 0) {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            M_EraseName();
        }
    }
}

static CHAIN_STATUS M_UpdateEntry(void)
{
    if (g_Menu->ran) {
        return CHAIN_CONTINUE;
    }
    Title_UpdateTimers();
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_INIT:
        break;
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(M_PHASE_BROWSE);
        }
        break;
    case M_PHASE_BROWSE:
        M_EditEntry();
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            m_Entry.handoff = true;
            Menu_SetScreen(MENU_SCREEN_REPLAY_SAVE);
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static void M_EndEntry(const SCENE next)
{
    Menu_Release(M_ENTRY_SCRIPT);
    Menu_Release(M_PORTRAIT_SCRIPT + m_Entry.character);
    Menu_Release(M_SHOT_SCRIPT + m_Entry.character * 3 + m_Entry.partner);
    Menu_Release(M_DIFFICULTY_SCRIPT + m_Entry.difficulty);
    if (!m_Entry.handoff) {
        M_CloseFrame();
    }
}

static RESULT M_BeginSave(const SCENE from)
{
    FAIL_IF(
        !g_Replay->active || g_Replay->mode != REPLAY_RECORD,
        "Replay save requires an active recording");
    FAIL_IF(
        !M_ValidChoices(
            g_Replay->character, g_Replay->partner, g_Replay->difficulty),
        "Invalid recorded choices");
    m_Entry.handoff = false;
    Menu_SetCount(MENU_CURSOR_PRIMARY, SAVED_REPLAY_NUMBERED_COUNT);
    Menu_SetClamp(MENU_CURSOR_PRIMARY, false);
    Menu_Select(MENU_CURSOR_PRIMARY, 0);
    SESSION session = *g_Session;
    session.run.stage = HIGH_SCORE_CLEARED_STAGE;
    session.run.initial_stage = HIGH_SCORE_CLEARED_STAGE;
    Session_Restore(&session);
    M_OpenFrame();
    Menu_Spawn(M_SAVE_SCRIPT);
    Saves_RequestReplayScan();
    Menu_SetPhase(M_SAVE_OPEN);
    return OK;
}

static void M_SaveReplay(void)
{
    char *name = nullptr;
    if (Result_Log(
            Cp932_Decode((const char *)m_Entry.name.name, M_NAME_BYTES, &name),
            LOG_LEVEL_WARNING)) {
        const REPLAY_SAVE_INFO info = {
            .name = name,
            .continued = false,
            .calendar = &m_Entry.calendar,
        };
        WRITER writer;
        Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
        const RESULT result = Replay_Save(&writer, &info);
        size_t size = 0;
        uint8_t *const data = Writer_TakeBuffer(&writer, &size);
        Result_Ignore(Writer_Close(&writer));
        if (Result_Log(result, LOG_LEVEL_WARNING)) {
            Result_Log(
                Saves_PutReplayFile(m_Entry.row, data, size, &m_Entry.calendar),
                LOG_LEVEL_WARNING);
        } else {
            Allocator_Free(&g_HeapAllocator, data, size);
        }
    }
    Mem_Free(name);
    Progress_SetLastName(&m_Entry.name);
    Progress_Save();
    Menu_SetPhase(M_SAVE_SLOTS);
}

static void M_EditSave(void)
{
    M_MoveName();
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        const int32_t key = M_Selected(MENU_CURSOR_REPLAY);
        if (key <= M_SPACE_CELL) {
            M_TypeName((uint8_t)m_NameKeys[key]);
        } else if (key == M_BACK_CELL) {
            if (m_Entry.cursor == 0) {
                return;
            }
            M_EraseName();
        } else {
            Sound_PlayEffect(44);
            M_SaveReplay();
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        if (m_Entry.cursor == 0) {
            Menu_SetPhase(M_SAVE_SLOTS);
            return;
        }
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        M_EraseName();
    }
}

static CHAIN_STATUS M_UpdateSave(void)
{
    if (g_Menu->ran) {
        return CHAIN_CONTINUE;
    }
    Title_UpdateTimers();
    switch ((M_SAVE_PHASE)g_Menu->phase) {
    case M_SAVE_INIT:
        break;
    case M_SAVE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS && Saves_AreReplaysReady()) {
            Menu_SetPhase(M_SAVE_SLOTS);
        }
        break;
    case M_SAVE_SLOTS: {
        const int32_t previous = M_Selected(MENU_CURSOR_PRIMARY);
        if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
            Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
        }
        if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
            Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
        }
        if (previous != M_Selected(MENU_CURSOR_PRIMARY)) {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_SAVE_LEAVE);
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            m_Entry.row = M_Selected(MENU_CURSOR_PRIMARY);
            M_InitName();
            m_Entry.calendar = m_CurrentCalendar;
            Replay_PrepareSave(m_CurrentTimestamp, 1);
            Sound_PlayEffect(SOUND_EFFECT_OK);
            Menu_SetPhase(M_SAVE_EDIT);
        }
        break;
    }
    case M_SAVE_EDIT:
        M_EditSave();
        break;
    case M_SAVE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            Menu_Release(M_SAVE_SCRIPT);
            M_CloseFrame();
            Menu_SetScreen(MENU_SCREEN_MAIN);
            Menu_Pop(MENU_CURSOR_PRIMARY);
            Replay_Discard();
            Sound_PrepareMusic(0, "bgm/th11_00.wav");
            Sound_PlayPreparedMusic(0);
            Progress_MarkBgmHeard(0);
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static void M_EndSave(const SCENE next)
{
    Menu_Release(M_SAVE_SCRIPT);
    M_CloseFrame();
    Replay_Discard();
}

static void M_DrawName(const VEC3 pos)
{
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddString(pos, (const char *)m_Entry.name.name);
    VEC3 cursor = pos;
    const int32_t column =
        m_Entry.cursor == M_NAME_BYTES ? M_NAME_BYTES - 1 : m_Entry.cursor;
    cursor.x += (float)(column * 9);
    Ascii_SetColor(COLOR_ARGB(255, 255, 255, 0));
    Ascii_AddString(cursor, "_");
    for (int32_t key = 0; key < M_GRID_CELLS; key++) {
        uint8_t glyph = (uint8_t)m_NameKeys[key];
        if (key >= M_SPACE_CELL) {
            glyph = 0x81;
            if (key != M_SPACE_CELL) {
                glyph = key == M_BACK_CELL ? 0x7f : 0x80;
            }
        }
        const char text[] = { (char)glyph, 0 };
        Ascii_SetColor(
            key == M_Selected(MENU_CURSOR_REPLAY) ? 0xffffff00 : 0xff808080);
        Ascii_AddString(
            (VEC3) {
                (float)(212 + key % M_GRID_COLUMNS * 18),
                (float)(360 + key / M_GRID_COLUMNS * 16),
                0,
            },
            text);
    }
}

static void M_DrawEntry(void)
{
    if (g_Menu->screen != MENU_SCREEN_NAME_ENTRY
        || g_Menu->phase != M_PHASE_BROWSE) {
        return;
    }
    const int32_t shot = m_Entry.character * 3 + m_Entry.partner;
    const HIGH_SCORE *const list =
        Progress_GetRecord(m_Entry.character, m_Entry.partner)
            ->high_scores[m_Entry.difficulty];
    Ascii_SetShadow(true);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    for (int32_t row = 0; row < M_ROWS; row++) {
        const HIGH_SCORE *const entry = &list[row];
        char name[HIGH_SCORE_NAME_BYTES + 1];
        memcpy(name, entry->name, HIGH_SCORE_NAME_BYTES);
        name[HIGH_SCORE_NAME_BYTES] = 0;
        if (m_Entry.row < 0) {
            const uint32_t shade = (uint32_t)(255 - row * 16);
            Ascii_SetColor(COLOR_ARGB(255, shade, shade, 255));
        } else {
            Ascii_SetColor(row == m_Entry.row ? COLOR_WHITE : 0xff404040);
        }
        const VEC3 pos = { 48, (float)(160 + row * 18), 0 };
        const M_DATE *const date = &m_Dates[shot][m_Entry.difficulty][row];
        if (entry->date != 0 && date->valid && date->value == entry->date) {
            const struct tm *const calendar = &date->calendar;
            const size_t stage =
                entry->stage < ARRAY_SIZE(m_StageNames) ? entry->stage : 0;
            Ascii_AddFormat(
                pos, "%2d  %s  %9ld%d  %.4d/%.2d/%.2d %.2d:%.2d  %s  %2.1f%%",
                row + 1, name, (long)entry->score, (int8_t)entry->continues,
                calendar->tm_year + 1900, calendar->tm_mon + 1,
                calendar->tm_mday, calendar->tm_hour, calendar->tm_min,
                m_StageNames[stage], (double)entry->slowdown);
        } else {
            Ascii_AddFormat(
                pos, "%2d  %s  %9ld%d  ----/--/-- --:--  Stage -  ---%%",
                row + 1, name, (long)entry->score, (int8_t)entry->continues);
        }
    }
    if (m_Entry.row >= 0) {
        M_DrawName((VEC3) { 84, (float)(160 + m_Entry.row * 18), 0 });
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    Ascii_SetShadow(false);
}

static void M_DrawReplayRow(
    const int32_t slot, const VEC3 pos, const char *const name,
    const REPLAY_CALENDAR *const date, const int32_t character,
    const int32_t partner, const int32_t difficulty, const int32_t stage,
    const float slowdown)
{
    if (date->valid) {
        Ascii_AddFormat(
            pos, "No.%.2d %s %.2d/%.2d/%.2d %.2d:%.2d %s %s %s %2.1f%%",
            slot + 1, name, date->year, date->month, date->day, date->hour,
            date->minute, m_ReplayCharacters[character * 3 + partner],
            m_ReplayDifficulties[difficulty], m_ReplayStages[stage],
            (double)slowdown);
    } else {
        Ascii_AddFormat(
            pos, "No.%.2d %s --/--/-- --:-- %s %s %s %2.1f%%", slot + 1, name,
            m_ReplayCharacters[character * 3 + partner],
            m_ReplayDifficulties[difficulty], m_ReplayStages[stage],
            (double)slowdown);
    }
}

static void M_DrawSave(void)
{
    if (g_Menu->screen != MENU_SCREEN_REPLAY_SAVE
        || (g_Menu->phase != M_SAVE_SLOTS && g_Menu->phase != M_SAVE_EDIT)) {
        return;
    }
    Ascii_SetShadow(g_Menu->phase == M_SAVE_SLOTS);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    if (g_Menu->phase == M_SAVE_SLOTS) {
        for (int32_t row = 0; row < SAVED_REPLAY_NUMBERED_COUNT; row++) {
            const VEC3 pos = { 58, (float)(80 + row * 15), 0 };
            Ascii_SetColor(
                row == M_Selected(MENU_CURSOR_PRIMARY) //
                    ? 0xffffff00
                    : 0xff808080);
            const SAVED_REPLAY *const entry = Saves_GetSlot(row);
            if (entry->valid) {
                const REPLAY_SUMMARY *const summary = &entry->summary;
                M_DrawReplayRow(
                    row, pos, entry->display_name, &entry->calendar,
                    summary->character, summary->partner, summary->difficulty,
                    summary->last_stage, summary->slowdown);
            } else {
                Ascii_AddFormat(
                    pos,
                    "No.%.2d -------- --/--/-- --:-- ------- ------- --- ---%%",
                    row + 1);
            }
        }
    } else {
        VEC3 pos = { 58, 240, 0 };
        if (g_Menu->timer.current < M_EDITOR_DRAW_CALCS) {
            pos.y = (float)(240.0
                            + (m_Entry.row * 15 + 80 - 240.0)
                                * (10.0 - g_Menu->timer.elapsed) / 10.0);
        }
        Ascii_SetColor(COLOR_WHITE);
        M_DrawReplayRow(
            m_Entry.row, pos, "        ", &m_Entry.calendar,
            g_Replay->character, g_Replay->partner, g_Replay->difficulty, 8,
            g_Replay->slowdown);
        if (g_Menu->timer.current >= M_EDITOR_DRAW_CALCS) {
            M_DrawName((VEC3) { 112, 240, 0 });
        }
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    Ascii_SetShadow(false);
}

static RESULT M_Begin(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    Title_UpdateTimers();
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_INIT:
        M_Open();
        break;
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(M_PHASE_BROWSE);
        }
        break;
    case M_PHASE_BROWSE:
        M_Browse();
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            Menu_Release(M_BACKDROP_SCRIPT);
            Menu_Release(M_FRAME_SCRIPT);
            Anm_Interrupt(m_Board.footer, M_END);
            m_Board.footer = 0;
            Menu_SetScreen(MENU_SCREEN_MAIN);
            Menu_Pop(MENU_CURSOR_PRIMARY);
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_SCORES
        || g_Menu->phase != M_PHASE_BROWSE) {
        return;
    }
    const int32_t shot = M_Selected(MENU_CURSOR_PRIMARY);
    const int32_t difficulty = M_Selected(MENU_CURSOR_SECONDARY);
    const SCORE_RECORD *const record = &g_Progress->records[shot];
    Ascii_SetShadow(true);
    if (M_Selected(MENU_CURSOR_TERTIARY) == 0) {
        for (int32_t row = 0; row < M_ROWS; row++) {
            const HIGH_SCORE *const entry =
                &record->high_scores[difficulty][row];
            char name[HIGH_SCORE_NAME_BYTES + 1];
            memcpy(name, entry->name, HIGH_SCORE_NAME_BYTES);
            name[HIGH_SCORE_NAME_BYTES] = 0;
            const uint32_t shade = (uint32_t)(0xff - row * 0x10);
            Ascii_SetColor(COLOR_ARGB(0xff, shade, shade, 0xff));
            const VEC3 pos = { 48, (float)(160 + row * 18), 0 };
            const M_DATE *const date = &m_Dates[shot][difficulty][row];
            if (entry->date != 0 && date->value == entry->date && date->valid) {
                const struct tm *const calendar = &date->calendar;
                const size_t stage =
                    entry->stage < ARRAY_SIZE(m_StageNames) ? entry->stage : 0;
                Ascii_AddFormat(
                    pos,
                    "%2d  %s  %9ld%d  %.4d/%.2d/%.2d %.2d:%.2d  %s  %2.1f%%",
                    row + 1, name, (long)entry->score, (int8_t)entry->continues,
                    calendar->tm_year + 1900, calendar->tm_mon + 1,
                    calendar->tm_mday, calendar->tm_hour, calendar->tm_min,
                    m_StageNames[stage], (double)entry->slowdown);
            } else {
                Ascii_AddFormat(
                    pos, "%2d  %s  %9ld%d  ----/--/-- --:--  Stage -  ---%%",
                    row + 1, name, (long)entry->score,
                    (int8_t)entry->continues);
            }
        }
    }
    Ascii_SetColor(COLOR_WHITE);
    const int32_t frames = record->play_frames;
    Ascii_AddFormat((VEC3) { 328, 378, 0 }, "    %5d", record->play_count);
    Ascii_AddFormat(
        (VEC3) { 328, 396, 0 }, "%3d:%.2d:%.2d", frames / 216000,
        frames / 3600 % 60, frames / 60 % 60);
    Ascii_AddFormat(
        (VEC3) { 328, 414, 0 }, "    %5d", record->clears[difficulty]);
    Ascii_SetShadow(false);
}

const SCENE_STRATEGY g_SceneScores = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_BeginEntry,
    .update = M_UpdateEntry,
    .draw = M_DrawEntry,
    .end = M_EndEntry,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

const SCENE_STRATEGY g_SceneReplaySave = {
    .begin = M_BeginSave,
    .update = M_UpdateSave,
    .draw = M_DrawSave,
    .end = M_EndSave,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

void Scores_Reset(void)
{
    memset(&m_Board, 0, sizeof(m_Board));
    memset(&m_Entry, 0, sizeof(m_Entry));
    memset(&m_CurrentDate, 0, sizeof(m_CurrentDate));
    memset(&m_CurrentCalendar, 0, sizeof(m_CurrentCalendar));
    m_CurrentTimestamp = 0;
    memset(m_Dates, 0, sizeof(m_Dates));
    m_SequencePosition = 0;
    m_SequenceFrames = 0;
}

void Scores_UpdateDates(void)
{
    m_CurrentTimestamp = Host_GetDate();
    Replay_GetCalendar(m_CurrentTimestamp, &m_CurrentCalendar);
    memset(&m_CurrentDate, 0, sizeof(m_CurrentDate));
    m_CurrentDate.value = m_CurrentTimestamp;
    const time_t timestamp = (time_t)m_CurrentTimestamp;
    if ((int64_t)timestamp == m_CurrentTimestamp) {
        const struct tm *const date = localtime(&timestamp);
        if (date != nullptr && date->tm_year <= INT32_MAX - 1900) {
            m_CurrentDate.calendar = *date;
            m_CurrentDate.valid = true;
        }
    }

    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        for (int32_t difficulty = 0; difficulty < SCORE_DIFFICULTY_COUNT;
             difficulty++) {
            for (int32_t row = 0; row < M_ROWS; row++) {
                M_DATE *const cached = &m_Dates[shot][difficulty][row];
                const int64_t value =
                    g_Progress->records[shot].high_scores[difficulty][row].date;
                if (cached->value == value) {
                    continue;
                }
                cached->value = value;
                cached->valid = false;
                const time_t date = (time_t)value;
                if (value == 0 || (int64_t)date != value) {
                    continue;
                }
                const struct tm *const calendar = localtime(&date);
                if (calendar != nullptr
                    && calendar->tm_year <= INT32_MAX - 1900) {
                    cached->calendar = *calendar;
                    cached->valid = true;
                }
            }
        }
    }
}
