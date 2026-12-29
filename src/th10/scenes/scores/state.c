#include "th10/scenes/scores/state.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/engine_config.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/replay.h"
#include "th10/saves.h"
#include "th10/scenes/scores/draw.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/strings.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/writer.h"

#include <string.h>

#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 3
#define M_LAYER 15
#define M_TEXT_SLOT 0

#define M_FRAME_SCRIPT 94
#define M_LEFT_SCRIPT 0x5a
#define M_RIGHT_SCRIPT 0x5b
#define M_BACKDROP_SCRIPT 102
#define M_CHARACTER_SCRIPT 152
#define M_SHOT_SCRIPT 154
#define M_DIFFICULTY_SCRIPT 160
#define M_SHOT_LEFT_SCRIPT 168
#define M_SHOT_RIGHT_SCRIPT 169
#define M_DIFFICULTY_UP_SCRIPT 170
#define M_DIFFICULTY_DOWN_SCRIPT 171
#define M_ASCII_FRAME_SCRIPT 8
#define M_FIRST_LINE_SCRIPT 23

#define M_ARROW_PRESSED 2
#define M_ARROWS_RETURN 8
#define M_SE_CONFIRM 10
#define M_SE_CANCEL 11
#define M_SE_MOVE 12
#define M_SE_UNLOCK_ALL 44
#define M_SE_REPLAY_SAVED 44

#define M_UNLOCK_SHOT 2
#define M_UNLOCK_CALCS 300
#define M_UNLOCK_RESET_MASK 0x160b
#define M_OPEN_CALCS 6
#define M_LEAVE_CALCS 6
#define M_CARD_NAME_WIDTH 42
#define M_COLOR_CAPTURED 0xffff80
#define M_COLOR_MET 0xefefef
#define M_COLOR_UNMET 0x808080
#define M_COLOR_BLANK 0xffffff

#define M_ENTRY_CALC_PRIORITY 1
#define M_ENTRY_DRAW_PRIORITY 46
#define M_ENTRY_WAIT_CALCS 10
#define M_REPLAY_SAVE_SCRIPT 105
#define M_TITLE_OPEN_CALCS 7
#define M_TITLE_LEAVE_CALCS 6
#define M_TITLE_MUSIC "bgm/th10_02.wav"
#define M_NAME_ENTRY_SCRIPT 104
#define M_NAME_ENTRY_MUSIC "bgm/th10_17.wav"
#define M_NAME_ENTRY_BGM 17

static const int32_t m_FixedScripts[] = {
    M_SHOT_LEFT_SCRIPT,
    M_SHOT_RIGHT_SCRIPT,
    M_DIFFICULTY_UP_SCRIPT,
    M_DIFFICULTY_DOWN_SCRIPT,
    165,
    166,
    167,
    172,
};

const char g_ScoresNameGrid[SCORES_CELL_COUNT + 1] = //
    "ABCDEFGHIJKLM"
    "NOPQRSTUVWXYZ"
    "abcdefghijklm"
    "nopqrstuvwxyz"
    "0123456789+-="
    ".,!?@:;[]()_/"
    "{}|~^#$%&*   ";

static const uint8_t m_BlankName[HIGH_SCORE_NAME_BYTES] = "        ";

static SCORES_BOARD m_Board;

const SCORES_BOARD *const g_ScoresBoard = &m_Board;

static int32_t m_UnlockTyped;
static int32_t m_UnlockCalcs;

static const uint16_t m_UnlockKeys[] = {
    0x0c, 0x07, 0x12, 0x11, 0x17, 0x07, 0x15, 0x0c, 0x11, 0x0e, 0x05,
    0x08, 0x08, 0x15, 0x17, 0x12, 0x08, 0x11, 0x07, 0x0c, 0x11, 0x0a,
};

static void M_Advance(SCORES_WRAP *const cursor, const int32_t delta)
{
    cursor->selection += delta;
    if (cursor->selection < 0) {
        cursor->selection = cursor->count - 1;
    } else if (cursor->selection >= cursor->count) {
        cursor->selection = 0;
    }
}

