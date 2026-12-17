#include "th08/scenes/scores/state.h"

#include "th08/anm.h"
#include "th08/buttons.h"
#include "th08/engine_config.h"
#include "th08/loading.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/scenes/scores/draw.h"
#include "th08/screen_effect.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/strings.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/note.h"

#include <string.h>

#define M_CALC_PRIORITY 0x10
#define M_DRAW_PRIORITY 0x12
#define M_ANM_SLOT 0x15
#define M_TEXT_ANM_SLOT 0x16
#define M_FIRST_SPRITE 0x900
#define M_FIRST_TEXT_SPRITE 0x9a0
#define M_TEXT_ANM_SPRITE_COUNT 0xe
#define M_FIRST_GAME_TEXT_SPRITE 0x715 // text.anm's, numbered from 0x700
#define M_DIVIDER_SPRITE 0x20
#define M_MENU_SPRITE 0
#define M_MENU_ITEM_COUNT 4
#define M_QUIT_ITEM 3
#define M_DIFFICULTY_SPRITE 4
#define M_SPELL_LIST_SPRITE 9
#define M_ALL_SPELL_CARDS 5 // the list of every spell card
#define M_SHOT_SPRITE 0xf
#define M_SPELL_SHOT_SPRITE 0x1b
#define M_CHOICE_SPRITE 0x32
#define M_ALPHABET_SPACE 0x5e
#define M_ALPHABET_END 0x5f
#define M_CLEAR_STAGE 99

// Names the interrupts of the sprites of result00.anm.
#define M_HIDE 1
#define M_LEAVE 2
#define M_SHOW_PANEL 3
#define M_SELECTED 0x14
#define M_UNSELECTED 0x15
#define M_OPEN_ITEM 0x16
#define M_CHOSEN 0x17
#define M_SHOT_LEFT 0x18
#define M_SHOT_ENTERED 0x19

// Holds a column of choices: its first sprite, its number of items and the
// calcs that it takes to open.
typedef struct {
    int32_t first;
    int32_t count;
    int32_t open_frames;
} M_ITEMS;

// Runs one page of the board, for each state that the page spans.
typedef struct {
    // Runs the calc of the state. CHAIN_REMOVE leaves the board before the
    // sprites step.
    CHAIN_STATUS (*update)(SCORES_BOARD *board);
} M_PAGE_STRATEGY;

