#include "th10/scenes/scores.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/saves.h"
#include "th10/sound.h"
#include "th10/strings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <string.h>
#include <time.h>

#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 3
#define M_LAYER 15
#define M_TEXT_SLOT 0

// title.anm's scripts: the frame of the title's menus, the arrows beside
// the title menu, the screen's backdrop, the character and shot names, the
// difficulty names, the four arrows and the headings.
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
// ascii.anm's script under the frame, and text.anm's first spell card row.
#define M_ASCII_FRAME_SCRIPT 8
#define M_FIRST_LINE_SCRIPT 23

#define M_ARROW_PRESSED 2
#define M_ARROWS_RETURN 8
#define M_SE_CONFIRM 10
#define M_SE_CANCEL 11
#define M_SE_MOVE 12
#define M_SE_UNLOCK_ALL 44

// The shot whose Extra page reads the unlock sequence, the calcs that it
// waits for its next key, and the buttons that restart it.
#define M_UNLOCK_SHOT 2
#define M_UNLOCK_CALCS 300
#define M_UNLOCK_RESET_MASK 0x160b
#define M_OPEN_CALCS 6
#define M_LEAVE_CALCS 6
#define M_CARDS_PER_PAGE 10
#define M_CARD_NAME_WIDTH 42
#define M_COLOR_CAPTURED 0xffff80
#define M_COLOR_MET 0xefefef
#define M_COLOR_UNMET 0x808080
#define M_COLOR_BLANK 0xffffff

#define M_ROW_X 48.0f
#define M_ROW_Y 160.0f
#define M_ROW_HEIGHT 18.0f
#define M_STATS_X 328.0f
#define M_PLAYS_Y 378.0f
#define M_PLAY_TIME_Y 396.0f
#define M_CLEARS_Y 414.0f
#define M_ROW_SHADE_STEP 0x10
#define M_FRAMES_PER_HOUR 216000
#define M_FRAMES_PER_MINUTE 3600
#define M_FRAMES_PER_SECOND 60

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_OPEN = 1,
    M_PHASE_BROWSE = 2,
    M_PHASE_LEAVE = 3,
} M_PHASE;

// Holds a cursor that wraps around count entries.
typedef struct {
    int32_t selection;
    int32_t count;
} M_WRAP;

typedef struct {
    M_WRAP difficulty;
    // Page 0 holds the high scores, each other ten spell cards.
    M_WRAP page;
    ANM_ID ascii_frame;
    ANM_ID lines[M_CARDS_PER_PAGE];
} M_SCORES;

// title.anm's scripts that the screen shows while it is open, and hides
// when it closes, besides the shot and difficulty names.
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

static M_SCORES m_Scores;

// Counts the keys of m_UnlockKeys typed so far, and the calcs since the
// last one. They outlast the screen, as the original's do.
static int32_t m_UnlockTyped;
static int32_t m_UnlockCalcs;

// The keys that open every practice stage, typed on the spell record of
// Extra's third shot: IDONTDRINKBEERTOENDING, as keyboard codes.
static const uint16_t m_UnlockKeys[] = {
    0x0c, 0x07, 0x12, 0x11, 0x17, 0x07, 0x15, 0x0c, 0x11, 0x0e, 0x05,
    0x08, 0x08, 0x15, 0x17, 0x12, 0x08, 0x11, 0x07, 0x0c, 0x11, 0x0a,
};

static void M_Advance(M_WRAP *const cursor, const int32_t delta)
{
    cursor->selection += delta;
    if (cursor->selection < 0) {
        cursor->selection = cursor->count - 1;
    } else if (cursor->selection >= cursor->count) {
        cursor->selection = 0;
    }
}

// Clamps entry to the last of cursor's entries, as the original selects.
static void M_Select(M_WRAP *const cursor, const int32_t entry)
{
    cursor->selection = cursor->count != 0 && entry >= cursor->count
        ? cursor->count - 1
        : entry;
}

// Counts the summary page and the pages of ten spell cards of difficulty.
static int32_t M_CountPages(const int32_t difficulty)
{
    const int32_t cards = Saves_CountSpellCards(difficulty);
    return (cards + M_CARDS_PER_PAGE - 1) / M_CARDS_PER_PAGE + 1;
}

static void M_Open(void)
{
    Menu_SetCount(SCORE_SHOT_COUNT);
    Menu_Select(0);
    m_Scores.difficulty.count = DIFFICULTY_COUNT;
    M_Select(&m_Scores.difficulty, DIFFICULTY_NORMAL);
    m_Scores.page.count = M_CountPages(m_Scores.difficulty.selection);
    M_Select(&m_Scores.page, 0);
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Scores.ascii_frame = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_ASCII_FRAME_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_BACKDROP_SCRIPT);
    Menu_SetPhase(M_PHASE_OPEN);
    const int32_t shot = g_Menu->cursor.selection;
    Menu_Spawn(M_CHARACTER_SCRIPT + shot / SHOT_TYPE_COUNT);
    Menu_Spawn(M_SHOT_SCRIPT + shot);
    Menu_Spawn(M_DIFFICULTY_SCRIPT + m_Scores.difficulty.selection);
    for (size_t i = 0; i < sizeof(m_FixedScripts) / sizeof(*m_FixedScripts);
         i++) {
        Menu_Spawn(m_FixedScripts[i]);
    }
}