static void M_Select(SCORES_WRAP *const cursor, const int32_t entry)
{
    cursor->selection = cursor->count != 0 && entry >= cursor->count
        ? cursor->count - 1
        : entry;
}

static int32_t M_CountPages(const int32_t difficulty)
{
    const int32_t cards = Saves_CountSpellCards(difficulty);
    return (cards + SCORES_CARDS_PER_PAGE - 1) / SCORES_CARDS_PER_PAGE + 1;
}

static void M_Open(void)
{
    Menu_SetCount(SCORE_SHOT_COUNT);
    Menu_Select(0);
    m_Board.difficulty.count = DIFFICULTY_COUNT;
    M_Select(&m_Board.difficulty, DIFFICULTY_NORMAL);
    m_Board.page.count = M_CountPages(m_Board.difficulty.selection);
    M_Select(&m_Board.page, 0);
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Board.ascii_frame = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_ASCII_FRAME_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_BACKDROP_SCRIPT);
    Menu_SetPhase(SCORES_PHASE_OPEN);
    const int32_t shot = g_Menu->cursor.selection;
    Menu_Spawn(M_CHARACTER_SCRIPT + shot / SHOT_TYPE_COUNT);
    Menu_Spawn(M_SHOT_SCRIPT + shot);
    Menu_Spawn(M_DIFFICULTY_SCRIPT + m_Board.difficulty.selection);
    for (size_t i = 0; i < sizeof(m_FixedScripts) / sizeof(*m_FixedScripts);
         i++) {
        Menu_Spawn(m_FixedScripts[i]);
    }
}

static char *M_HistoryName(const SPELL_CARD_HISTORY *const card)
{
    char bytes[SPELL_CARD_NAME_BYTES + M_CARD_NAME_WIDTH] = {};
    const void *const end = memchr(card->name, 0, sizeof(card->name));
    const size_t length = end != nullptr
        ? (size_t)((const uint8_t *)end - card->name)
        : sizeof(card->name);
    memcpy(bytes, card->name, length);
    size_t padded = length;
    while (padded < M_CARD_NAME_WIDTH) {
        bytes[padded++] = ' ';
    }
    char *name = nullptr;
    if (!Result_Ignore(Cp932_DecodeText(bytes, padded, &name))) {
        return nullptr;
    }
    return name;
}

static char *M_CardName(const int32_t card, const SPELL_CARD_HISTORY *const met)
{
    // Easier cards share card's script; the first named one wins.
    const int32_t lowest = MAX(card - Saves_GetSpellCardDifficulty(card), 0);
    const char *translated = nullptr;
    for (int32_t id = card; id >= lowest && translated == nullptr; id--) {
        translated = EngineConfig_GetSpellName(id, id, nullptr);
    }
    if (translated != nullptr) {
        const size_t length = strlen(translated);
        const size_t width = MAX(length, (size_t)M_CARD_NAME_WIDTH);
        return Str_Format("%s%*s", translated, (int)(width - length), "");
    }
    return M_HistoryName(met);
}

// Draws a card's row text centered in its line, or from the left when the
// engine config says so.
static RESULT M_RenderCardRow(
    ANM_VM *const vm, const uint32_t color, char *const text)
{
    const ANM_TEXT_ALIGN align = g_EngineConfig->scores_layout.spell_rows_left
        ? ANM_TEXT_LEFT
        : ANM_TEXT_CENTER;
    const RESULT result = Anm_RenderText(vm, align, color, text);
    Mem_Free(text);
    return result;
}

static RESULT M_RenderCard(ANM_VM *const vm, const int32_t card)
{
    const int32_t shot = g_Menu->cursor.selection;
    const SCORE_RECORD *const record =
        Progress_GetRecord(shot / SHOT_TYPE_COUNT, shot % SHOT_TYPE_COUNT);
    const SPELL_CARD_HISTORY *const history = &record->spell_cards[card];
    const SPELL_CARD_HISTORY *const met =
        &g_Progress->records[SCORE_ALL_SHOTS].spell_cards[card];
    if (met->attempts == 0) {
        char *const text = Str_Format(
            g_Strings[STRING_RESULT_SPELL_UNKNOWN], card + 1, history->captures,
            history->attempts);
        return M_RenderCardRow(vm, M_COLOR_UNMET, text);
    }
    char *const name = M_CardName(card, met);
    const uint32_t color =
        history->captures != 0 ? M_COLOR_CAPTURED : M_COLOR_MET;
    char *const text = Str_Format(
        g_Strings[STRING_RESULT_SPELL], card + 1, name != nullptr ? name : "",
        history->captures, history->attempts);
    Mem_Free(name);
    return M_RenderCardRow(vm, color, text);
}