const char g_ScoresNameAlphabet[SCORES_ALPHABET_SIZE + 1] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ.,:;_@abcdefghijklmnopqrstuvwxyz+-/*=%"
    "0123456789#!?'\"$(){}[]<>&\\|~^ --";

static const M_ITEMS m_MenuItems = { M_MENU_SPRITE, M_MENU_ITEM_COUNT, 20 };

static const M_ITEMS m_DifficultyItems = {
    M_DIFFICULTY_SPRITE,
    SCORE_DIFFICULTY_COUNT,
    6,
};

static const M_ITEMS m_ShotItems = { M_SHOT_SPRITE, SCORE_SHOT_COUNT, 6 };

static const M_ITEMS m_SpellListItems = {
    M_SPELL_LIST_SPRITE,
    SCORES_SPELL_LIST_COUNT,
    6,
};

static const M_ITEMS m_SpellShotItems = {
    M_SPELL_SHOT_SPRITE,
    SCORE_SHOT_SLOT_COUNT,
    6,
};

// Names the shots, then every shot.
static const STRING m_ShotNames[SCORE_SHOT_SLOT_COUNT] = {
    STRING_SHOT_NAME_BARRIER_TEAM, STRING_SHOT_NAME_MAGIC_TEAM,
    STRING_SHOT_NAME_SCARLET_TEAM, STRING_SHOT_NAME_GHOST_TEAM,
    STRING_SHOT_NAME_REIMU,        STRING_SHOT_NAME_YUKARI,
    STRING_SHOT_NAME_MARISA,       STRING_SHOT_NAME_ALICE,
    STRING_SHOT_NAME_SAKUYA,       STRING_SHOT_NAME_REMILIA,
    STRING_SHOT_NAME_YOUMU,        STRING_SHOT_NAME_YUYUKO,
    STRING_SHOT_NAME_ALL_SHOTS,
};

static SCORES_BOARD m_Board;
const SCORES_BOARD *const g_ScoresBoard = &m_Board;

static void M_Interrupt(SCORES_BOARD *const board, const int16_t interrupt)
{
    for (int32_t i = 0; i < SCORES_SPRITE_COUNT; i++) {
        board->sprites[i].pending_interrupt = interrupt;
    }
}

static void M_InterruptItems(
    SCORES_BOARD *const board, const M_ITEMS *const items,
    const int16_t interrupt)
{
    for (int32_t i = 0; i < items->count; i++) {
        board->sprites[items->first + i].pending_interrupt = interrupt;
    }
}

// Sends on to the item at the cursor and off to the others.
static void M_HighlightItems(
    SCORES_BOARD *const board, const M_ITEMS *const items, const int16_t on,
    const int16_t off)
{
    for (int32_t i = 0; i < items->count; i++) {
        board->sprites[items->first + i].pending_interrupt =
            i == board->cursor ? on : off;
    }
}

static void M_SetState(SCORES_BOARD *const board, const SCORES_STATE state)
{
    board->state = state;
    board->sub_state = 0;
    board->sub_frames = 0;
    board->frame = 0;
    board->leaving_spell_cards = false;
}

static bool M_RecordsNoScore(void)
{
    return g_Session->run.score_disabled || g_Session->run.in_replay;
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

// Moves value through count by the repeated up and down, wrapping.
// Returns -1 when it moved up, 1 when down, else 0.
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

static bool M_MoveCursorHorizontal(
    SCORES_BOARD *const board, const int32_t count)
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

// Opens a column of choices: steps each item through its opening, then
// highlights the item at the cursor. Then moves the cursor over the column.
// Returns whether the column takes input in this calc.
static bool M_RunItems(SCORES_BOARD *const board, const M_ITEMS *const items)
{
    if (board->sub_state == 0) {
        if (board->sub_frames == 0) {
            for (int32_t i = 0; i < items->count; i++) {
                ANM_VM *const sprite = &board->sprites[items->first + i];
                sprite->pending_interrupt = M_OPEN_ITEM;
                Anm_Step(sprite);
            }
            M_HighlightItems(board, items, M_SELECTED, M_UNSELECTED);
        }
        if (board->sub_frames < items->open_frames) {
            return false;
        }
        board->sub_state = 1;
        board->sub_frames = 0;
    }
    if (M_MoveVertical(&board->cursor, items->count) != 0) {
        M_HighlightItems(board, items, M_SELECTED, M_UNSELECTED);
    }
    return true;
}

// Moves the name entry cursor over the grid, skipping the empty cells.
static void M_MoveCharIndex(SCORES_BOARD *const board)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        do {
            board->char_index -= 16;
            if (board->char_index < 0) {
                board->char_index += SCORES_ALPHABET_SIZE;
            }
        } while (g_ScoresNameAlphabet[board->char_index] == ' ');
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        do {
            board->char_index += 16;
            if (board->char_index >= SCORES_ALPHABET_SIZE) {
                board->char_index -= SCORES_ALPHABET_SIZE;
            }
        } while (g_ScoresNameAlphabet[board->char_index] == ' ');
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
        } while (g_ScoresNameAlphabet[board->char_index] == ' ');
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        do {
            board->char_index++;
            if (board->char_index % 16 == 0) {
                board->char_index -= 16;
            }
        } while (g_ScoresNameAlphabet[board->char_index] == ' ');
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
}

// Writes the chosen byte at the cursor. Returns false for the end
// mark, which writes nothing.
static bool M_TypeByte(SCORES_BOARD *const board, uint8_t *const name)
{
    const int32_t position = Scores_GetNamePosition();
    if (board->char_index < M_ALPHABET_SPACE) {
        name[position] = (uint8_t)g_ScoresNameAlphabet[board->char_index];
    } else if (board->char_index == M_ALPHABET_SPACE) {
        name[position] = ' ';
    } else {
        return false;
    }
    return true;
}

static void M_AdvanceNameCursor(SCORES_BOARD *const board)
{
    if (board->cursor < SCORES_NAME_LENGTH) {
        board->cursor++;
        if (board->cursor == SCORES_NAME_LENGTH) {
            board->char_index = M_ALPHABET_END;
        }
    }
}

// Moves the cursor back and blanks both the byte there and the one
// where the cursor was.
static void M_EraseNameByte(SCORES_BOARD *const board, uint8_t *const name)
{
    const int32_t position = Scores_GetNamePosition();
    if (board->cursor > 0) {
        board->cursor--;
        name[position] = ' ';
        name[board->cursor] = ' ';
    }
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
}

static void M_RenderText(
    ANM_VM *const vm, const char *const format, const int32_t a,
    const int32_t b, const int32_t c)
{
    Result_Log(
        Anm_RenderText(vm, 0xffffff, 0, format, a, b, c), LOG_LEVEL_WARNING);
}

static void M_EndNameEntry(SCORES_BOARD *const board)
{
    board->state = SCORES_STATE_STATISTICS;
    board->frame = 0;
    M_Interrupt(board, M_LEAVE);
    M_CopyName(
        board->name, sizeof(board->name), board->named->name,
        sizeof(board->named->name));
    M_CopyName(
        board->last_name.name, sizeof(board->last_name.name), board->name,
        sizeof(board->name));
}

static void M_StartNameEntry(SCORES_BOARD *const board)
{
    board->shot = g_Session->run.shot_index;
    board->difficulty = g_Session->run.difficulty;
    M_Interrupt(board, (int16_t)(board->difficulty + 3));
    ANM_VM *const title = &board->text_sprites[0];
    Result_Log(
        Anm_RenderTextCentered(
            title, 0xffffff, 0, "%s", g_Strings[m_ShotNames[board->shot]]),
        LOG_LEVEL_WARNING);
    Anm_SetAlpha(title, 0xff);
    HIGH_SCORE *const entry = &board->entry;
    *entry = g_Progress->entry;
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
    entry->slowdown = Scores_GetSlowdown();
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

static CHAIN_STATUS M_UpdateNameEntry(SCORES_BOARD *const board)
{
    if (M_RecordsNoScore()) {
        board->state = SCORES_STATE_STATISTICS;
        board->frame = 0;
        Progress_RestoreSpellCards();
        return CHAIN_CONTINUE;
    }
    if (board->frame == 0) {
        M_StartNameEntry(board);
        if (board->state != SCORES_STATE_NAME_ENTRY) {
            return CHAIN_CONTINUE;
        }
    }
    if (board->frame < 10) {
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
        Sound_PlayEffect(SOUND_EFFECT_OK);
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

static void M_Leave(SCORES_BOARD *const board)
{
    board->frame = 0;
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    board->state = SCORES_STATE_LEAVE;
    M_Interrupt(board, M_LEAVE);
}

static void M_HighlightChoice(SCORES_BOARD *const board)
{
    ANM_VM *const yes = &board->sprites[M_CHOICE_SPRITE];
    ANM_VM *const no = &board->sprites[M_CHOICE_SPRITE + 1];
    const bool first = board->cursor == 0;
    yes->color = (yes->color & 0xff000000) | (first ? 0xff6060 : 0x606060);
    no->color = (no->color & 0xff000000) | (first ? 0x606060 : 0xff6060);
}

// Opens the name of the replay in slot replay_slot, from the start of the
// grid, or from its end mark once score.dat holds a last name.
static void M_OpenReplayName(SCORES_BOARD *const board)
{
    M_Interrupt(board, 0x11);
    board->sprites[board->replay_slot + SCORES_SLOT_SPRITE].pending_interrupt =
        0x10;
    board->state = SCORES_STATE_REPLAY_NAME;
}

static void M_ListSlots(SCORES_BOARD *const board)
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
        board->frame = 0;
        memcpy(
            board->replay_date, Saves_GetClock()->date,
            sizeof(board->replay_date));
        board->replay_score = g_Session->score.value;
        if (!board->slots[board->cursor].valid) {
            M_OpenReplayName(board);
        } else {
            M_Interrupt(board, 0xd);
            board->sprites[board->replay_slot + SCORES_SLOT_SPRITE]
                .pending_interrupt = 0x10;
            board->state = SCORES_STATE_REPLAY_OVERWRITE;
        }
        board->cursor = 0;
        board->char_index = board->name_entry_at_end ? M_ALPHABET_END : 0;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        board->state = SCORES_STATE_REPLAY_PROMPT;
        M_Interrupt(board, M_LEAVE);
        board->frame = 0;
    }
}

static void M_ChooseSlot(SCORES_BOARD *const board)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    board->state = SCORES_STATE_REPLAY_SLOTS;
    M_Interrupt(board, 0xc);
    board->frame = 0;
    M_ListSlots(board);
}

static void M_SaveReplay(const SCORES_BOARD *const board)
{
    size_t length = 0;
    while (length < sizeof(board->name) && board->name[length] != 0) {
        length++;
    }
    char *name = nullptr;
    if (!Result_Log(
            Cp932_Decode((const char *)board->name, length, &name),
            LOG_LEVEL_WARNING)) {
        name = Str_Dup("");
    }
    const REPLAY_SAVE_INFO info = {
        .name = name,
        .date = Saves_GetClock()->date,
        .slowdown = Scores_GetSlowdown(),
    };
    char *const path = Saves_GetSlotPath(board->replay_slot);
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

// Asks whether to save the replay, ten calcs after it opens, or says that
// the run cannot save one.
static void M_UpdateReplayPrompt(SCORES_BOARD *const board)
{
    if (board->frame == 10) {
        int16_t interrupt = 0xb;
        if (M_RecordsNoScore()) {
            interrupt = 0x13;
        } else if (g_Session->stats.continues_used != 0) {
            interrupt = 0xe;
        }
        for (int32_t i = M_DIFFICULTY_SPRITE; i < SCORES_SPRITE_COUNT; i++) {
            board->sprites[i].pending_interrupt = interrupt;
        }
        if (interrupt != 0xb) {
            board->state = SCORES_STATE_REPLAY_REFUSED;
        }
        board->cursor = 0;
    }
    M_HighlightChoice(board);
    if (board->frame < 12) {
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

static void M_UpdateReplayName(SCORES_BOARD *const board)
{
    if (board->frame < 30) {
        return;
    }
    M_MoveCharIndex(board);
    if (Buttons_IsRepeated(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        if (!M_TypeByte(board, board->name)) {
            M_SaveReplay(board);
            board->frame = 0;
            board->state = SCORES_STATE_LEAVE;
            M_Interrupt(board, M_LEAVE);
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

static void M_UpdateReplayOverwrite(SCORES_BOARD *const board)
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
            M_OpenReplayName(board);
        } else {
            M_ChooseSlot(board);
        }
    }
}

static CHAIN_STATUS M_UpdateReplaySaving(SCORES_BOARD *const board)
{
    switch (board->state) {
    case SCORES_STATE_REPLAY_PROMPT:
        M_UpdateReplayPrompt(board);
        break;
    case SCORES_STATE_REPLAY_REFUSED:
        if (board->frame >= 20
            && (Buttons_IsPressed(BUTTONS_MASK_ok)
                || Buttons_IsPressed(BUTTONS_MASK_cancel))) {
            M_Leave(board);
        }
        break;
    case SCORES_STATE_REPLAY_SLOTS:
        M_ListSlots(board);
        break;
    case SCORES_STATE_REPLAY_NAME:
        M_UpdateReplayName(board);
        break;
    case SCORES_STATE_REPLAY_OVERWRITE:
        M_UpdateReplayOverwrite(board);
        break;
    default:
        break;
    }
    return CHAIN_CONTINUE;
}

// Shows the run's statistics, and opens the replay prompt once they close.
static CHAIN_STATUS M_UpdateStatistics(SCORES_BOARD *const board)
{
    ANM_VM *const panel = &board->sprites[SCORES_STATISTICS_SPRITE];
    if (board->state == SCORES_STATE_STATISTICS) {
        if (board->frame <= 30) {
            panel->pending_interrupt = 0x12;
        }
        if (board->frame >= 90 && Buttons_IsPressed(BUTTONS_MASK_ok)) {
            panel->pending_interrupt = M_LEAVE;
            board->frame = 0;
            board->state = SCORES_STATE_STATISTICS_LEAVE;
        }
    } else if (board->frame >= 30) {
        board->frame = 9;
        board->state = SCORES_STATE_REPLAY_PROMPT;
    }
    return CHAIN_CONTINUE;
}

static void M_Quit(SCORES_BOARD *const board)
{
    M_SetState(board, SCORES_STATE_LEAVE);
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
}

static CHAIN_STATUS M_UpdateMenu(SCORES_BOARD *const board)
{
    if (board->state == SCORES_STATE_OPEN_MENU) {
        M_SetState(board, SCORES_STATE_MENU);
    }
    if (board->sub_state == 0 && board->sub_frames == 0) {
        M_Interrupt(board, M_HIDE);
    }
    if (!M_RunItems(board, &m_MenuItems)) {
        board->sub_frames++;
        return CHAIN_CONTINUE;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        if (board->cursor == M_QUIT_ITEM) {
            M_Quit(board);
            return CHAIN_CONTINUE;
        }
        board->cursor = M_QUIT_ITEM;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        M_HighlightItems(board, &m_MenuItems, M_SELECTED, M_UNSELECTED);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (board->cursor == M_QUIT_ITEM) {
            M_Quit(board);
            return CHAIN_CONTINUE;
        }
        static const SCORES_STATE next[M_QUIT_ITEM] = {
            SCORES_STATE_SCORE_DIFFICULTY,
            SCORES_STATE_SPELL_LIST,
            SCORES_STATE_PLAY_STATS_OPEN,
        };
        M_HighlightItems(board, &m_MenuItems, M_CHOSEN, M_HIDE);
        M_SetState(board, next[board->cursor]);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        return CHAIN_CONTINUE;
    }
    board->sub_frames++;
    return CHAIN_CONTINUE;
}

// Counts the button sequence that marks every stage cleared: four presses
// of right, one of left, two of cheat and three of quit, with focus or skip
// held. A later calc with focus or skip held applies it.
static void M_UpdateUnlock(SCORES_BOARD *const board)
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
    const uint16_t step = board->unlock_progress < 4 //
        ? BUTTONS_MASK_right
        : board->unlock_progress < 5 //
            ? BUTTONS_MASK_left
            : board->unlock_progress < 7 //
                ? BUTTONS_MASK_cheat
                : BUTTONS_MASK_quit;
    const uint16_t reset = BUTTONS_MASK_ok | BUTTONS_MASK_bomb
        | BUTTONS_MASK_menu | BUTTONS_MASK_quit | BUTTONS_MASK_unlock_end;
    if (Buttons_IsPressed(step)) {
        board->unlock_progress++;
    } else if (Buttons_IsPressed(reset)) {
        board->unlock_progress = 0;
    }
}

static CHAIN_STATUS M_UpdateScoreDifficulty(SCORES_BOARD *const board)
{
    if (board->sub_state == 0 && board->sub_frames == 0) {
        board->cursor = board->difficulty;
    }
    if (M_RunItems(board, &m_DifficultyItems)) {
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            M_SetState(board, SCORES_STATE_MENU);
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            board->difficulty = board->cursor;
            board->cursor = 0;
            return CHAIN_CONTINUE;
        }
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_HighlightItems(board, &m_DifficultyItems, M_CHOSEN, M_HIDE);
            board->difficulty = board->cursor;
            M_SetState(board, SCORES_STATE_SCORE_SHOT);
            board->cursor = 0;
            Sound_PlayEffect(SOUND_EFFECT_OK);
            return CHAIN_CONTINUE;
        }
    }
    M_UpdateUnlock(board);
    board->sub_frames++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateScoreShot(SCORES_BOARD *const board)
{
    if (board->sub_state == 0 && board->sub_frames == 0) {
        board->cursor = board->shot;
    }
    if (M_RunItems(board, &m_ShotItems)) {
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            M_SetState(board, SCORES_STATE_SCORE_DIFFICULTY);
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            board->shot = board->cursor;
            M_InterruptItems(board, &m_ShotItems, M_HIDE);
            return CHAIN_CONTINUE;
        }
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_HighlightItems(board, &m_ShotItems, M_CHOSEN, M_HIDE);
            board->sprites[SCORES_PANEL_SPRITE].pending_interrupt =
                M_SHOW_PANEL;
            board->shot = -1;
            M_SetState(board, SCORES_STATE_SCORES);
            Sound_PlayEffect(SOUND_EFFECT_OK);
            return CHAIN_CONTINUE;
        }
    }
    board->sub_frames++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateScores(SCORES_BOARD *const board)
{
    if (board->shot != board->cursor && board->frame == 10) {
        board->shot = board->cursor;
    }
    if (board->frame < 6) {
        return CHAIN_CONTINUE;
    }
    const int32_t previous = board->cursor;
    if (M_MoveCursorHorizontal(board, SCORE_SHOT_COUNT)) {
        board->frame = 0;
        board->sprites[SCORES_PANEL_SPRITE].pending_interrupt =
            (int16_t)(board->difficulty + 3);
        board->sprites[previous + M_SHOT_SPRITE].pending_interrupt =
            M_SHOT_LEFT;
        board->sprites[board->cursor + M_SHOT_SPRITE].pending_interrupt =
            M_SHOT_ENTERED;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        board->shot = board->cursor;
        M_SetState(board, SCORES_STATE_SCORE_SHOT);
        board->sprites[SCORES_PANEL_SPRITE].pending_interrupt = M_HIDE;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateSpellList(SCORES_BOARD *const board)
{
    if (board->sub_state == 0 && board->sub_frames == 0) {
        board->cursor = board->spell_list;
    }
    if (M_RunItems(board, &m_SpellListItems)) {
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            M_SetState(board, SCORES_STATE_MENU);
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            board->spell_list = board->cursor;
            board->cursor = 1;
            return CHAIN_CONTINUE;
        }
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_HighlightItems(board, &m_SpellListItems, M_CHOSEN, M_HIDE);
            board->spell_list = board->cursor;
            M_SetState(board, SCORES_STATE_SPELL_SHOT);
            Sound_PlayEffect(SOUND_EFFECT_OK);
            return CHAIN_CONTINUE;
        }
    }
    board->sub_frames++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateSpellShot(SCORES_BOARD *const board)
{
    if (board->sub_state == 0 && board->sub_frames == 0) {
        board->cursor = board->spell_shot;
    }
    if (M_RunItems(board, &m_SpellShotItems)) {
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            M_SetState(board, SCORES_STATE_SPELL_LIST);
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            board->spell_shot = board->cursor;
            M_InterruptItems(board, &m_SpellShotItems, M_HIDE);
            return CHAIN_CONTINUE;
        }
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_HighlightItems(board, &m_SpellShotItems, M_CHOSEN, M_HIDE);
            board->spell_shot = board->cursor;
            M_SetState(board, SCORES_STATE_SPELL_CARDS);
            Sound_PlayEffect(SOUND_EFFECT_OK);
            board->sprites[SCORES_PANEL_SPRITE].pending_interrupt =
                M_SHOW_PANEL;
            board->cursor = 0;
            board->spell_page = -1;
            return CHAIN_CONTINUE;
        }
    }
    board->sub_frames++;
    return CHAIN_CONTINUE;
}

// Renders the name of the spell card in a row: its name once a game met
// it, else marks.
static void M_RenderSpellName(ANM_VM *const vm, const int32_t card)
{
    const SPELL_CARD_HISTORY *const history = &g_Progress->spell_cards[card];
    if (history->attempts[SCORE_ALL_SHOTS] == 0) {
        Result_Log(
            Anm_RenderText(
                vm, 0xffffff, 0, "%s",
                g_Strings[STRING_RESULT_UNKNOWN_SPELL_CARD]),
            LOG_LEVEL_WARNING);
        return;
    }
    const uint8_t *const end = memchr(history->name, 0, sizeof(history->name));
    const size_t size = sizeof(history->name);
    const size_t length = end != nullptr ? (size_t)(end - history->name) : size;
    char *name = nullptr;
    if (Result_Log(
            Cp932_DecodeText((const char *)history->name, length, &name),
            LOG_LEVEL_WARNING)) {
        // Hides the translator note at each card that shows its name.
        Note_Remove();
        Result_Log(
            Anm_RenderText(
                vm, 0xffffff, 0, "%s", EngineConfig_GetSpellName(card, name)),
            LOG_LEVEL_WARNING);
        Mem_Free(name);
    }
}

static void M_RenderSpellCards(SCORES_BOARD *const board)
{
    const int32_t total = board->spell_list_sizes[board->spell_list];
    const int32_t first = board->spell_page * SCORES_SPELL_PAGE_SIZE;
    for (int32_t i = first; i < first + SCORES_SPELL_PAGE_SIZE && i < total;
         i++) {
        ANM_VM *const vm = &board->text_sprites[i % SCORES_SPELL_PAGE_SIZE];
        M_RenderSpellName(vm, board->spell_lists[board->spell_list][i]);
        Anm_SetAlpha(vm, 0xff);
    }
    ANM_VM *const header = &board->text_sprites[SCORES_SPELL_HEADER_TEXT];
    const int32_t captured =
        board->captured_counts[board->spell_list][board->spell_shot];
    Result_Log(
        Anm_RenderText(
            header, 0xffffff, 0, g_Strings[STRING_RESULT_SPELL_HEADER],
            captured, total),
        LOG_LEVEL_WARNING);
    Anm_SetAlpha(header, 0xff);
}

static CHAIN_STATUS M_UpdateSpellCards(SCORES_BOARD *const board)
{
    if (board->leaving_spell_cards && board->frame >= 10) {
        M_SetState(board, SCORES_STATE_SPELL_SHOT);
    }
    const int32_t total = board->spell_list_sizes[board->spell_list];
    const bool changed = board->spell_page != board->cursor
        || board->shown_spell_shot != board->spell_shot;
    if (changed && board->frame == 10) {
        board->spell_page = board->cursor;
        board->shown_spell_shot = board->spell_shot;
        M_RenderSpellCards(board);
    }
    if (board->frame < 6) {
        return CHAIN_CONTINUE;
    }
    if (M_MoveCursorHorizontal(board, (total + 9) / SCORES_SPELL_PAGE_SIZE)) {
        board->frame = 0;
        board->sprites[SCORES_PANEL_SPRITE].pending_interrupt = 10;
    } else if (M_MoveVertical(&board->spell_shot, SCORE_SHOT_SLOT_COUNT) != 0) {
        board->frame = 0;
        board->spell_rows_sliding = true;
        board->sprites[board->shown_spell_shot + M_SPELL_SHOT_SPRITE]
            .pending_interrupt = M_SHOT_LEFT;
        board->sprites[board->spell_shot + M_SPELL_SHOT_SPRITE]
            .pending_interrupt = M_SHOT_ENTERED;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        board->leaving_spell_cards = true;
        board->frame = 0;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        board->sprites[SCORES_PANEL_SPRITE].pending_interrupt = M_HIDE;
    }
    return CHAIN_CONTINUE;
}

// Renders a row of counts by difficulty, then total.
static void M_RenderCounts(
    ANM_VM *const vm, const char *const format,
    const int32_t counts[PLAY_STATS_DIFFICULTY_COUNT], const int32_t total)
{
    Result_Log(
        Anm_RenderText(
            vm, 0xffffff, 0, format, counts[0], counts[1], counts[2], counts[3],
            counts[4], total),
        LOG_LEVEL_WARNING);
}

static void M_RenderRunTime(SCORES_BOARD *const board)
{
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    M_RenderText(
        &board->text_sprites[0], g_Strings[STRING_STATS_RUN_TIME],
        (int32_t)stats->run_hours, (int32_t)stats->run_minutes,
        (int32_t)stats->run_seconds);
}

static void M_RenderPlayStats(SCORES_BOARD *const board)
{
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    const PLAY_COUNTS *const counts = stats->counts;
    VEC3 pos = { 56.0f, 64.0f, 0.0f };
    ANM_VM *vm = &board->text_sprites[0];
    vm->pos = pos;
    Progress_AddRunTime();
    M_RenderRunTime(board);
    Progress_AddRunTime();
    board->shown_run_seconds = (uint8_t)stats->run_seconds;
    vm++;
    pos.y += 17.0f;
    vm->pos = pos;
    M_RenderText(
        vm, g_Strings[STRING_STATS_PLAY_TIME], (int32_t)stats->play_hours,
        (int32_t)stats->play_minutes, (int32_t)stats->play_seconds);
    vm++;
    pos.y += 17.0f;
    vm->pos = pos;
    Result_Log(
        Anm_RenderText(
            vm, 0xffffff, 0, "%s", g_Strings[STRING_STATS_PLAYS_HEADER]),
        LOG_LEVEL_WARNING);
    for (int32_t i = 0; i < SCORE_SHOT_SLOT_COUNT; i++) {
        vm++;
        pos.y += 17.0f;
        vm->pos = pos;
        // The rows count the plays of each shot, then those of every shot.
        const int32_t column = i < SCORE_SHOT_COUNT ? i + 1 : 0;
        Result_Log(
            Anm_RenderText(
                vm, 0xffffff, 0, g_Strings[STRING_STATS_PLAYS],
                g_Strings[m_ShotNames[i]], counts[0].plays[column],
                counts[1].plays[column], counts[2].plays[column],
                counts[3].plays[column], counts[4].plays[column],
                counts[6].plays[column]),
            LOG_LEVEL_WARNING);
    }
    int32_t clears[PLAY_STATS_DIFFICULTY_COUNT] = {};
    int32_t continues[PLAY_STATS_DIFFICULTY_COUNT] = {};
    int32_t practices[PLAY_STATS_DIFFICULTY_COUNT] = {};
    for (int32_t d = 0; d < PLAY_STATS_DIFFICULTY_COUNT; d++) {
        clears[d] = counts[d].clears;
        continues[d] = counts[d].continues;
        practices[d] = counts[d].practices;
    }
    vm++;
    pos.y += 34.0f;
    vm->pos = pos;
    M_RenderCounts(vm, g_Strings[STRING_STATS_CLEARS], clears, clears[6]);
    vm++;
    pos.y += 17.0f;
    vm->pos = pos;
    // The total is that of difficulty 5, as the original shows it.
    M_RenderCounts(
        vm, g_Strings[STRING_STATS_CONTINUES], continues, continues[5]);
    vm++;
    pos.y += 17.0f;
    vm->pos = pos;
    M_RenderCounts(
        vm, g_Strings[STRING_STATS_PRACTICES], practices, practices[6]);
    vm++;
    pos.y += 17.0f;
    vm->pos = pos;
}

static void M_FadeStats(SCORES_BOARD *const board, const uint8_t alpha)
{
    for (int32_t i = 0; i < SCORES_STATS_TEXT_COUNT; i++) {
        Anm_SetAlpha(&board->text_sprites[i], alpha);
    }
}

// Opens the menu in the same calc once the play statistics have closed.
static CHAIN_STATUS M_UpdatePlayStats(SCORES_BOARD *const board)
{
    switch (board->state) {
    case SCORES_STATE_PLAY_STATS_OPEN:
        if (board->frame == 1) {
            M_RenderPlayStats(board);
        }
        if (board->frame < 40) {
            M_FadeStats(board, (uint8_t)(board->frame * 0xff / 40));
        } else {
            board->state = SCORES_STATE_PLAY_STATS;
        }
        break;
    case SCORES_STATE_PLAY_STATS:
        if (board->frame % 60 == 0) {
            Progress_AddRunTime();
            const uint32_t seconds = g_Progress->play_stats.run_seconds;
            if (seconds != board->shown_run_seconds) {
                M_RenderRunTime(board);
                board->shown_run_seconds = (uint8_t)seconds;
            }
        }
        if (Buttons_IsPressed(
                BUTTONS_MASK_ok | BUTTONS_MASK_bomb | BUTTONS_MASK_menu)) {
            board->state = SCORES_STATE_PLAY_STATS_CLOSE;
            board->frame = 0;
        }
        break;
    default:
        if (board->frame < 20) {
            M_FadeStats(board, (uint8_t)(0xff - board->frame * 0xff / 20));
        } else {
            M_SetState(board, SCORES_STATE_MENU);
            return M_UpdateMenu(board);
        }
        break;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateLeave(SCORES_BOARD *const board)
{
    if (board->frame == 1) {
        Loading_Start((VEC3) { 500.0f, 440.0f, 0.0f });
        M_Interrupt(board, M_LEAVE);
    }
    if (board->frame < 20) {
        return CHAIN_CONTINUE;
    }
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_REMOVE;
}

static const M_PAGE_STRATEGY m_MenuPage = { .update = M_UpdateMenu };

static const M_PAGE_STRATEGY m_LeavePage = { .update = M_UpdateLeave };

static const M_PAGE_STRATEGY m_ScoreDifficultyPage = {
    .update = M_UpdateScoreDifficulty,
};

static const M_PAGE_STRATEGY m_ScoreShotPage = { .update = M_UpdateScoreShot };

static const M_PAGE_STRATEGY m_ScoresPage = { .update = M_UpdateScores };

static const M_PAGE_STRATEGY m_SpellListPage = { .update = M_UpdateSpellList };

static const M_PAGE_STRATEGY m_SpellShotPage = { .update = M_UpdateSpellShot };

static const M_PAGE_STRATEGY m_SpellCardsPage = {
    .update = M_UpdateSpellCards,
};

static const M_PAGE_STRATEGY m_NameEntryPage = { .update = M_UpdateNameEntry };

static const M_PAGE_STRATEGY m_ReplaySavingPage = {
    .update = M_UpdateReplaySaving,
};

static const M_PAGE_STRATEGY m_StatisticsPage = {
    .update = M_UpdateStatistics,
};

static const M_PAGE_STRATEGY m_PlayStatsPage = { .update = M_UpdatePlayStats };

static const M_PAGE_STRATEGY *const m_Pages[] = {
    [SCORES_STATE_OPEN_MENU] = &m_MenuPage,
    [SCORES_STATE_MENU] = &m_MenuPage,
    [SCORES_STATE_LEAVE] = &m_LeavePage,
    [SCORES_STATE_SCORE_DIFFICULTY] = &m_ScoreDifficultyPage,
    [SCORES_STATE_SCORE_SHOT] = &m_ScoreShotPage,
    [SCORES_STATE_SCORES] = &m_ScoresPage,
    [SCORES_STATE_SPELL_LIST] = &m_SpellListPage,
    [SCORES_STATE_SPELL_SHOT] = &m_SpellShotPage,
    [SCORES_STATE_SPELL_CARDS] = &m_SpellCardsPage,
    [SCORES_STATE_NAME_ENTRY] = &m_NameEntryPage,
    [SCORES_STATE_REPLAY_PROMPT] = &m_ReplaySavingPage,
    [SCORES_STATE_REPLAY_REFUSED] = &m_ReplaySavingPage,
    [SCORES_STATE_REPLAY_SLOTS] = &m_ReplaySavingPage,
    [SCORES_STATE_REPLAY_NAME] = &m_ReplaySavingPage,
    [SCORES_STATE_REPLAY_OVERWRITE] = &m_ReplaySavingPage,
    [SCORES_STATE_STATISTICS] = &m_StatisticsPage,
    [SCORES_STATE_STATISTICS_LEAVE] = &m_StatisticsPage,
    [SCORES_STATE_PLAY_STATS_OPEN] = &m_PlayStatsPage,
    [SCORES_STATE_PLAY_STATS] = &m_PlayStatsPage,
    [SCORES_STATE_PLAY_STATS_CLOSE] = &m_PlayStatsPage,
};

static CHAIN_STATUS M_Update(void)
{
    SCORES_BOARD *const board = &m_Board;
    if (m_Pages[board->state]->update(board) == CHAIN_REMOVE) {
        return CHAIN_REMOVE;
    }
    for (int32_t i = 0; i < SCORES_SPRITE_COUNT; i++) {
        Anm_Step(&board->sprites[i]);
    }
    board->frame++;
    if (board->frame >= 20) {
        board->spell_rows_sliding = false;
    }
    return CHAIN_CONTINUE;
}

static void M_InitText(ANM_VM *const vm, const int32_t sprite)
{
    Anm_ClearVm(vm);
    Anm_ResetVm(vm);
    Anm_SetSprite(vm, sprite);
    vm->anchor = 3;
    vm->font_width = 15;
    vm->font_height = 15;
}

static RESULT M_LoadGraphics(SCORES_BOARD *const board)
{
    MUST(Anm_LoadSurface(0, "result/result.jpg"));
    MUST(Anm_Load(M_ANM_SLOT, "result00.anm", M_FIRST_SPRITE));
    MUST(Anm_Load(M_TEXT_ANM_SLOT, "resulttext.anm", M_FIRST_TEXT_SPRITE));
    for (int32_t i = 0; i < SCORES_SPRITE_COUNT; i++) {
        Anm_ClearVm(&board->sprites[i]);
        Anm_StartScript(&board->sprites[i], M_FIRST_SPRITE + i);
    }
    Anm_ClearVm(&board->divider);
    Anm_ResetVm(&board->divider);
    Anm_SetSprite(&board->divider, M_FIRST_SPRITE + M_DIVIDER_SPRITE);
    for (int32_t i = 0; i < M_TEXT_ANM_SPRITE_COUNT; i++) {
        M_InitText(&board->text_sprites[i], M_FIRST_GAME_TEXT_SPRITE + i);
        M_InitText(
            &board->text_sprites[M_TEXT_ANM_SPRITE_COUNT + i],
            M_FIRST_TEXT_SPRITE + 2 + i);
    }
    return OK;
}

// Fills the lists of spell cards: by difficulty, in order, then every
// card.
static void M_ListSpellCards(SCORES_BOARD *const board)
{
    for (int32_t card = 0; card < SPELL_CARD_COUNT; card++) {
        const int32_t list = Progress_GetSpellCardDifficulty(card);
        if (list < M_ALL_SPELL_CARDS) {
            board->spell_lists[list][board->spell_list_sizes[list]++] =
                (int16_t)card;
        }
        board->spell_lists[M_ALL_SPELL_CARDS][card] = (int16_t)card;
    }
    board->spell_list_sizes[M_ALL_SPELL_CARDS] = SPELL_CARD_COUNT;
}

// Counts the spell cards of each list that each shot and every shot
// captured, in a game or in spell card practice.
static void M_CountCaptures(SCORES_BOARD *const board)
{
    for (int32_t list = 0; list < SCORES_SPELL_LIST_COUNT; list++) {
        for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
            int32_t count = 0;
            for (int32_t i = 0; i < board->spell_list_sizes[list]; i++) {
                const int32_t card = board->spell_lists[list][i];
                const SPELL_CARD_HISTORY *const history =
                    &g_Progress->spell_cards[card];
                const bool captured = history->captures[shot] != 0
                    || history->practice_captures[shot] != 0;
                if (history->header.magic == SPELL_CARD_MAGIC
                    && history->header.version == 3 && captured) {
                    count++;
                }
            }
            board->captured_counts[list][shot] = count;
        }
    }
}

// Keeps the practice score of the stage, as a practice that ends does.
static RESULT M_KeepPracticeScore(void)
{
    const int32_t stage = g_Session->run.stage;
    const int32_t difficulty = g_Session->run.difficulty;
    FAIL_IF(
        stage < 0 || stage >= SCORE_STAGE_COUNT || difficulty < 0
            || difficulty >= SCORE_DIFFICULTY_COUNT,
        "no practice score for stage %d, difficulty %d", stage, difficulty);
    Progress_KeepPracticeScore(
        g_Session->run.shot_index, stage, difficulty, g_Session->score.value);
    return OK;
}

static RESULT M_Begin(const bool entry)
{
    SCORES_BOARD *const board = &m_Board;
    memset(board, 0, sizeof(*board));
    ScreenEffect_StopFor(0);
    MUST(M_LoadGraphics(board));
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadHighScoreLists(file, board->scores);
    board->name_entry_at_end = Saves_LoadLastName(file, &board->last_name);
    board->score_loaded = true;
    if (!entry) {
        Progress_Load();
    } else if (!g_Session->run.in_practice) {
        board->state = SCORES_STATE_NAME_ENTRY;
    } else {
        if (!g_Session->run.in_spell_card_practice) {
            MUST(M_KeepPracticeScore());
        }
        board->state = SCORES_STATE_REPLAY_PROMPT;
        M_CopyName(
            board->name, sizeof(board->name), board->last_name.name,
            sizeof(board->last_name.name));
        if (M_RecordsNoScore()) {
            Progress_RestoreSpellCards();
        }
    }
    M_ListSpellCards(board);
    M_CountCaptures(board);
    board->spell_list = M_ALL_SPELL_CARDS;
    board->spell_shot = SCORE_ALL_SHOTS;
    board->shown_spell_shot = SCORE_ALL_SHOTS;
    Progress_SumTotals();
    board->difficulty = DIFFICULTY_NORMAL;
    return OK;
}

static void M_End(const SCENE to)
{
    SCORES_BOARD *const board = &m_Board;
    if (board->score_loaded) {
        Progress_SaveHighScoreLists(board->scores, &board->last_name);
    }
    board->score_loaded = false;
    Anm_Free(M_ANM_SLOT);
    Anm_Free(M_TEXT_ANM_SLOT);
    Anm_FreeSurface(0);
}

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
    .draw = Scores_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_BeginEntry,
    .update = M_Update,
    .draw = Scores_Draw,
    .end = M_EndEntry,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

float Scores_GetSlowdown(void)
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

int32_t Scores_GetNamePosition(void)
{
    const int32_t last = SCORES_NAME_LENGTH - 1;
    return m_Board.cursor > last ? last : m_Board.cursor;
}
