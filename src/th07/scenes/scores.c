#include "th07/scenes/scores.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/note.h"
#include "stg/translation.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 14
#define M_DRAW_PRIORITY 13
#define M_ANM_SLOT 0x2a
#define M_SPRITE_COUNT 0x29
#define M_TEXT_SPRITE_COUNT 0xf
#define M_FIRST_SCRIPT 0x900
#define M_FIRST_TEXT_SPRITE 0x715
#define M_DIVIDER_SPRITE 0x910
#define M_MENU_ITEM_COUNT 9
#define M_PHANTASM_ITEM 5
#define M_QUIT_ITEM 8
#define M_CHOICE_SPRITE 0x13
#define M_BOARD_SPRITE 0x10
#define M_SLOT_FRAME_SPRITE 0x12
#define M_SLOT_HEADER_SPRITE 0x18
#define M_SLOT_SPRITE 0x19
#define M_PANEL_SPRITE 0x28
#define M_STATS_TEXT_COUNT 0xe
#define M_ALPHABET_SIZE 0x60
#define M_ALPHABET_SPACE 0x5e
#define M_ALPHABET_END 0x5f
#define M_NAME_LENGTH 8
#define M_CLEAR_STAGE 99
#define M_SPELL_PAGE_SIZE 10
#define M_SPELL_PAGE_COUNT 15
#define M_SPELL_SHOT_COUNT 7

#define M_CLOSE_STATS (BUTTONS_MASK_ok | BUTTONS_MASK_cancel)

typedef enum {
    M_STATE_OPEN_MENU = 0,
    M_STATE_MENU = 1,
    M_STATE_LEAVE = 2,
    M_STATE_SCORES_EASY = 3,
    M_STATE_SCORES_NORMAL = 4,
    M_STATE_SCORES_HARD = 5,
    M_STATE_SCORES_LUNATIC = 6,
    M_STATE_SCORES_EXTRA = 7,
    M_STATE_SCORES_PHANTASM = 8,
    M_STATE_SPELL_CARDS = 9,
    M_STATE_NAME_ENTRY = 10,
    M_STATE_REPLAY_PROMPT = 11,
    M_STATE_REPLAY_REFUSED = 12,
    M_STATE_REPLAY_SLOTS = 13,
    M_STATE_REPLAY_NAME = 14,
    M_STATE_REPLAY_OVERWRITE = 15,
    M_STATE_STATISTICS = 16,
    M_STATE_STATISTICS_LEAVE = 17,
    M_STATE_PRACTICE = 18,
    M_STATE_PLAY_STATS_OPEN = 20,
    M_STATE_PLAY_STATS = 21,
    M_STATE_PLAY_STATS_CLOSE = 22,
} M_STATE;