static void M_ListCards(void)
{
    const int32_t difficulty = m_Board.difficulty.selection;
    int32_t card = 0;
    const int32_t skip = (m_Board.page.selection - 1) * SCORES_CARDS_PER_PAGE;
    for (int32_t skipped = 0; skipped < skip; card++) {
        if (Saves_GetSpellCardDifficulty(card) == difficulty) {
            skipped++;
        }
    }
    for (int32_t line = 0; line < SCORES_CARDS_PER_PAGE; line++) {
        while (card < SPELL_CARD_COUNT
               && Saves_GetSpellCardDifficulty(card) != difficulty) {
            card++;
        }
        ANM_VM *const vm = Anm_Find(m_Board.lines[line]);
        if (vm == nullptr) {
            m_Board.lines[line] = 0;
        }
        RESULT result = OK;
        if (card >= SPELL_CARD_COUNT) {
            if (vm != nullptr) {
                result =
                    Anm_RenderTextFmt(vm, ANM_TEXT_CENTER, M_COLOR_BLANK, " ");
            }
        } else {
            if (vm != nullptr) {
                result = M_RenderCard(vm, card);
            }
            card++;
        }
        Result_Log(result, LOG_LEVEL_WARNING);
    }
}

static void M_PickDifficulty(void)
{
    const int32_t previous = m_Board.difficulty.selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        M_Advance(&m_Board.difficulty, -1);
        Menu_InterruptNow(M_DIFFICULTY_UP_SCRIPT, M_ARROW_PRESSED);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        M_Advance(&m_Board.difficulty, 1);
        Menu_InterruptNow(M_DIFFICULTY_DOWN_SCRIPT, M_ARROW_PRESSED);
    }
    if (previous == m_Board.difficulty.selection) {
        return;
    }
    Sound_PlayEffect(M_SE_MOVE);
    Menu_Release(M_DIFFICULTY_SCRIPT + previous);
    Menu_Spawn(M_DIFFICULTY_SCRIPT + m_Board.difficulty.selection);
    if (m_Board.page.selection > 0) {
        M_Select(&m_Board.page, 1);
        M_ListCards();
    }
    m_Board.page.count = M_CountPages(m_Board.difficulty.selection);
}

static void M_PickShot(void)
{
    const int32_t previous = g_Menu->cursor.selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        Menu_MoveCursorBy(-1);
        Menu_InterruptNow(M_SHOT_LEFT_SCRIPT, M_ARROW_PRESSED);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        Menu_MoveCursorBy(1);
        Menu_InterruptNow(M_SHOT_RIGHT_SCRIPT, M_ARROW_PRESSED);
    }
    const int32_t shot = g_Menu->cursor.selection;
    if (previous == shot) {
        return;
    }
    Sound_PlayEffect(M_SE_MOVE);
    if (shot / SHOT_TYPE_COUNT != previous / SHOT_TYPE_COUNT) {
        Menu_Release(M_CHARACTER_SCRIPT + previous / SHOT_TYPE_COUNT);
        Menu_Spawn(M_CHARACTER_SCRIPT + shot / SHOT_TYPE_COUNT);
    }
    Menu_Release(M_SHOT_SCRIPT + previous);
    Menu_Spawn(M_SHOT_SCRIPT + shot);
    if (m_Board.page.selection > 0) {
        M_ListCards();
    }
}