// Returns the name of card as a page lists it, padded with spaces to
// M_CARD_NAME_WIDTH CP932 bytes. Mem_Free releases it.
static char *M_CardName(const SPELL_CARD_HISTORY *const card)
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

static RESULT M_RenderCard(ANM_VM *const vm, const int32_t card)
{
    const int32_t shot = g_Menu->cursor.selection;
    const SCORE_RECORD *const record =
        Progress_GetRecord(shot / SHOT_TYPE_COUNT, shot % SHOT_TYPE_COUNT);
    const SPELL_CARD_HISTORY *const history = &record->spell_cards[card];
    const SPELL_CARD_HISTORY *const met =
        &g_Progress->records[SCORE_ALL_SHOTS].spell_cards[card];
    if (met->attempts == 0) {
        return Anm_RenderTextCentered(
            vm, M_COLOR_UNMET, g_Strings[STRING_RESULT_SPELL_UNKNOWN], card + 1,
            history->captures, history->attempts);
    }
    char *const name = M_CardName(met);
    const uint32_t color =
        history->captures != 0 ? M_COLOR_CAPTURED : M_COLOR_MET;
    const RESULT result = Anm_RenderTextCentered(
        vm, color, g_Strings[STRING_RESULT_SPELL], card + 1,
        name != nullptr ? name : "", history->captures, history->attempts);
    Mem_Free(name);
    return result;
}