typedef struct {
    bool score_loaded;
    int32_t frame;
    M_STATE state;
    M_STATE list_state;
    int32_t cursor;
    int32_t saved_cursor;
    int32_t saved_spell_page;
    int32_t replay_slot;
    int32_t char_index;
    // Moves with up and down over the spell cards: the shot whose histories
    // they show, SCORE_ALL_SHOTS for every shot.
    int32_t spell_shot;
    int32_t shown_spell_shot;
    bool spell_rows_sliding;
    // Holds the shot whose name text_sprites[0] shows, or -1 to render it.
    int32_t shot;
    // Holds the spell card page that text_sprites show, or -1 to render it.
    int32_t spell_page;
    int32_t difficulty; // the menu item whose list is shown
    int32_t unlock_progress;
    bool name_entry_at_end; // score.dat holds a last name
    uint8_t name[12];
    int32_t captured_counts[M_SPELL_SHOT_COUNT];
    uint8_t shown_run_seconds;
    ANM_VM sprites[M_SPRITE_COUNT];
    ANM_VM text_sprites[M_TEXT_SPRITE_COUNT];
    ANM_VM divider;
    HIGH_SCORE_LIST scores[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
    // Points at the entry being named in its list, or at entry when it
    // ranks below the tenth.
    HIGH_SCORE *named;
    HIGH_SCORE entry;
    LAST_NAME last_name;
    SAVED_REPLAY slots[SAVED_REPLAY_SLOT_COUNT];
    char replay_date[6];
    uint32_t replay_score;
} M_BOARD;

// Runs one page of the board, for each state that the page spans.
typedef struct {
    // Runs the calc of the state. CHAIN_REMOVE leaves the board before the
    // sprites step.
    CHAIN_STATUS (*update)(M_BOARD *board);
} M_PAGE_STRATEGY;

// Holds the glyphs of the name entry grid, 16 to a row. The last two cells
// stand for a space and for the end of the name.
static const char m_NameAlphabet[M_ALPHABET_SIZE + 1] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ.,:;_@abcdefghijklmnopqrstuvwxyz+-/*=%"
    "0123456789#!?'\"$(){}[]<>&\\|~^ --";

// Names the shots by shot index, then every shot.
static const STRING m_ShotNames[M_SPELL_SHOT_COUNT] = {
    STRING_SHOT_NAME_REIMU_A,  STRING_SHOT_NAME_REIMU_B,
    STRING_SHOT_NAME_MARISA_A, STRING_SHOT_NAME_MARISA_B,
    STRING_SHOT_NAME_SAKUYA_A, STRING_SHOT_NAME_SAKUYA_B,
    STRING_SHOT_NAME_TOTAL,
};

static const STRING m_ShotTypeNames[SCORE_SHOT_COUNT] = {
    STRING_SHOT_TYPE_REIMU_A,  STRING_SHOT_TYPE_REIMU_B,
    STRING_SHOT_TYPE_MARISA_A, STRING_SHOT_TYPE_MARISA_B,
    STRING_SHOT_TYPE_SAKUYA_A, STRING_SHOT_TYPE_SAKUYA_B,
};

static const STRING m_DifficultyNames[SCORE_DIFFICULTY_COUNT] = {
    STRING_RESULT_DIFFICULTY_EASY,  STRING_RESULT_DIFFICULTY_NORMAL,
    STRING_RESULT_DIFFICULTY_HARD,  STRING_RESULT_DIFFICULTY_LUNATIC,
    STRING_RESULT_DIFFICULTY_EXTRA, STRING_RESULT_DIFFICULTY_PHANTASM,
};

static const STRING m_StatLabels[4] = {
    STRING_STATS_CLEAR_COUNT_LABEL,
    STRING_STATS_CONTINUE_LABEL,
    STRING_STATS_PRACTICE_LABEL,
    STRING_STATS_RETRIES_LABEL,
};

// Formats the rows of m_StatLabels with the Phantasm column. Untranslated, as
// resultscreen.cpp never exposes this seventh column through a translatable
// format string of its own.
static const char *const m_StatRowFormats[4] = {
    "クリア回数  　　 %6d %6d %6d %6d %6d %6d %6d",
    "コンティニュー   %6d %6d %6d %6d %6d %6d %6d",
    "プラクティス　   %6d %6d %6d %6d %6d %6d %6d",
    "リトライ回数  　 %6d %6d %6d %6d %6d %6d %6d",
};

static M_BOARD m_Board;

static void M_Interrupt(M_BOARD *const board, const int16_t interrupt)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        board->sprites[i].pending_interrupt = interrupt;
    }
}

static bool M_RecordsNoScore(void)
{
    return g_Session->run.score_disabled || g_Session->run.in_replay;
}

static float M_Slowdown(void)
{
    const SAVES_CLOCK *const clock = Saves_GetClock();
    float rate =
        (clock->achieved_frames / clock->expected_frames - 0.5f) * 2.0f;
    if (rate < 0.0f) {
        rate = 0.0f;
    } else if (rate >= 1.0f) {
        rate = 1.0f;
    }
    return (1.0f - rate) * 100.0f;
}

// Copies the NUL-terminated name at source, as the original's strcpy
// does, cut to fit size bytes.
static void M_CopyName(
    uint8_t *const dest, const size_t size, const uint8_t *const source,
    const size_t source_size)
{
    size_t length = 0;
    while (length < source_size && length < size - 1 && source[length] != 0) {
        length++;
    }
    memcpy(dest, source, length);
    dest[length] = 0;
}

// Returns -1 for up and 1 for down when the value moved, else 0.
static int32_t M_MoveVertical(int32_t *const value, const int32_t count)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        (*value)--;
        if (*value < 0) {
            *value += count;
        }
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        return -1;
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        (*value)++;
        if (*value >= count) {
            *value -= count;
        }
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        return 1;
    }
    return 0;
}

static bool M_MoveCursorHorizontal(M_BOARD *const board, const int32_t count)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        board->cursor--;
        if (board->cursor < 0) {
            board->cursor += count;
        }
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        return true;
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        board->cursor++;
        if (board->cursor >= count) {
            board->cursor -= count;
        }
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        return true;
    }
    return false;
}

// Moves the name entry cursor over the grid, skipping the empty cells.
static void M_MoveCharIndex(M_BOARD *const board)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        do {
            board->char_index -= 16;
            if (board->char_index < 0) {
                board->char_index += M_ALPHABET_SIZE;
            }
        } while (m_NameAlphabet[board->char_index] == ' ');
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        do {
            board->char_index += 16;
            if (board->char_index >= M_ALPHABET_SIZE) {
                board->char_index -= M_ALPHABET_SIZE;
            }
        } while (m_NameAlphabet[board->char_index] == ' ');
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        do {
            board->char_index--;
            if (board->char_index % 16 == 15) {
                board->char_index += 16;
            }
            if (board->char_index < 0) {
                board->char_index = 15;
            }
        } while (m_NameAlphabet[board->char_index] == ' ');
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        do {
            board->char_index++;
            if (board->char_index % 16 == 0) {
                board->char_index -= 16;
            }
        } while (m_NameAlphabet[board->char_index] == ' ');
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
}

// Returns the position that the next byte of a name goes to. A cursor
// at the end of the name replaces the last byte.
static int32_t M_NamePosition(const M_BOARD *const board)
{
    return board->cursor >= M_NAME_LENGTH ? M_NAME_LENGTH - 1 : board->cursor;
}

// Writes the chosen byte at the cursor. Returns false for the end
// mark, which writes nothing.
static bool M_TypeByte(M_BOARD *const board, uint8_t *const name)
{
    const int32_t position = M_NamePosition(board);
    if (board->char_index < M_ALPHABET_SPACE) {
        name[position] = (uint8_t)m_NameAlphabet[board->char_index];
    } else if (board->char_index == M_ALPHABET_SPACE) {
        name[position] = ' ';
    } else {
        return false;
    }
    return true;
}

static void M_AdvanceNameCursor(M_BOARD *const board)
{
    if (board->cursor < M_NAME_LENGTH) {
        board->cursor++;
        if (board->cursor == M_NAME_LENGTH) {
            board->char_index = M_ALPHABET_END;
        }
    }
    Sound_PlayEffect(SOUND_EFFECT_OK);
}

// Moves the cursor back and blanks both the byte there and the one
// where the cursor was.
static void M_EraseNameByte(M_BOARD *const board, uint8_t *const name)
{
    const int32_t position = M_NamePosition(board);
    if (board->cursor > 0) {
        board->cursor--;
        name[position] = ' ';
        name[board->cursor] = ' ';
    }
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
}

static void M_RenderShotName(M_BOARD *const board)
{
    ANM_VM *const vm = &board->text_sprites[0];
    Result_Log(
        Anm_RenderTextCentered(
            vm, 0xffffff, 0, "%s", g_Strings[m_ShotNames[board->shot]]),
        LOG_LEVEL_WARNING);
    Anm_SetAlpha(vm, 0xff);
}

static void M_EndNameEntry(M_BOARD *const board)
{
    board->state = M_STATE_STATISTICS;
    board->frame = 0;
    M_Interrupt(board, 2);
    M_CopyName(
        board->name, sizeof(board->name), board->named->name,
        sizeof(board->named->name));
    M_CopyName(
        board->last_name.name, sizeof(board->last_name.name), board->name,
        sizeof(board->name));
}

static void M_StartNameEntry(M_BOARD *const board)
{
    board->shot = g_Session->run.shot_index;
    board->difficulty = g_Session->run.difficulty;
    M_Interrupt(board, (int16_t)(board->difficulty + 3));
    M_RenderShotName(board);
    HIGH_SCORE *const entry = &board->entry;
    entry->shot = (uint8_t)board->shot;
    entry->difficulty = (uint8_t)board->difficulty;
    entry->score = g_Session->score.value;
    entry->continues_used = g_Session->stats.continues_used;
    entry->magic = HIGH_SCORE_MAGIC;
    entry->stage = g_Session->run.game_cleared //
        ? M_CLEAR_STAGE
        : (uint8_t)g_Session->run.stage;
    entry->is_new = true;
    M_CopyName(
        entry->name, sizeof(entry->name), board->last_name.name,
        sizeof(board->last_name.name));
    memcpy(entry->date, Saves_GetClock()->date, sizeof(entry->date));
    entry->slowdown = M_Slowdown();
    HIGH_SCORE_LIST *const list =
        &board->scores[board->difficulty][board->shot];
    const int32_t rank = Saves_InsertHighScore(list, entry);
    if (rank >= HIGH_SCORE_LIST_SIZE) {
        board->named = entry;
        M_EndNameEntry(board);
        return;
    }
    board->named = &list->entries[rank];
    board->cursor = 0;
    if (board->name_entry_at_end) {
        board->char_index = M_ALPHABET_END;
    }
    board->name[0] = 0;
}

static CHAIN_STATUS M_UpdateNameEntry(M_BOARD *const board)
{
    if (M_RecordsNoScore()) {
        board->state = M_STATE_STATISTICS;
        board->frame = 0;
        Progress_RestoreSpellCards();
        return CHAIN_CONTINUE;
    }
    if (board->frame == 0) {
        M_StartNameEntry(board);
        if (board->state != M_STATE_NAME_ENTRY) {
            return CHAIN_CONTINUE;
        }
    }
    if (board->frame < 30) {
        return CHAIN_CONTINUE;
    }
    M_MoveCharIndex(board);
    uint8_t *const name = board->named->name;
    if (Buttons_IsRepeated(BUTTONS_MASK_ok)) {
        if (!M_TypeByte(board, name)) {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            M_EndNameEntry(board);
            return CHAIN_CONTINUE;
        }
        M_AdvanceNameCursor(board);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_cancel)) {
        M_EraseNameByte(board, name);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_menu)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        M_EndNameEntry(board);
    }
    return CHAIN_CONTINUE;
}

static void M_Leave(M_BOARD *const board)
{
    board->frame = 0;
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    board->state = M_STATE_LEAVE;
    M_Interrupt(board, 2);
}

static void M_HighlightChoice(M_BOARD *const board)
{
    ANM_VM *const yes = &board->sprites[M_CHOICE_SPRITE];
    ANM_VM *const no = &board->sprites[M_CHOICE_SPRITE + 1];
    const bool first = board->cursor == 0;
    yes->color = (yes->color & 0xff000000) | (first ? 0xff6060 : 0x606060);
    no->color = (no->color & 0xff000000) | (first ? 0x606060 : 0xff6060);
}

static void M_ListSlots(M_BOARD *const board)
{
    if (board->frame == 0) {
        for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
            const SAVED_REPLAY *const slot = Saves_GetSlot(i);
            if (slot->valid) {
                board->slots[i] = *slot;
            }
        }
    }
    if (board->frame < 20) {
        return;
    }
    M_MoveVertical(&board->cursor, SAVED_REPLAY_SLOT_COUNT);
    board->replay_slot = board->cursor;
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        board->replay_slot = board->cursor;
        board->frame = 0;
        memcpy(
            board->replay_date, Saves_GetClock()->date,
            sizeof(board->replay_date));
        board->replay_score = g_Session->score.value;
        const bool used = board->slots[board->cursor].valid;
        M_Interrupt(board, used ? 0xd : 0x11);
        board->sprites[board->replay_slot + M_SLOT_SPRITE].pending_interrupt =
            0x10;
        board->state = used ? M_STATE_REPLAY_OVERWRITE : M_STATE_REPLAY_NAME;
        board->cursor = 0;
        board->char_index = 0;
        if (board->name_entry_at_end) {
            board->char_index = M_ALPHABET_END;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        board->state = M_STATE_REPLAY_PROMPT;
        M_Interrupt(board, 2);
        board->frame = 0;
    }
}

static void M_ChooseSlot(M_BOARD *const board)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    board->state = M_STATE_REPLAY_SLOTS;
    M_Interrupt(board, 0xc);
    board->frame = 0;
    M_ListSlots(board);
}

static void M_SaveReplay(const M_BOARD *const board)
{
    size_t length = 0;
    while (length < sizeof(board->name) && board->name[length] != 0) {
        length++;
    }
    char *name;
    if (!Result_Log(
            Cp932_Decode((const char *)board->name, length, &name),
            LOG_LEVEL_WARNING)) {
        name = Str_Dup("");
    }
    const REPLAY_SAVE_INFO info = {
        .name = name,
        .date = Saves_GetClock()->date,
        .slowdown = M_Slowdown(),
    };
    char *const path = Saves_GetSlotPath(board->replay_slot);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, path);
    const bool saved =
        Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_WARNING);
    size_t size;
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

static void M_UpdateReplayPrompt(M_BOARD *const board)
{
    if (board->frame == 60) {
        int16_t interrupt = 0xb;
        if (M_RecordsNoScore()) {
            interrupt = 0x13;
        } else if (
            g_Session->stats.continues_used != 0 || Saves_RefusesReplays()) {
            interrupt = 0xe;
        }
        M_Interrupt(board, interrupt);
        if (interrupt != 0xb) {
            board->state = M_STATE_REPLAY_REFUSED;
        }
        board->cursor = 0;
    }
    M_HighlightChoice(board);
    if (board->frame < 80) {
        return;
    }
    M_MoveCursorHorizontal(board, 2);
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)
        || Buttons_IsPressed(BUTTONS_MASK_menu)) {
        M_Leave(board);
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (board->cursor == 0) {
            M_ChooseSlot(board);
        } else {
            M_Leave(board);
        }
    }
}

static void M_UpdateReplayName(M_BOARD *const board)
{
    if (board->frame < 30) {
        return;
    }
    M_MoveCharIndex(board);
    if (Buttons_IsRepeated(BUTTONS_MASK_ok)) {
        if (!M_TypeByte(board, board->name)) {
            M_SaveReplay(board);
            board->frame = 0;
            board->state = M_STATE_LEAVE;
            M_Interrupt(board, 2);
            M_CopyName(
                board->last_name.name, sizeof(board->last_name.name),
                board->name, sizeof(board->name));
        }
        // The original goes on after the save as after any byte.
        M_AdvanceNameCursor(board);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_cancel)) {
        M_EraseNameByte(board, board->name);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_menu)) {
        M_ChooseSlot(board);
    }
}

static void M_UpdateReplayOverwrite(M_BOARD *const board)
{
    M_HighlightChoice(board);
    if (board->frame < 20) {
        return;
    }
    M_MoveCursorHorizontal(board, 2);
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)
        || Buttons_IsPressed(BUTTONS_MASK_menu)) {
        M_ChooseSlot(board);
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        board->frame = 0;
        if (board->cursor == 0) {
            M_Interrupt(board, 0x11);
            board->sprites[board->replay_slot + M_SLOT_SPRITE]
                .pending_interrupt = 0x10;
            board->state = M_STATE_REPLAY_NAME;
        } else {
            M_ChooseSlot(board);
        }
    }
}

static CHAIN_STATUS M_UpdateReplaySaving(M_BOARD *const board)
{
    switch (board->state) {
    case M_STATE_REPLAY_PROMPT:
        M_UpdateReplayPrompt(board);
        break;
    case M_STATE_REPLAY_REFUSED:
        if (board->frame >= 20
            && (Buttons_IsPressed(BUTTONS_MASK_ok)
                || Buttons_IsPressed(BUTTONS_MASK_cancel))) {
            M_Leave(board);
        }
        break;
    case M_STATE_REPLAY_SLOTS:
        M_ListSlots(board);
        break;
    case M_STATE_REPLAY_NAME:
        M_UpdateReplayName(board);
        break;
    case M_STATE_REPLAY_OVERWRITE:
        M_UpdateReplayOverwrite(board);
        break;
    default:
        break;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateStatistics(M_BOARD *const board)
{
    ANM_VM *const panel = &board->sprites[M_PANEL_SPRITE];
    if (board->state == M_STATE_STATISTICS) {
        if (board->frame <= 30) {
            panel->pending_interrupt = 0x12;
        }
        if (board->frame >= 90 && Buttons_IsPressed(BUTTONS_MASK_ok)) {
            panel->pending_interrupt = 2;
            board->frame = 0;
            board->state = M_STATE_STATISTICS_LEAVE;
        }
    } else if (board->frame >= 30) {
        board->frame = 59;
        board->state = M_STATE_REPLAY_PROMPT;
    }
    return CHAIN_CONTINUE;
}

// Highlights the menu item at the cursor, and hides Phantasm and moves the
// items below it up while it is closed. Returns whether it is open.
static bool M_HighlightMenu(M_BOARD *const board)
{
    for (int32_t i = 0; i < M_MENU_ITEM_COUNT; i++) {
        ANM_VM *const sprite = &board->sprites[i];
        if (i == board->cursor) {
            sprite->color = COLOR_WHITE;
            sprite->pos_offset = (VEC3) { -4.0f, -4.0f, 0.0f };
        } else {
            sprite->color = COLOR_ARGB(0xb0, 0xff, 0xff, 0xff);
            sprite->pos_offset = (VEC3) {};
        }
    }
    if (Progress_IsAnyPhantasmUnlocked()) {
        return true;
    }
    board->sprites[M_PHANTASM_ITEM].visible = false;
    for (int32_t i = M_PHANTASM_ITEM + 1; i < M_MENU_ITEM_COUNT; i++) {
        board->sprites[i].pos_offset.y += -32.0f;
    }
    return false;
}

static void M_OpenMenu(M_BOARD *const board)
{
    if (board->frame != 0) {
        return;
    }
    M_Interrupt(board, 1);
    if (M_HighlightMenu(board)) {
        board->sprites[M_PHANTASM_ITEM].visible = true;
    }
}

static void M_Quit(M_BOARD *const board)
{
    M_Interrupt(board, 2);
    board->state = M_STATE_LEAVE;
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    board->frame = 0;
}

static void M_OpenList(
    M_BOARD *const board, const int16_t interrupt, const M_STATE state)
{
    M_Interrupt(board, interrupt);
    board->difficulty = board->cursor;
    board->state = state;
    board->list_state = state;
    board->frame = 0;
    board->shot = -1;
}

static void M_UpdateMenu(M_BOARD *const board)
{
    const int32_t step = M_MoveVertical(&board->cursor, M_MENU_ITEM_COUNT);
    if (board->cursor == M_PHANTASM_ITEM && !Progress_IsAnyPhantasmUnlocked()) {
        board->cursor += step;
    }
    M_HighlightMenu(board);
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        if (board->cursor == M_QUIT_ITEM) {
            M_Quit(board);
            return;
        }
        board->cursor = M_QUIT_ITEM;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return;
    }
    switch (board->cursor) {
    case 6:
        M_OpenList(board, 10, M_STATE_SPELL_CARDS);
        board->cursor = board->saved_spell_page;
        board->spell_page = -1;
        break;
    case 7:
        M_OpenList(board, 9, M_STATE_PLAY_STATS_OPEN);
        break;
    case M_QUIT_ITEM:
        M_Quit(board);
        break;
    default:
        M_OpenList(
            board, (int16_t)(board->cursor + 3),
            (M_STATE)(board->cursor + M_STATE_SCORES_EASY));
        board->cursor = board->saved_cursor;
        board->spell_page = -1;
        break;
    }
}

// Goes back to the menu and opens it in the same calc.
static void M_ReturnToMenu(M_BOARD *const board, int32_t *const saved)
{
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    board->state = M_STATE_OPEN_MENU;
    board->frame = 0;
    M_Interrupt(board, 1);
    *saved = board->cursor;
    board->cursor = board->difficulty;
    M_OpenMenu(board);
}

// Counts the button sequence that marks every stage cleared: three presses
// of up, two of cheat, two of down and three of quit, with focus or skip
// held. The next calc applies it.
static void M_UpdateUnlock(M_BOARD *const board)
{
    if ((g_Buttons->word & (BUTTONS_MASK_focus | BUTTONS_MASK_skip)) == 0) {
        board->unlock_progress = 0;
        return;
    }
    if (board->unlock_progress >= 10) {
        Progress_ClearAllStages();
        board->unlock_progress = 0;
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        return;
    }
    const uint16_t step = board->unlock_progress < 3 //
        ? BUTTONS_MASK_up
        : board->unlock_progress < 5 //
            ? 0x2000
            : board->unlock_progress < 7 //
                ? BUTTONS_MASK_down
                : 0x200;
    const uint16_t reset = BUTTONS_MASK_ok | BUTTONS_MASK_bomb
        | BUTTONS_MASK_menu | BUTTONS_MASK_quit | BUTTONS_MASK_unlock_end;
    if (Buttons_IsPressed(step)) {
        board->unlock_progress++;
    } else if (Buttons_IsPressed(reset)) {
        board->unlock_progress = 0;
    }
}

static CHAIN_STATUS M_UpdateScores(M_BOARD *const board)
{
    // The original counts the unlock sequence on the Hard page only.
    if (board->state == M_STATE_SCORES_HARD) {
        M_UpdateUnlock(board);
    }
    if (board->shot != board->cursor && board->frame == 20) {
        board->shot = board->cursor;
        M_RenderShotName(board);
    }
    if (board->frame < 30) {
        return CHAIN_CONTINUE;
    }
    if (M_MoveCursorHorizontal(board, SCORE_SHOT_COUNT)) {
        board->frame = 0;
        M_Interrupt(board, (int16_t)(board->difficulty + 3));
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_ReturnToMenu(board, &board->saved_cursor);
    }
    return CHAIN_CONTINUE;
}

static void M_RenderSpellCards(M_BOARD *const board)
{
    const int32_t first = board->spell_page * M_SPELL_PAGE_SIZE;
    for (int32_t i = first; i < first + M_SPELL_PAGE_SIZE; i++) {
        if (i >= SPELL_CARD_COUNT) {
            break;
        }
        const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[i];
        ANM_VM *const vm = &board->text_sprites[i % M_SPELL_PAGE_SIZE];
        if (card->attempts[SCORE_ALL_SHOTS] == 0) {
            Result_Log(
                Anm_RenderText(
                    vm, 0xffffff, 0, "%s",
                    g_Strings[STRING_RESULT_UNKNOWN_SPELL_CARD]),
                LOG_LEVEL_WARNING);
        } else {
            size_t length = 0;
            while (length < sizeof(card->name) && card->name[length] != 0) {
                length++;
            }
            char *name;
            if (Result_Log(
                    Cp932_DecodeText((const char *)card->name, length, &name),
                    LOG_LEVEL_WARNING)) {
                // Hides the translator note, as base_tsa's hook of the
                // spell card name does for each card that shows its name.
                Note_Remove();
                Result_Log(
                    Anm_RenderText(
                        vm, 0xffffff, 0, "%s",
                        Translation_GetSpellName(i, name)),
                    LOG_LEVEL_WARNING);
                Mem_Free(name);
            }
        }
        Anm_SetAlpha(vm, 0xff);
    }
    ANM_VM *const title = &board->text_sprites[M_SPELL_PAGE_SIZE];
    Result_Log(
        Anm_RenderText(
            title, 0xffffff, 0, g_Strings[STRING_SPELL_RESULT_HEADER],
            g_Strings[m_ShotNames[board->shown_spell_shot]], SPELL_CARD_COUNT,
            board->captured_counts[board->spell_shot]),
        LOG_LEVEL_WARNING);
    Anm_SetAlpha(title, 0xff);
}

static CHAIN_STATUS M_UpdateSpellCards(M_BOARD *const board)
{
    const bool changed = board->spell_page != board->cursor
        || board->shown_spell_shot != board->spell_shot;
    if (changed && board->frame == 20) {
        board->spell_page = board->cursor;
        board->shown_spell_shot = board->spell_shot;
        M_RenderSpellCards(board);
    }
    if (board->frame < 30) {
        return CHAIN_CONTINUE;
    }
    if (M_MoveCursorHorizontal(board, M_SPELL_PAGE_COUNT)) {
        board->frame = 0;
        M_Interrupt(board, 10);
    } else if (M_MoveVertical(&board->spell_shot, M_SPELL_SHOT_COUNT) != 0) {
        board->frame = 0;
        board->spell_rows_sliding = true;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_ReturnToMenu(board, &board->saved_spell_page);
    }
    return CHAIN_CONTINUE;
}

// Renders a shot's name and its counts by difficulty, then the totals.
// Leaves out Phantasm while it is closed.
static void M_RenderCounts(
    ANM_VM *const vm, const char *const label,
    const int32_t counts[PLAY_STATS_DIFFICULTY_COUNT])
{
    char text[160];
    int32_t length = snprintf(text, sizeof(text), "%s", label);
    const bool phantasm = Progress_IsAnyPhantasmUnlocked();
    for (int32_t d = 0; d < PLAY_STATS_DIFFICULTY_COUNT; d++) {
        if (d != 5 || phantasm) {
            length += snprintf(
                text + length, sizeof(text) - (size_t)length, " %6d",
                counts[d]);
        }
    }
    Result_Log(Anm_RenderText(vm, 0xffffff, 0, "%s", text), LOG_LEVEL_WARNING);
}

// Renders one of the clear/continue/practice/retries rows. row is the
// label plus its six non-Phantasm counts as one translatable format
// string, matching resultscreen.cpp's sprintf for the row; row_phantasm is
// the row with its untranslated seventh column, for while Phantasm is
// open.
static void M_RenderStatRow(
    ANM_VM *const vm, const char *const row, const char *const row_phantasm,
    const int32_t counts[PLAY_STATS_DIFFICULTY_COUNT])
{
    if (Progress_IsAnyPhantasmUnlocked()) {
        Result_Log(
            Anm_RenderText(
                vm, 0xffffff, 0, row_phantasm, counts[0], counts[1], counts[2],
                counts[3], counts[4], counts[5], counts[6]),
            LOG_LEVEL_WARNING);
    } else {
        Result_Log(
            Anm_RenderText(
                vm, 0xffffff, 0, row, counts[0], counts[1], counts[2],
                counts[3], counts[4], counts[6]),
            LOG_LEVEL_WARNING);
    }
}

static void M_RenderRunTime(M_BOARD *const board)
{
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    Result_Log(
        Anm_RenderText(
            &board->text_sprites[0], 0xffffff, 0,
            g_Strings[STRING_STATS_TIME_SINCE_STARTUP], stats->run_hours,
            stats->run_minutes, stats->run_seconds),
        LOG_LEVEL_WARNING);
}

static void M_RenderPlayStats(M_BOARD *const board)
{
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    const PLAY_COUNTS *const counts = stats->counts;
    VEC3 pos = { 56.0f, 128.0f, 0.0f };
    ANM_VM *vm = &board->text_sprites[0];
    vm->pos = pos;
    Progress_AddRunTime();
    M_RenderRunTime(board);
    Progress_AddRunTime();
    board->shown_run_seconds = (uint8_t)stats->run_seconds;
    vm++;
    pos.y += 17.0f;
    vm->pos = pos;
    Result_Log(
        Anm_RenderText(
            vm, 0xffffff, 0, g_Strings[STRING_STATS_TOTAL_PLAYTIME],
            stats->play_hours, stats->play_minutes, stats->play_seconds),
        LOG_LEVEL_WARNING);
    vm++;
    pos.y += 17.0f;
    vm->pos = pos;
    Result_Log(
        Anm_RenderText(
            vm, 0xffffff, 0, "%s",
            Progress_IsAnyPhantasmUnlocked()
                ? g_Strings[STRING_STATS_PLAY_COUNT_HEADER_PHANTASM]
                : g_Strings[STRING_STATS_PLAY_COUNT_HEADER]),
        LOG_LEVEL_WARNING);
    for (int32_t i = 0; i <= SCORE_SHOT_COUNT; i++) {
        vm++;
        pos.y += 17.0f;
        vm->pos = pos;
        // The rows count the plays of each shot, then those of every shot.
        const int32_t column = i < SCORE_SHOT_COUNT ? i + 1 : 0;
        int32_t plays[PLAY_STATS_DIFFICULTY_COUNT];
        for (int32_t d = 0; d < PLAY_STATS_DIFFICULTY_COUNT; d++) {
            plays[d] = counts[d].plays[column];
        }
        M_RenderCounts(vm, g_Strings[m_ShotNames[i]], plays);
    }
    Progress_SumClears();
    int32_t rows[4][PLAY_STATS_DIFFICULTY_COUNT];
    for (int32_t d = 0; d < PLAY_STATS_DIFFICULTY_COUNT; d++) {
        rows[0][d] = counts[d].clears;
        rows[1][d] = counts[d].continues;
        rows[2][d] = counts[d].practices;
        rows[3][d] = counts[d].retries;
    }
    pos.y += 17.0f;
    for (int32_t i = 0; i < 4; i++) {
        vm++;
        pos.y += 17.0f;
        vm->pos = pos;
        M_RenderStatRow(
            vm, g_Strings[m_StatLabels[i]], m_StatRowFormats[i], rows[i]);
    }
}

// Opens the menu once the play statistics have closed.
static CHAIN_STATUS M_UpdatePlayStats(M_BOARD *const board)
{
    switch (board->state) {
    case M_STATE_PLAY_STATS_OPEN:
        if (board->frame == 1) {
            M_RenderPlayStats(board);
        }
        if (board->frame < 40) {
            for (int32_t i = 0; i < M_STATS_TEXT_COUNT; i++) {
                Anm_SetAlpha(&board->text_sprites[i], board->frame * 0xff / 40);
            }
        } else {
            board->state = M_STATE_PLAY_STATS;
        }
        break;
    case M_STATE_PLAY_STATS:
        if (board->frame % 60 == 0) {
            Progress_AddRunTime();
            const uint32_t seconds = g_Progress->play_stats.run_seconds;
            if (seconds != board->shown_run_seconds) {
                M_RenderRunTime(board);
                board->shown_run_seconds = (uint8_t)seconds;
            }
        }
        if (Buttons_IsPressed(M_CLOSE_STATS)) {
            board->state = M_STATE_PLAY_STATS_CLOSE;
            board->frame = 0;
        }
        break;
    default:
        if (board->frame < 20) {
            for (int32_t i = 0; i < M_STATS_TEXT_COUNT; i++) {
                Anm_SetAlpha(
                    &board->text_sprites[i], 0xff - board->frame * 0xff / 20);
            }
        } else {
            board->state = M_STATE_OPEN_MENU;
            board->frame = 0;
            M_OpenMenu(board);
        }
        break;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateMenuPage(M_BOARD *const board)
{
    if (board->state == M_STATE_OPEN_MENU) {
        M_OpenMenu(board);
        if (board->frame < 20) {
            return CHAIN_CONTINUE;
        }
        board->state = M_STATE_MENU;
        board->frame = 0;
    }
    M_UpdateMenu(board);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateLeave(M_BOARD *const board)
{
    if (board->frame < 60) {
        return CHAIN_CONTINUE;
    }
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_REMOVE;
}

static const M_PAGE_STRATEGY m_MenuPage = {
    .update = M_UpdateMenuPage,
};

static const M_PAGE_STRATEGY m_LeavePage = {
    .update = M_UpdateLeave,
};

static const M_PAGE_STRATEGY m_ScoresPage = {
    .update = M_UpdateScores,
};

static const M_PAGE_STRATEGY m_SpellCardsPage = {
    .update = M_UpdateSpellCards,
};

static const M_PAGE_STRATEGY m_NameEntryPage = {
    .update = M_UpdateNameEntry,
};

static const M_PAGE_STRATEGY m_ReplaySavingPage = {
    .update = M_UpdateReplaySaving,
};

static const M_PAGE_STRATEGY m_StatisticsPage = {
    .update = M_UpdateStatistics,
};

static const M_PAGE_STRATEGY m_PlayStatsPage = {
    .update = M_UpdatePlayStats,
};

// M_STATE_PRACTICE has no page: M_Begin leaves it for the replay prompt.
static const M_PAGE_STRATEGY *const m_Pages[] = {
    [M_STATE_OPEN_MENU] = &m_MenuPage,
    [M_STATE_MENU] = &m_MenuPage,
    [M_STATE_LEAVE] = &m_LeavePage,
    [M_STATE_SCORES_EASY] = &m_ScoresPage,
    [M_STATE_SCORES_NORMAL] = &m_ScoresPage,
    [M_STATE_SCORES_HARD] = &m_ScoresPage,
    [M_STATE_SCORES_LUNATIC] = &m_ScoresPage,
    [M_STATE_SCORES_EXTRA] = &m_ScoresPage,
    [M_STATE_SCORES_PHANTASM] = &m_ScoresPage,
    [M_STATE_SPELL_CARDS] = &m_SpellCardsPage,
    [M_STATE_NAME_ENTRY] = &m_NameEntryPage,
    [M_STATE_REPLAY_PROMPT] = &m_ReplaySavingPage,
    [M_STATE_REPLAY_REFUSED] = &m_ReplaySavingPage,
    [M_STATE_REPLAY_SLOTS] = &m_ReplaySavingPage,
    [M_STATE_REPLAY_NAME] = &m_ReplaySavingPage,
    [M_STATE_REPLAY_OVERWRITE] = &m_ReplaySavingPage,
    [M_STATE_STATISTICS] = &m_StatisticsPage,
    [M_STATE_STATISTICS_LEAVE] = &m_StatisticsPage,
    [M_STATE_PLAY_STATS_OPEN] = &m_PlayStatsPage,
    [M_STATE_PLAY_STATS] = &m_PlayStatsPage,
    [M_STATE_PLAY_STATS_CLOSE] = &m_PlayStatsPage,
};

static CHAIN_STATUS M_Update(void)
{
    M_BOARD *const board = &m_Board;
    if (m_Pages[board->state]->update(board) == CHAIN_REMOVE) {
        return CHAIN_REMOVE;
    }
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        Anm_Step(&board->sprites[i]);
    }
    board->frame++;
    return CHAIN_CONTINUE;
}

static ANM_DRAW M_Draw(const uint32_t part)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(g_Playfield->viewport, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    draw.part = part;
    return draw;
}

static void M_DrawSprite(const ANM_VM *const vm, const uint32_t part)
{
    const ANM_DRAW draw = M_Draw(part);
    Anm_DrawUnrotated(vm, &draw);
}

// Returns the list of difficulty and shot. The original indexes its lists
// as one array, so a shot past the end of a row reaches into the next
// difficulty. Returns nullptr outside the array.
static const HIGH_SCORE_LIST *M_List(
    const M_BOARD *const board, const int32_t difficulty, const int32_t shot)
{
    const int32_t index = difficulty * SCORE_SHOT_COUNT + shot;
    if (index < 0 || index >= SCORE_DIFFICULTY_COUNT * SCORE_SHOT_COUNT) {
        return nullptr;
    }
    return &board->scores[index / SCORE_SHOT_COUNT][index % SCORE_SHOT_COUNT];
}

static void M_AddNameCursor(
    const M_BOARD *const board, const VEC3 pos, const char *const format)
{
    char name[9] = "        ";
    name[M_NamePosition(board)] = '_';
    Ascii_AddFormat(pos, format, name);
}

static void M_AddEntry(VEC3 pos, const HIGH_SCORE *const entry)
{
    char name[sizeof(entry->name) + 1] = {};
    memcpy(name, entry->name, sizeof(entry->name));
    const int32_t continues = (int8_t)entry->continues_used;
    if (entry->stage <= STAGE_6) {
        Ascii_AddFormat(
            pos, "%8s %9d%1d(%d)", name, entry->score, continues, entry->stage);
    } else if (entry->stage == STAGE_EXTRA || entry->stage == STAGE_PHANTASM) {
        Ascii_AddFormat(pos, "%8s %9d%1d(1)", name, entry->score, continues);
    } else {
        Ascii_AddFormat(pos, "%8s %9d%1d(C)", name, entry->score, continues);
    }
    char date[sizeof(entry->date) + 1] = {};
    memcpy(date, entry->date, sizeof(entry->date));
    pos.x += 320.0f;
    Ascii_AddFormat(pos, " %5s   %3.2f", date, (double)entry->slowdown);
}

static void M_DrawScores(M_BOARD *const board, VEC3 pos)
{
    ANM_VM *const title = &board->text_sprites[0];
    title->pos = pos;
    title->pos.x += 64.0f;
    M_DrawSprite(title, 0x100);
    pos.y += 18.0f;
    pos.x += 24.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xe0, 0xe0, 0xef));
    Ascii_AddString(pos, g_Strings[STRING_RESULTS_HEADER]);
    pos.y += 18.0f;
    const HIGH_SCORE_LIST *const list =
        M_List(board, board->difficulty, board->shot);
    if (list == nullptr) {
        return;
    }
    const bool naming = board->state == M_STATE_NAME_ENTRY;
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const entry = &list->entries[i];
        if (!naming) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xc0, 0xc0));
        } else if (entry->is_new) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff));
        } else {
            Ascii_SetColor(COLOR_ARGB(0xc0, 0xff, 0xc0, 0xc0));
        }
        Ascii_AddFormat(pos, g_Strings[STRING_RESULT_RANK], i + 1);
        pos.x += 48.0f;
        if (naming && entry->is_new) {
            M_AddNameCursor(board, pos, "%8s");
        }
        M_AddEntry(pos, entry);
        pos.y += 18.0f;
        pos.x -= 48.0f;
    }
}

static void M_DrawSpellCards(M_BOARD *const board, VEC3 pos)
{
    ANM_VM *const title = &board->text_sprites[M_SPELL_PAGE_SIZE];
    title->pos = pos;
    M_DrawSprite(title, 0x100 + M_SPELL_PAGE_SIZE);
    pos.y += 16.0f;
    const int32_t shot = board->shown_spell_shot;
    for (int32_t i = 0; i < M_SPELL_PAGE_SIZE; i++) {
        const int32_t index = board->spell_page * M_SPELL_PAGE_SIZE + i;
        if (index >= SPELL_CARD_COUNT) {
            break;
        }
        if (index >= 0) {
            const SPELL_CARD_HISTORY *const card =
                &g_Progress->spell_cards[index];
            ANM_VM *const divider = &board->divider;
            divider->pos = (VEC3) { pos.x + 320.0f, pos.y + 16.0f, pos.z };
            divider->scale_x = 2.375f;
            M_DrawSprite(divider, 0x200 + (uint32_t)i);
            ANM_VM *const text = &board->text_sprites[i];
            text->pos = pos;
            if (card->attempts[shot] == 0) {
                Ascii_SetColor(COLOR_ARGB(0xc0, 0xc0, 0xc0, 0xff));
            } else if (card->captures[shot] == 0) {
                Ascii_SetColor(COLOR_ARGB(0xff, 0xc0, 0xa0, 0xa0));
            } else {
                Ascii_SetColor(
                    COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff) - (uint32_t)i * 0x80800);
            }
            Ascii_AddFormat(pos, "No.%.2d", index + 1);
            text->pos.x += 96.0f;
            M_DrawSprite(text, 0x100 + (uint32_t)i);
            const VEC3 rate = { pos.x + 496.0f, pos.y, pos.z };
            if (card->attempts[shot] == 0) {
                Ascii_AddString(rate, "---/---");
            } else {
                Ascii_AddFormat(
                    rate, "%3d/%3d", card->captures[shot],
                    card->attempts[shot]);
            }
            Ascii_SetColor(COLOR_ARGB(0xff, 0xa0, 0x80, 0x90));
            Ascii_SetScale(0.8f, 0.8f);
            if (card->attempts[shot] != 0) {
                Ascii_AddFormat(
                    (VEC3) { pos.x + 424.0f, pos.y - 13.0f, pos.z },
                    g_Strings[STRING_MAX_BONUS], card->max_bonus[shot]);
            }
            Ascii_SetScale(1.0f, 1.0f);
        }
        if (!board->spell_rows_sliding) {
            pos.y += 33.0f;
        } else if (board->frame < 20) {
            pos.y += (float)((20 - board->frame) * 33 / 20);
        } else {
            pos.y += (float)((board->frame - 20) * 33 / 20);
        }
    }
    if (board->frame >= 40) {
        board->spell_rows_sliding = false;
    }
}

static void M_DrawAlphabet(const M_BOARD *const board)
{
    VEC3 pos = { 160.0f, 356.0f, 0.0f };
    for (int32_t row = 0; row < 6; row++) {
        int32_t column;
        for (column = 0; column < 16; column++) {
            const int32_t index = row * 16 + column;
            float shift = 0.0f;
            if (board->char_index == index) {
                Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0xc0));
                float scale;
                if (board->frame % 64 < 32) {
                    scale = 0.8f * (float)(board->frame % 32) / 32.0f + 1.2f;
                } else {
                    scale = 2.0f - 0.8f * (float)(board->frame % 32) / 32.0f;
                }
                Ascii_SetScale(scale, scale);
                shift = -(scale - 1.0f) * 8.0f;
            } else {
                Ascii_SetColor(COLOR_ARGB(0xc0, 0xc0, 0xc0, 0xc0));
                Ascii_SetScale(1.0f, 1.0f);
            }
            char glyph[2] = { m_NameAlphabet[index], 0 };
            if (row == 5 && column == 14) {
                glyph[0] = (char)0x80;
            } else if (row == 5 && column == 15) {
                glyph[0] = (char)0x81;
            }
            Ascii_AddString(
                (VEC3) { pos.x + shift, pos.y + shift, pos.z }, glyph);
            pos.x += 20.0f;
        }
        pos.x -= (float)(column * 20);
        pos.y += 18.0f;
    }
}

static void M_DrawSlots(M_BOARD *const board)
{
    for (int32_t i = 0; i < 6; i++) {
        M_DrawSprite(
            &board->sprites[M_SLOT_FRAME_SPRITE + i], 0x300 + (uint32_t)i);
    }
    Ascii_AddString(
        board->sprites[M_SLOT_HEADER_SPRITE].pos,
        g_Strings[STRING_REPLAY_SAVE_HEADER]);
    const int32_t shot = g_Session->run.shot_index;
    char name[sizeof(board->name) + 1] = {};
    memcpy(name, board->name, sizeof(board->name));
    char date[sizeof(board->replay_date) + 1] = {};
    memcpy(date, board->replay_date, sizeof(board->replay_date));
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        const VEC3 pos = board->sprites[M_SLOT_SPRITE + i].pos;
        Ascii_SetColor(
            i == board->replay_slot //
                ? COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
                : COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
        const SAVED_REPLAY *const slot = &board->slots[i];
        if (board->state == M_STATE_REPLAY_NAME) {
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], i + 1, name, date,
                g_Strings[m_ShotTypeNames[shot]], board->replay_score);
            Ascii_SetColor(COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff));
            M_AddNameCursor(board, pos, "      %8s");
        } else if (!slot->valid) {
            Ascii_AddFormat(pos, g_Strings[STRING_REPLAY_SAVE_EMPTY], i + 1);
        } else {
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], i + 1,
                slot->summary.name, slot->summary.date,
                g_Strings[m_ShotTypeNames[slot->summary.shot]],
                slot->summary.score);
        }
    }
}

static void M_DrawStatistics(const M_BOARD *const board)
{
    const ANM_VM *const panel = &board->sprites[M_PANEL_SPRITE];
    Ascii_SetColor(panel->color);
    const float frames = (float)g_Session->run.progress_frames;
    float progress = g_Session->run.difficulty < DIFFICULTY_EXTRA //
        ? frames / 180621.0f
        : g_Session->run.difficulty == DIFFICULTY_EXTRA //
            ? frames / 80000.0f
            : frames / 85000.0f;
    VEC3 pos = panel->pos;
    pos.x += 210.0f;
    pos.y += 32.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->score.shown);
    pos.x += 126.0f;
    Ascii_AddFormat(pos, "%1d", g_Session->stats.continues_used);
    pos.x -= 126.0f;
    pos.y += 22.0f;
    Ascii_AddString(
        pos, g_Strings[m_DifficultyNames[g_Session->run.difficulty]]);
    pos.x += 14.0f;
    pos.y += 22.0f;
    if (!g_Session->run.game_cleared) {
        if (progress >= 1.0f) {
            progress = 0.99f;
        }
        Ascii_AddFormat(pos, "    %3.2f%%", (double)(progress * 100.0f));
    } else {
        Ascii_AddString(pos, "      100%");
    }
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->stats.continues_used);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", (int32_t)g_Session->stats.deaths);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", (int32_t)g_Session->stats.bombs_used);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->stats.spell_cards_captured);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "    %3.2f%%", (double)M_Slowdown());
    Ascii_SetColor(COLOR_WHITE);
}

static void M_DrawBoard(void)
{
    M_BOARD *const board = &m_Board;
    Playfield_SetViewport(true);
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        ANM_VM sprite = board->sprites[i];
        sprite.pos = Vec3_Add(sprite.pos, sprite.pos_offset);
        M_DrawSprite(&sprite, (uint32_t)i);
    }
    const ANM_VM *const panel = &board->sprites[M_BOARD_SPRITE];
    if (panel->pos.x < 640.0f) {
        if (board->list_state != M_STATE_SPELL_CARDS) {
            M_DrawScores(board, panel->pos);
        } else {
            M_DrawSpellCards(board, panel->pos);
        }
    }
    if (board->state == M_STATE_NAME_ENTRY
        || board->state == M_STATE_REPLAY_NAME) {
        M_DrawAlphabet(board);
    }
    Ascii_SetScale(1.0f, 1.0f);
    if (board->state >= M_STATE_REPLAY_PROMPT
        && board->state <= M_STATE_REPLAY_OVERWRITE) {
        M_DrawSlots(board);
    }
    Ascii_SetColor(COLOR_WHITE);
    if (board->state == M_STATE_STATISTICS
        || board->state == M_STATE_STATISTICS_LEAVE) {
        M_DrawStatistics(board);
    }
    if (board->state >= M_STATE_PLAY_STATS_OPEN) {
        for (int32_t i = 0; i < M_STATS_TEXT_COUNT; i++) {
            M_DrawSprite(&board->text_sprites[i], 0x100 + (uint32_t)i);
        }
    }
}

static RESULT M_LoadGraphics(M_BOARD *const board)
{
    MUST(Anm_LoadSurface(0, "data/result/result.jpg"));
    MUST(Anm_Load(M_ANM_SLOT, "data/result00.anm", M_FIRST_SCRIPT));
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        ANM_VM *const sprite = &board->sprites[i];
        Anm_ClearVm(sprite);
        Anm_StartScript(sprite, M_FIRST_SCRIPT + i);
    }
    Anm_ClearVm(&board->divider);
    Anm_ResetVm(&board->divider);
    Anm_SetSprite(&board->divider, M_DIVIDER_SPRITE);
    for (int32_t i = 0; i < M_TEXT_SPRITE_COUNT; i++) {
        ANM_VM *const sprite = &board->text_sprites[i];
        Anm_ClearVm(sprite);
        Anm_ResetVm(sprite);
        Anm_SetSprite(sprite, M_FIRST_TEXT_SPRITE + i);
        sprite->anchor = 3;
        sprite->font_width = 15;
        sprite->font_height = 15;
    }
    return OK;
}

// Counts the spell cards captured by each shot and by every shot.
static void M_CountCaptures(M_BOARD *const board)
{
    for (int32_t i = 0; i < M_SPELL_SHOT_COUNT; i++) {
        board->captured_counts[i] = 0;
        for (int32_t j = 0; j < SPELL_CARD_COUNT; j++) {
            const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[j];
            if (card->header.magic == SPELL_CARD_MAGIC
                && card->header.version == 1 && card->captures[i] != 0) {
                board->captured_counts[i]++;
            }
        }
    }
}

static RESULT M_Begin(const bool entry)
{
    M_BOARD *const board = &m_Board;
    memset(board, 0, sizeof(*board));
    board->cursor = 1;
    if (entry) {
        board->state =
            g_Session->run.in_practice ? M_STATE_PRACTICE : M_STATE_NAME_ENTRY;
    }
    Progress_UnlockPhantasm();
    MUST(M_LoadGraphics(board));
    board->saved_cursor = 0;
    board->score_loaded = true;
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadHighScoreLists(file, board->scores);
    board->name_entry_at_end = Saves_LoadLastName(file, &board->last_name);
    if (board->state != M_STATE_NAME_ENTRY
        && board->state != M_STATE_PRACTICE) {
        Progress_Load();
    }
    if (board->state == M_STATE_PRACTICE) {
        const int32_t stage = g_Session->run.stage - 1;
        FAIL_IF(
            stage < 0 || stage >= SCORE_STAGE_COUNT
                || g_Session->run.difficulty >= SCORE_PRACTICE_DIFFICULTY_COUNT,
            "no practice score for stage %d, difficulty %d",
            g_Session->run.stage, g_Session->run.difficulty);
        Progress_KeepPracticeScore(
            g_Session->run.shot_index, stage, g_Session->run.difficulty,
            g_Session->score.value);
        board->state = M_STATE_REPLAY_PROMPT;
        M_CopyName(
            board->name, sizeof(board->name), board->last_name.name,
            sizeof(board->last_name.name));
    }
    M_CountCaptures(board);
    board->spell_shot = SCORE_ALL_SHOTS;
    board->shown_spell_shot = SCORE_ALL_SHOTS;
    board->spell_rows_sliding = false;
    return OK;
}

static void M_End(const SCENE to)
{
    M_BOARD *const board = &m_Board;
    if (board->score_loaded) {
        Progress_SaveHighScoreLists(board->scores, &board->last_name);
    }
    board->score_loaded = false;
    for (int32_t slot = M_ANM_SLOT; slot < M_ANM_SLOT + 4; slot++) {
        Anm_Free(slot);
    }
    Anm_FreeSurface(0);
}

// Throws the replay of the run away after the board has ended.
static void M_EndEntry(const SCENE to)
{
    M_End(to);
    Replay_Discard();
}

static RESULT M_BeginBrowse(const SCENE from)
{
    return M_Begin(false);
}

static RESULT M_BeginEntry(const SCENE from)
{
    return M_Begin(true);
}

const SCENE_STRATEGY g_SceneScoreBrowse = {
    .begin = M_BeginBrowse,
    .update = M_Update,
    .draw = M_DrawBoard,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_BeginEntry,
    .update = M_Update,
    .draw = M_DrawBoard,
    .end = M_EndEntry,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