static void M_TurnPage(void)
{
    if (m_Board.page.selection == 0) {
        for (int32_t line = 0; line < SCORES_CARDS_PER_PAGE; line++) {
            m_Board.lines[line] = Anm_Spawn(
                ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, M_FIRST_LINE_SCRIPT + line,
                M_LAYER);
        }
    }
    M_Advance(&m_Board.page, 1);
    if (m_Board.page.selection == 0) {
        for (int32_t line = 0; line < SCORES_CARDS_PER_PAGE; line++) {
            Anm_Interrupt(m_Board.lines[line], 1);
            m_Board.lines[line] = 0;
        }
    } else {
        M_ListCards();
    }
    Sound_PlayEffect(M_SE_CONFIRM);
}

static void M_Leave(void)
{
    Menu_SetPhase(SCORES_PHASE_LEAVE);
    Sound_PlayEffect(M_SE_CANCEL);
    const int32_t shot = g_Menu->cursor.selection;
    Menu_Release(M_DIFFICULTY_SCRIPT + m_Board.difficulty.selection);
    Menu_Release(M_SHOT_SCRIPT + shot);
    Menu_Release(M_CHARACTER_SCRIPT + shot / SHOT_TYPE_COUNT);
    for (size_t i = 0; i < sizeof(m_FixedScripts) / sizeof(*m_FixedScripts);
         i++) {
        Menu_Release(m_FixedScripts[i]);
    }
    for (int32_t line = 0; line < SCORES_CARDS_PER_PAGE; line++) {
        Anm_Interrupt(m_Board.lines[line], 1);
    }
}

static bool M_IsWatchedKey(const uint16_t code)
{
    return (code >= 0x04 && code <= 0x2b) || (code >= 0x2d && code <= 0x31)
        || (code >= 0x33 && code <= 0x38) || code == 0x55 || code == 0xe0
        || code == 0xe1 || code == 0xe2 || code == 0xe5;
}

static void M_TypeUnlock(void)
{
    if (Buttons_IsPressed(M_UNLOCK_RESET_MASK)) {
        m_UnlockTyped = 0;
        m_UnlockCalcs = 0;
    }
    const uint16_t code = Buttons_GetKeyPress();
    if (m_UnlockTyped >= (int32_t)ARRAY_SIZE(m_UnlockKeys)) {
        Progress_OpenAllPractice();
        Sound_PlayEffect(M_SE_UNLOCK_ALL);
        m_UnlockTyped = 0;
    } else if (code == m_UnlockKeys[m_UnlockTyped]) {
        m_UnlockTyped++;
        m_UnlockCalcs = 0;
    } else if (M_IsWatchedKey(code)) {
        m_UnlockTyped = 0;
    }
    m_UnlockCalcs++;
    if (m_UnlockCalcs > M_UNLOCK_CALCS) {
        m_UnlockTyped = 0;
        m_UnlockCalcs = 0;
    }
}

static void M_Browse(void)
{
    M_PickDifficulty();
    M_PickShot();
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_TurnPage();
    }
    if (m_Board.difficulty.selection == DIFFICULTY_EXTRA
        && g_Menu->cursor.selection == M_UNLOCK_SHOT) {
        M_TypeUnlock();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_Leave();
    }
}

static void M_Close(void)
{
    Menu_Release(M_BACKDROP_SCRIPT);
    Menu_Interrupt(M_LEFT_SCRIPT, M_ARROWS_RETURN);
    Menu_Interrupt(M_RIGHT_SCRIPT, M_ARROWS_RETURN);
    Menu_Release(M_FRAME_SCRIPT);
    Anm_Interrupt(m_Board.ascii_frame, 1);
    m_Board.ascii_frame = 0;
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_Pop();
    Scene_Notify(SCENE_EVENT_DONE);
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Board, 0, sizeof(m_Board));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (g_Menu->screen != MENU_SCREEN_SPELL_RECORD) {
        return CHAIN_CONTINUE;
    }
    switch ((SCORES_PHASE)g_Menu->phase) {
    case SCORES_PHASE_ENTER:
        M_Open();
        [[fallthrough]];
    case SCORES_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(SCORES_PHASE_BROWSE);
        }
        break;
    case SCORES_PHASE_BROWSE:
        M_Browse();
        break;
    case SCORES_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            M_Close();
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