// Draws the spell cards of the page and difficulty into the page's lines,
// the name of a card met on any shot, the captures and attempts of the
// shot picked, and blanks the lines past the last card.
static void M_ListCards(void)
{
    const int32_t difficulty = m_Scores.difficulty.selection;
    int32_t card = 0;
    const int32_t skip = (m_Scores.page.selection - 1) * M_CARDS_PER_PAGE;
    for (int32_t skipped = 0; skipped < skip; card++) {
        if (Saves_GetSpellCardDifficulty(card) == difficulty) {
            skipped++;
        }
    }
    for (int32_t line = 0; line < M_CARDS_PER_PAGE; line++) {
        while (card < SPELL_CARD_COUNT
               && Saves_GetSpellCardDifficulty(card) != difficulty) {
            card++;
        }
        ANM_VM *const vm = Anm_Find(m_Scores.lines[line]);
        if (vm == nullptr) {
            m_Scores.lines[line] = 0;
        }
        RESULT result = OK;
        if (card >= SPELL_CARD_COUNT) {
            if (vm != nullptr) {
                result = Anm_RenderTextCentered(vm, M_COLOR_BLANK, " ");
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
    const int32_t previous = m_Scores.difficulty.selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        M_Advance(&m_Scores.difficulty, -1);
        Menu_InterruptNow(M_DIFFICULTY_UP_SCRIPT, M_ARROW_PRESSED);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        M_Advance(&m_Scores.difficulty, 1);
        Menu_InterruptNow(M_DIFFICULTY_DOWN_SCRIPT, M_ARROW_PRESSED);
    }
    if (previous == m_Scores.difficulty.selection) {
        return;
    }
    Sound_PlayEffect(M_SE_MOVE);
    Menu_Release(M_DIFFICULTY_SCRIPT + previous);
    Menu_Spawn(M_DIFFICULTY_SCRIPT + m_Scores.difficulty.selection);
    if (m_Scores.page.selection > 0) {
        M_Select(&m_Scores.page, 1);
        M_ListCards();
    }
    m_Scores.page.count = M_CountPages(m_Scores.difficulty.selection);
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
    if (m_Scores.page.selection > 0) {
        M_ListCards();
    }
}

static void M_TurnPage(void)
{
    if (m_Scores.page.selection == 0) {
        for (int32_t line = 0; line < M_CARDS_PER_PAGE; line++) {
            m_Scores.lines[line] = Anm_Spawn(
                ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, M_FIRST_LINE_SCRIPT + line,
                M_LAYER);
        }
    }
    M_Advance(&m_Scores.page, 1);
    if (m_Scores.page.selection == 0) {
        for (int32_t line = 0; line < M_CARDS_PER_PAGE; line++) {
            Anm_Interrupt(m_Scores.lines[line], 1);
            m_Scores.lines[line] = 0;
        }
    } else {
        M_ListCards();
    }
    Sound_PlayEffect(M_SE_CONFIRM);
}

static void M_Leave(void)
{
    Menu_SetPhase(M_PHASE_LEAVE);
    Sound_PlayEffect(M_SE_CANCEL);
    const int32_t shot = g_Menu->cursor.selection;
    Menu_Release(M_DIFFICULTY_SCRIPT + m_Scores.difficulty.selection);
    Menu_Release(M_SHOT_SCRIPT + shot);
    Menu_Release(M_CHARACTER_SCRIPT + shot / SHOT_TYPE_COUNT);
    for (size_t i = 0; i < sizeof(m_FixedScripts) / sizeof(*m_FixedScripts);
         i++) {
        Menu_Release(m_FixedScripts[i]);
    }
    for (int32_t line = 0; line < M_CARDS_PER_PAGE; line++) {
        Anm_Interrupt(m_Scores.lines[line], 1);
    }
}

// Returns whether code is a key whose DirectInput scan code is below
// DIK_SPACE's, which the original's sequence watches.
static bool M_IsWatchedKey(const uint16_t code)
{
    return (code >= 0x04 && code <= 0x2b) || (code >= 0x2d && code <= 0x31)
        || (code >= 0x33 && code <= 0x38) || code == 0x55 || code == 0xe0
        || code == 0xe1 || code == 0xe2 || code == 0xe5;
}

// Follows the unlock sequence through the keys pressed this calc: the
// next key moves it on, any other watched key or a game button starts it
// over, and so do M_UNLOCK_CALCS calcs without its next key. The calc
// after its last key opens every stage.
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
    if (m_Scores.difficulty.selection == DIFFICULTY_EXTRA
        && g_Menu->cursor.selection == M_UNLOCK_SHOT) {
        M_TypeUnlock();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_Leave();
    }
}

// Returns to the title menu.
static void M_Close(void)
{
    Menu_Release(M_BACKDROP_SCRIPT);
    Menu_Interrupt(M_LEFT_SCRIPT, M_ARROWS_RETURN);
    Menu_Interrupt(M_RIGHT_SCRIPT, M_ARROWS_RETURN);
    Menu_Release(M_FRAME_SCRIPT);
    Anm_Interrupt(m_Scores.ascii_frame, 1);
    m_Scores.ascii_frame = 0;
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_Pop();
    Scene_Notify(SCENE_EVENT_DONE);
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Scores, 0, sizeof(m_Scores));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (g_Menu->screen != MENU_SCREEN_SPELL_RECORD) {
        return CHAIN_CONTINUE;
    }
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        M_Open();
        [[fallthrough]];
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
            M_Close();
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static const char *M_GetStageName(const int32_t stage)
{
    const int32_t last = STRING_STAGE_EXTRA_CLEAR - STRING_STAGE_TEST;
    const int32_t index = stage >= 0 && stage <= last ? stage : last;
    return g_Strings[STRING_STAGE_TEST + index];
}

static void M_DrawHighScores(const SCORE_RECORD *const record)
{
    const int32_t difficulty = m_Scores.difficulty.selection;
    VEC3 pos = { M_ROW_X, M_ROW_Y, 0.0f };
    for (int32_t row = 0; row < HIGH_SCORE_LIST_SIZE; row++) {
        const HIGH_SCORE *const entry = &record->high_scores[difficulty][row];
        const uint8_t shade = (uint8_t)(0xff - row * M_ROW_SHADE_STEP);
        Ascii_SetColor(COLOR_ARGB(0xff, shade, shade, 0xff));
        if (entry->date != 0) {
            const time_t date = entry->date;
            const struct tm *const local = localtime(&date);
            Ascii_AddFormat(
                pos, g_Strings[STRING_RESULT_ENTRY], row + 1, entry->name,
                (long)entry->score, entry->continues, local->tm_year + 1900,
                local->tm_mon + 1, local->tm_mday, local->tm_hour,
                local->tm_min, M_GetStageName(entry->stage),
                (double)entry->slowdown);
        } else {
            Ascii_AddFormat(
                pos, g_Strings[STRING_RESULT_ENTRY_EMPTY], row + 1, entry->name,
                (long)entry->score, entry->continues);
        }
        pos.y += M_ROW_HEIGHT;
    }
}

// Queues the high scores of the shot and difficulty on the first page, and
// the play counts on every page.
static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_SPELL_RECORD
        || g_Menu->phase != M_PHASE_BROWSE) {
        return;
    }
    const int32_t shot = g_Menu->cursor.selection;
    const SCORE_RECORD *const record =
        Progress_GetRecord(shot / SHOT_TYPE_COUNT, shot % SHOT_TYPE_COUNT);
    Ascii_SetShadow(true);
    if (m_Scores.page.selection == 0) {
        M_DrawHighScores(record);
    }
    Ascii_SetColor(COLOR_WHITE);
    const int32_t frames = record->play_frames;
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_PLAYS_Y, 0.0f }, g_Strings[STRING_STATS_COUNT],
        record->play_count);
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_PLAY_TIME_Y, 0.0f },
        g_Strings[STRING_STATS_PLAY_TIME], frames / M_FRAMES_PER_HOUR,
        frames / M_FRAMES_PER_MINUTE % 60, frames / M_FRAMES_PER_SECOND % 60);
    Ascii_AddFormat(
        (VEC3) { M_STATS_X, M_CLEARS_Y, 0.0f }, g_Strings[STRING_STATS_COUNT],
        record->clears[m_Scores.difficulty.selection]);
    Ascii_SetShadow(false);
}

const SCENE_STRATEGY g_SceneScores = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