const SCENE_STRATEGY g_SceneScores = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = Scores_Draw,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

static int32_t M_WrapCell(const int32_t cell)
{
    return (cell % SCORES_CELL_COUNT + SCORES_CELL_COUNT) % SCORES_CELL_COUNT;
}

static int32_t M_MoveCell(const int32_t cell)
{
    int32_t moved = cell;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        moved = M_WrapCell(moved - SCORES_GRID_COLUMNS);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        moved = M_WrapCell(moved + SCORES_GRID_COLUMNS);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        const int32_t delta =
            moved % SCORES_GRID_COLUMNS != 0 ? -1 : SCORES_GRID_COLUMNS - 1;
        moved = M_WrapCell(moved + delta);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        const int32_t delta =
            moved % SCORES_GRID_COLUMNS != SCORES_GRID_COLUMNS - 1
            ? 1
            : 1 - SCORES_GRID_COLUMNS;
        moved = M_WrapCell(moved + delta);
    }
    return moved;
}

static void M_TypeName(const uint8_t character)
{
    SCORES_BOARD *const board = &m_Board;
    if (board->length >= SCORES_NAME_LENGTH) {
        board->name[SCORES_NAME_LENGTH - 1] = character;
        return;
    }
    board->name[board->length] = character;
    board->length++;
    if (board->length >= SCORES_NAME_LENGTH) {
        board->cell = SCORES_END_CELL;
    }
}

static void M_EraseName(void)
{
    m_Board.length--;
    m_Board.name[m_Board.length] = ' ';
}

static bool M_UpdateName(void)
{
    SCORES_BOARD *const board = &m_Board;
    const int32_t cell = M_MoveCell(board->cell);
    if (cell != board->cell) {
        board->cell = cell;
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (board->cell == SCORES_END_CELL) {
            Sound_PlayEffect(SOUND_EFFECT_OK);
            return true;
        }
        if (board->cell == SCORES_BACK_CELL) {
            if (board->length == 0) {
                return false;
            }
            M_EraseName();
        } else {
            M_TypeName((uint8_t)g_ScoresNameGrid[board->cell]);
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel) && board->length != 0) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        M_EraseName();
    }
    return false;
}

static void M_BeginName(void)
{
    SCORES_BOARD *const board = &m_Board;
    memcpy(board->name, board->last_name.name, sizeof(board->name));
    board->name[SCORES_NAME_LENGTH] = '\0';
    if (memcmp(board->name, m_BlankName, SCORES_NAME_LENGTH) != 0) {
        board->cell = SCORES_END_CELL;
    }
    board->length = SCORES_NAME_LENGTH;
    while (board->length > 0 && board->name[board->length - 1] == ' ') {
        board->length--;
    }
}

static int32_t M_FindEntry(const HIGH_SCORE *const list)
{
    if (g_Session->run.practice) {
        return -1;
    }
    int32_t entry = 0;
    while (entry < HIGH_SCORE_LIST_SIZE
           && list[entry].score > g_Session->score.value) {
        entry++;
    }
    return entry < HIGH_SCORE_LIST_SIZE ? entry : -1;
}

static int32_t M_EnterScore(HIGH_SCORE *const list, const bool cleared)
{
    const int32_t entry = M_FindEntry(list);
    if (entry < 0) {
        return -1;
    }
    memmove(
        &list[entry + 1], &list[entry],
        sizeof(list[0]) * (size_t)(HIGH_SCORE_LIST_SIZE - 1 - entry));
    HIGH_SCORE *const score = &list[entry];
    score->score = g_Session->score.value;
    score->continues = (uint8_t)g_Session->player.continues;
    score->stage =
        (uint8_t)(cleared ? HIGH_SCORE_CLEARED_STAGE : g_Session->run.stage);
    score->date = (uint32_t)Host_GetDate();
    score->slowdown = 0.0f;
    memcpy(score->name, m_BlankName, sizeof(score->name));
    return entry;
}

static void M_OpenNameEntry(void)
{
    Sound_PlayMusic(M_NAME_ENTRY_MUSIC);
    Progress_MarkBgmHeard(M_NAME_ENTRY_BGM);
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Board.ascii_frame = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_ASCII_FRAME_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_NAME_ENTRY_SCRIPT);
    Menu_SetPhase(SCORES_NAME_WAIT);
    const int32_t character = g_Session->run.character;
    Menu_Spawn(M_CHARACTER_SCRIPT + character);
    Menu_Spawn(
        M_SHOT_SCRIPT + character * SHOT_TYPE_COUNT + g_Session->run.shot_type);
    Menu_Spawn(M_DIFFICULTY_SCRIPT + g_Session->run.difficulty);
}

bool Scores_ReachesEntry(void)
{
    const int32_t shot =
        g_Session->run.character * SHOT_TYPE_COUNT + g_Session->run.shot_type;
    const SCORE_RECORD *const record = &g_Progress->records[shot];
    return M_FindEntry(record->high_scores[g_Session->run.difficulty]) >= 0;
}

static RESULT M_BeginEntry(const SCENE from)
{
    SCORES_BOARD *const board = &m_Board;
    memset(board, 0, sizeof(*board));
    for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
        const SCORE_RECORD *const record = &g_Progress->records[shot];
        for (int32_t difficulty = 0; difficulty < DIFFICULTY_COUNT;
             difficulty++) {
            HIGH_SCORE *const list = board->lists[difficulty][shot].entries;
            memcpy(
                list, record->high_scores[difficulty],
                sizeof(record->high_scores[difficulty]));
        }
    }
    memcpy(
        board->last_name.name, g_Progress->settings.last_name,
        sizeof(board->last_name.name));
    const int32_t shot =
        g_Session->run.character * SHOT_TYPE_COUNT + g_Session->run.shot_type;
    board->run_list = board->lists[g_Session->run.difficulty][shot].entries;
    board->over_title = !Scene_IsOpen(SCENE_GAME_OVER);
    if (g_Session->run.practice) {
        Progress_KeepPracticeScore();
    }
    board->entry = M_EnterScore(board->run_list, board->over_title);
    M_BeginName();
    if (board->over_title) {
        M_OpenNameEntry();
    }
    return OK;
}

static void M_KeepName(void)
{
    SCORES_BOARD *const board = &m_Board;
    HIGH_SCORE *const score = &board->run_list[board->entry];
    memcpy(score->name, board->name, sizeof(score->name));
    memcpy(board->last_name.name, board->name, sizeof(board->last_name.name));
}

static void M_CloseNameEntry(void)
{
    const int32_t character = g_Session->run.character;
    Menu_Release(M_NAME_ENTRY_SCRIPT);
    Menu_Release(M_CHARACTER_SCRIPT + character);
    Menu_Release(
        M_SHOT_SCRIPT + character * SHOT_TYPE_COUNT + g_Session->run.shot_type);
    Menu_Release(M_DIFFICULTY_SCRIPT + g_Session->run.difficulty);
    Menu_SetScreen(MENU_SCREEN_REPLAY_SAVE);
    Menu_Pop();
    Scene_Notify(SCENE_EVENT_DONE);
}

static void M_UpdateNameEntry(void)
{
    SCORES_BOARD *const board = &m_Board;
    switch ((SCORES_NAME_PHASE)g_Menu->phase) {
    case SCORES_NAME_OPEN:
        break;
    case SCORES_NAME_WAIT:
        if (g_Menu->timer.current >= M_TITLE_OPEN_CALCS) {
            Menu_SetPhase(SCORES_NAME_EDIT);
        }
        break;
    case SCORES_NAME_EDIT:
        if (board->entry >= 0) {
            if (M_UpdateName()) {
                M_KeepName();
                Menu_SetPhase(SCORES_NAME_LEAVE);
            }
        } else if (Buttons_IsPressed(BUTTONS_MASK_ok | BUTTONS_MASK_cancel)) {
            Sound_PlayEffect(SOUND_EFFECT_OK);
            Menu_SetPhase(SCORES_NAME_LEAVE);
        }
        break;
    case SCORES_NAME_LEAVE:
        if (g_Menu->timer.current >= M_TITLE_LEAVE_CALCS) {
            M_CloseNameEntry();
            return;
        }
        break;
    }
    Menu_EndScreen();
}

static void M_CloseEntry(void)
{
    Scene_Notify(SCENE_EVENT_RESUME_GAME);
}

static CHAIN_STATUS M_UpdateEntry(void)
{
    SCORES_BOARD *const board = &m_Board;
    if (board->over_title) {
        M_UpdateNameEntry();
        return CHAIN_CONTINUE;
    }
    if (board->entry < 0) {
        M_CloseEntry();
        return CHAIN_CONTINUE;
    }
    if (board->frames < M_ENTRY_WAIT_CALCS) {
        board->frames++;
        return CHAIN_CONTINUE;
    }
    if (M_UpdateName()) {
        M_KeepName();
        M_CloseEntry();
    }
    return CHAIN_CONTINUE;
}

static void M_EndEntry(const SCENE to)
{
    Progress_SaveHighScoreLists(m_Board.lists, &m_Board.last_name);
}

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_BeginEntry,
    .update = M_UpdateEntry,
    .draw = Scores_DrawEntry,
    .end = M_EndEntry,
    .calc_priority = M_ENTRY_CALC_PRIORITY,
    .draw_priority = M_ENTRY_DRAW_PRIORITY,
};

static const SCORES_SAVE_PHASE m_SavePhases[] = {
    [SCORES_SAVE_SLOTS] = SCORES_SAVE_PHASE_SLOTS,
    [SCORES_SAVE_NAME] = SCORES_SAVE_PHASE_NAME,
    [SCORES_SAVE_LEAVE] = SCORES_SAVE_PHASE_LEAVE,
};

static void M_ShowSavePhase(void)
{
    if (m_Board.over_title) {
        Menu_SetPhase(m_SavePhases[m_Board.save_step]);
    }
}

static void M_SetSaveStep(const SCORES_SAVE_STEP step, const int32_t wait)
{
    m_Board.save_step = step;
    m_Board.frames = 0;
    m_Board.wait = wait;
    M_ShowSavePhase();
}

static RESULT M_BeginReplaySave(const SCENE from)
{
    SCORES_BOARD *const board = &m_Board;
    const ANM_ID ascii_frame = board->ascii_frame;
    memset(board, 0, sizeof(*board));
    memcpy(
        board->last_name.name, g_Progress->settings.last_name,
        sizeof(board->last_name.name));
    board->slot.count = SAVED_REPLAY_SLOT_COUNT;
    board->over_title = !Scene_IsOpen(SCENE_GAME_OVER);
    if (board->over_title) {
        board->ascii_frame = ascii_frame;
        if (!Menu_IsShown(M_FRAME_SCRIPT)) {
            Menu_Spawn(M_FRAME_SCRIPT);
        }
        Menu_Spawn(M_REPLAY_SAVE_SCRIPT);
    }
    const int32_t wait =
        board->over_title ? M_TITLE_OPEN_CALCS : M_ENTRY_WAIT_CALCS;
    M_SetSaveStep(SCORES_SAVE_SLOTS, wait);
    if (board->over_title) {
        Menu_SetPhase(SCORES_SAVE_PHASE_WAIT);
    }
    Saves_RequestReplayScan();
    return OK;
}

static void M_OpenSlots(void)
{
    const int32_t wait = m_Board.over_title ? 0 : M_ENTRY_WAIT_CALCS;
    M_SetSaveStep(SCORES_SAVE_SLOTS, wait);
}

static void M_CloseOverTitle(void)
{
    Menu_Release(M_REPLAY_SAVE_SCRIPT);
    Menu_Interrupt(M_LEFT_SCRIPT, M_ARROWS_RETURN);
    Menu_Interrupt(M_RIGHT_SCRIPT, M_ARROWS_RETURN);
    Menu_Release(M_FRAME_SCRIPT);
    Anm_Interrupt(m_Board.ascii_frame, 1);
    m_Board.ascii_frame = 0;
    Replay_Discard();
    Sound_PlayMusic(M_TITLE_MUSIC);
    Progress_MarkBgmHeard(0);
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_Pop();
    Scene_Notify(SCENE_EVENT_DONE);
}

static void M_SaveReplay(void)
{
    const SCORES_BOARD *const board = &m_Board;
    char *name = nullptr;
    if (!Result_Log(
            Cp932_Decode((const char *)board->name, SCORES_NAME_LENGTH, &name),
            LOG_LEVEL_WARNING)) {
        name = Str_Dup("");
    }
    const REPLAY_SAVE_INFO info = {
        .name = name,
        .date = board->date,
        .cleared = board->over_title,
    };
    char *const path = Saves_GetSlotPath(board->slot.selection);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, path);
    const bool saved =
        Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_WARNING);
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    if (saved && size != 0) {
        Saves_PutReplayFile(path, data, size);
    } else if (data != nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    Mem_Free(path);
    Mem_Free(name);
}

static void M_LeaveSlots(void)
{
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    if (m_Board.over_title) {
        M_SetSaveStep(SCORES_SAVE_LEAVE, M_TITLE_LEAVE_CALCS);
    } else {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static void M_UpdateSlots(void)
{
    SCORES_BOARD *const board = &m_Board;
    const int32_t previous = board->slot.selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        M_Advance(&board->slot, -1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        M_Advance(&board->slot, 1);
    }
    if (board->slot.selection != previous) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    const bool cancel = Buttons_IsPressed(BUTTONS_MASK_cancel);
    if (cancel && board->over_title) {
        M_LeaveSlots();
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        board->cell = 0;
        board->date = (uint32_t)Host_GetDate();
        M_BeginName();
        const int32_t wait = board->over_title ? 0 : M_ENTRY_WAIT_CALCS;
        M_SetSaveStep(SCORES_SAVE_NAME, wait);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        return;
    }
    if (cancel) {
        M_LeaveSlots();
    }
}

static void M_UpdateReplayName(void)
{
    SCORES_BOARD *const board = &m_Board;
    const int32_t cell = M_MoveCell(board->cell);
    if (cell != board->cell) {
        board->cell = cell;
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (board->cell == SCORES_END_CELL) {
            Sound_PlayEffect(M_SE_REPLAY_SAVED);
            M_SaveReplay();
            memcpy(
                board->last_name.name, board->name,
                sizeof(board->last_name.name));
            Progress_SetLastName(&board->last_name);
            if (board->over_title) {
                Sound_PlayEffect(SOUND_EFFECT_OK);
            }
            M_OpenSlots();
            return;
        }
        if (board->cell == SCORES_BACK_CELL) {
            if (board->length == 0) {
                return;
            }
            M_EraseName();
            if (!board->over_title) {
                Sound_PlayEffect(SOUND_EFFECT_CANCEL);
                return;
            }
        } else {
            M_TypeName((uint8_t)g_ScoresNameGrid[board->cell]);
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        return;
    }
    if (board->length != 0) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        M_EraseName();
        return;
    }
    if (!board->over_title) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    M_OpenSlots();
}

static CHAIN_STATUS M_UpdateReplaySave(void)
{
    SCORES_BOARD *const board = &m_Board;
    const bool waiting = board->frames < board->wait;
    if (board->frames < M_ENTRY_WAIT_CALCS) {
        board->frames++;
    }
    if (waiting) {
        if (board->frames == board->wait
            && g_Menu->phase == SCORES_SAVE_PHASE_WAIT) {
            M_ShowSavePhase();
        }
        return CHAIN_CONTINUE;
    }
    switch (board->save_step) {
    case SCORES_SAVE_SLOTS:
        M_UpdateSlots();
        break;
    case SCORES_SAVE_NAME:
        M_UpdateReplayName();
        break;
    case SCORES_SAVE_LEAVE:
        M_CloseOverTitle();
        break;
    }
    return CHAIN_CONTINUE;
}

const SCENE_STRATEGY g_SceneReplaySave = {
    .begin = M_BeginReplaySave,
    .update = M_UpdateReplaySave,
    .draw = Scores_DrawReplaySave,
    .calc_priority = M_ENTRY_CALC_PRIORITY,
    .draw_priority = M_ENTRY_DRAW_PRIORITY,
};
