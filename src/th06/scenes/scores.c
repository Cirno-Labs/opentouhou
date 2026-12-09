#include "th06/scenes/scores.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/playfield.h"
#include "th06/progress.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "stg/chain.h"
#include "stg/note.h"
#include "stg/translation.h"

#include <string.h>

#define M_CALC_PRIORITY 13
#define M_DRAW_PRIORITY 12
#define M_SPRITE_COUNT 0x26
#define M_TEXT_SPRITE_COUNT 0x10
#define M_FIRST_SCRIPT 0x100
#define M_FIRST_TEXT_SPRITE 0x708
#define M_SLOT_SPRITE 0x16
#define M_ALPHABET_SIZE 0x60
#define M_ALPHABET_SPACE 0x5e
#define M_ALPHABET_END 0x5f
#define M_NAME_LENGTH 8
#define M_CLEAR_STAGE 99
#define M_SPELL_PAGE_SIZE 10
#define M_CAPTURE_OFFSET 368.0f
// Moves the capture rates of base_tsa right, past its longest spell card
// name.
#define M_BASE_TSA_CAPTURE_OFFSET 472.0f

typedef enum {
    M_STATE_OPEN_MENU = 0,
    M_STATE_MENU = 1,
    M_STATE_LEAVE = 2,
    M_STATE_SCORES_EASY = 3,
    M_STATE_SCORES_NORMAL = 4,
    M_STATE_SCORES_HARD = 5,
    M_STATE_SCORES_LUNATIC = 6,
    M_STATE_SCORES_EXTRA = 7,
    M_STATE_SPELL_CARDS = 8,
    M_STATE_NAME_ENTRY = 9,
    M_STATE_REPLAY_PROMPT = 10,
    M_STATE_REPLAY_REFUSED = 11,
    M_STATE_REPLAY_SLOTS = 12,
    M_STATE_REPLAY_NAME = 13,
    M_STATE_REPLAY_OVERWRITE = 14,
    M_STATE_STATISTICS = 15,
    M_STATE_STATISTICS_LEAVE = 16,
    M_STATE_PRACTICE = 17,
} M_STATE;

typedef struct {
    bool score_loaded;
    int32_t frame;
    M_STATE state;
    int32_t list_state;
    int32_t cursor;
    int32_t saved_cursor;
    int32_t saved_spell_page;
    int32_t replay_slot;
    int32_t char_index;
    int32_t character;
    int32_t spell_page;
    int32_t difficulty;
    int32_t cheat_progress;
    uint8_t name[12];
    ANM_VM sprites[M_SPRITE_COUNT];
    ANM_VM text_sprites[M_TEXT_SPRITE_COUNT];
    HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
    // Points at the entry being named in its list, or at entry when it
    // ranks below the tenth.
    HIGH_SCORE *named;
    HIGH_SCORE entry;
    SAVED_REPLAY slots[SAVED_REPLAY_SLOT_COUNT];
    char replay_date[9];
    uint32_t replay_score;
} M_BOARD;

// Runs one page of the board, for each state that the page spans.
typedef struct {
    // Runs the calc of the state. CHAIN_REMOVE leaves the board before the
    // sprites step.
    CHAIN_STATUS (*update)(M_BOARD *board);
} M_PAGE_STRATEGY;

// Holds the glyphs of the name entry grid, 16 to a row, as CP932 bytes.
// The last two cells stand for a space and for the end of the name.
static const uint8_t m_NameAlphabet[M_ALPHABET_SIZE + 1] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ.,:;\xa5@abcdefghijklmnopqrstuvwxyz+-/*=%"
    "0123456789(){}[]<>#!?'\"$      --";

static const STRING m_ShotNames[4] = {
    STRING_SHOT_NAME_REIMU_A,
    STRING_SHOT_NAME_REIMU_B,
    STRING_SHOT_NAME_MARISA_A,
    STRING_SHOT_NAME_MARISA_B,
};

static const STRING m_ShotTypeNames[4] = {
    STRING_SHOT_TYPE_REIMU_A,
    STRING_SHOT_TYPE_REIMU_B,
    STRING_SHOT_TYPE_MARISA_A,
    STRING_SHOT_TYPE_MARISA_B,
};

static const STRING m_DifficultyNames[5] = {
    STRING_RESULT_DIFFICULTY_EASY,  STRING_RESULT_DIFFICULTY_NORMAL,
    STRING_RESULT_DIFFICULTY_HARD,  STRING_RESULT_DIFFICULTY_LUNATIC,
    STRING_RESULT_DIFFICULTY_EXTRA,
};

static M_BOARD m_Board;

static void M_Interrupt(M_BOARD *const board, const int16_t interrupt)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        board->sprites[i].pending_interrupt = interrupt;
    }
}

// Renders the names of the two shot types of the character, centered, or
// at the left of their rows with base_tsa, as its executable patches do.
static void M_RenderShotNames(M_BOARD *const board)
{
    for (int32_t i = 0; i < 2; i++) {
        ANM_VM *const vm = &board->text_sprites[i];
        const char *const name =
            g_Strings[m_ShotNames[board->character * 2 + i]];
        Result_Log(
            Translation_HasBaseTsa()
                ? Anm_RenderText(vm, 0xffffff, 0, "%s", name)
                : Anm_RenderTextCentered(vm, 0xffffff, 0, "%s", name),
            LOG_LEVEL_WARNING);
    }
}

static void M_MoveCursorVertical(M_BOARD *const board, const int32_t count)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        board->cursor--;
        if (board->cursor < 0) {
            board->cursor += count;
        }
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        board->cursor++;
        if (board->cursor >= count) {
            board->cursor -= count;
        }
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
}

// Returns whether the cursor moved. Left takes precedence over right.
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

// Moves the cursor back and writes a space where the cursor was, as the
// original does. The byte before the cursor therefore stays until a new
// byte replaces it, except at the end of the name, where the last byte is
// cleared.
static void M_EraseNameByte(M_BOARD *const board, uint8_t *const name)
{
    const int32_t position = M_NamePosition(board);
    if (board->cursor > 0) {
        board->cursor--;
        name[position] = ' ';
    }
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
}

static void M_EndNameEntry(M_BOARD *const board)
{
    board->state = M_STATE_STATISTICS;
    board->frame = 0;
    M_Interrupt(board, 2);
    memcpy(board->name, board->named->name, sizeof(board->named->name));
}

static void M_StartNameEntry(M_BOARD *const board)
{
    board->character = g_Session->run.character;
    board->difficulty = g_Session->run.difficulty;
    M_Interrupt(board, (int16_t)(board->difficulty + 3));
    M_RenderShotNames(board);
    if (g_Session->run.shot_type != SHOT_TYPE_A) {
        board->text_sprites[0].color = COLOR_ARGB(0x80, 0xff, 0xff, 0xff);
    }
    if (g_Session->run.shot_type != SHOT_TYPE_B) {
        board->text_sprites[1].color = COLOR_ARGB(0x80, 0xff, 0xff, 0xff);
    }
    const int32_t shot = board->character * 2 + g_Session->run.shot_type;
    board->entry = (HIGH_SCORE) {
        .magic = HIGH_SCORE_MAGIC,
        .is_new = true,
        .score = g_Session->score.value,
        .shot = (uint8_t)shot,
        .difficulty = (uint8_t)board->difficulty,
        .stage = g_Session->run.game_cleared //
            ? M_CLEAR_STAGE
            : (uint8_t)g_Session->run.stage,
    };
    memcpy(board->entry.name, "        ", sizeof(board->entry.name));
    HIGH_SCORE_LIST *const list = &board->lists[board->difficulty][shot];
    const int32_t rank = Saves_InsertHighScore(list, &board->entry);
    if (rank >= HIGH_SCORE_LIST_SIZE) {
        board->named = &board->entry;
        M_EndNameEntry(board);
        return;
    }
    board->named = &list->entries[rank];
    board->cursor = 0;
    board->name[0] = 0;
}

static CHAIN_STATUS M_UpdateNameEntry(M_BOARD *const board)
{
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
        if (board->char_index == M_ALPHABET_END) {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            M_EndNameEntry(board);
            return CHAIN_CONTINUE;
        }
        name[M_NamePosition(board)] = board->char_index < M_ALPHABET_SPACE
            ? m_NameAlphabet[board->char_index]
            : ' ';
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
    ANM_VM *const yes = &board->sprites[0x10];
    ANM_VM *const no = &board->sprites[0x11];
    const bool first = board->cursor == 0;
    yes->color = (yes->color & 0xff000000) | (first ? 0xff6060 : 0x606060);
    no->color = (no->color & 0xff000000) | (first ? 0x606060 : 0xff6060);
}

static bool M_SlotIsUsed(const M_BOARD *const board, const int32_t slot)
{
    return board->slots[slot].valid;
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
    M_MoveCursorVertical(board, SAVED_REPLAY_SLOT_COUNT);
    board->replay_slot = board->cursor;
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        board->replay_slot = board->cursor;
        board->frame = 0;
        memcpy(
            board->replay_date, Saves_GetClock()->date,
            sizeof(board->replay_date));
        board->replay_score = g_Session->score.value;
        const bool used = M_SlotIsUsed(board, board->cursor);
        M_Interrupt(board, used ? 0xb : 0xf);
        board->sprites[board->replay_slot + M_SLOT_SPRITE].pending_interrupt =
            0xe;
        board->state = used ? M_STATE_REPLAY_OVERWRITE : M_STATE_REPLAY_NAME;
        board->cursor = 0;
        board->char_index = 0;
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
    M_Interrupt(board, 10);
    board->frame = 0;
    M_ListSlots(board);
}

static void M_SaveReplay(M_BOARD *const board)
{
    size_t length = 0;
    while (length < sizeof(board->name) && board->name[length] != 0) {
        length++;
    }
    char *name;
    if (!Result_Log(
            Cp932_Decode((const char *)board->name, length, &name),
            LOG_LEVEL_WARNING)) {
        return;
    }
    const SAVES_CLOCK *const clock = Saves_GetClock();
    const REPLAY_SAVE_INFO info = {
        .name = name,
        .date = clock->date,
        .achieved_frames = clock->achieved_frames,
        .expected_frames = clock->expected_frames,
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const bool saved =
        Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_WARNING);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    if (saved && size != 0) {
        char *const path = Saves_GetSlotPath(board->replay_slot);
        Saves_PutReplayFile(path, data, size);
        Mem_Free(path);
    } else if (data != nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    Mem_Free(name);
}

static void M_UpdateReplayPrompt(M_BOARD *const board)
{
    if (board->frame == 60) {
        // Continued games cannot be saved. The original also refuses a
        // game speed below full speed, which the port never runs at.
        const int16_t interrupt =
            g_Session->stats.continues_used != 0 || Saves_RefusesReplays() //
            ? 0xc
            : 9;
        // The original starts at the second sprite and runs one past the
        // last, onto the first text sprite, which never runs a script.
        for (int32_t i = 1; i < M_SPRITE_COUNT; i++) {
            board->sprites[i].pending_interrupt = interrupt;
        }
        board->text_sprites[0].pending_interrupt = interrupt;
        if (interrupt != 9) {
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
        const int32_t position = M_NamePosition(board);
        if (board->char_index < M_ALPHABET_SPACE) {
            board->name[position] = m_NameAlphabet[board->char_index];
        } else if (board->char_index == M_ALPHABET_SPACE) {
            board->name[position] = ' ';
        } else {
            M_SaveReplay(board);
            board->frame = 0;
            board->state = M_STATE_LEAVE;
            M_Interrupt(board, 2);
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
            M_Interrupt(board, 0xf);
            board->sprites[board->replay_slot + M_SLOT_SPRITE]
                .pending_interrupt = 0xe;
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
    ANM_VM *const panel = &board->sprites[0x25];
    if (board->state == M_STATE_STATISTICS) {
        if (board->frame <= 30) {
            panel->pending_interrupt = 0x10;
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

static void M_HighlightMenu(M_BOARD *const board)
{
    for (int32_t i = 0; i <= 6; i++) {
        ANM_VM *const sprite = &board->sprites[1 + i];
        if (i == board->cursor) {
            sprite->color = COLOR_WHITE;
            sprite->pos_offset = (VEC3) { -4.0f, -4.0f, 0.0f };
        } else {
            sprite->color = COLOR_ARGB(0xb0, 0xff, 0xff, 0xff);
            sprite->pos_offset = (VEC3) {};
        }
    }
}

static void M_OpenMenu(M_BOARD *const board)
{
    if (board->frame == 0) {
        M_Interrupt(board, 1);
        for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
            board->sprites[i].color_op = true;
        }
        M_HighlightMenu(board);
    }
}

static void M_UpdateMenu(M_BOARD *const board)
{
    M_MoveCursorVertical(board, 7);
    M_HighlightMenu(board);
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        switch (board->cursor) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
            M_Interrupt(board, (int16_t)(board->cursor + 3));
            board->difficulty = board->cursor;
            board->state = (M_STATE)(board->cursor + 3);
            board->list_state = board->state;
            board->frame = 0;
            board->cursor = board->saved_cursor;
            board->character = -1;
            board->spell_page = -1;
            break;
        case 5:
            M_Interrupt(board, (int16_t)(board->cursor + 3));
            board->difficulty = board->cursor;
            board->state = M_STATE_SPELL_CARDS;
            board->list_state = board->state;
            board->frame = 0;
            board->character = -1;
            board->cursor = board->saved_spell_page;
            board->spell_page = -1;
            break;
        case 6:
            M_Interrupt(board, 2);
            board->state = M_STATE_LEAVE;
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            break;
        default:
            break;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        board->cursor = 6;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
}

static void M_ReturnToMenu(M_BOARD *const board, int32_t *const saved)
{
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    board->state = M_STATE_OPEN_MENU;
    board->frame = 1;
    M_Interrupt(board, 1);
    *saved = board->cursor;
    board->cursor = board->difficulty;
}

// Counts the button sequence that marks every stage cleared: five presses
// of unlock_start, two of quit and three of unlock_end, with focus or skip
// held. The next calc applies it.
static void M_UpdateUnlock(M_BOARD *const board)
{
    if ((g_Buttons->word & (BUTTONS_MASK_focus | BUTTONS_MASK_skip)) == 0) {
        board->cheat_progress = 0;
        return;
    }
    if (board->cheat_progress >= 10) {
        Progress_ClearAllStages();
        board->cheat_progress = 0;
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        return;
    }
    const uint16_t step = board->cheat_progress < 5 //
        ? 0x800
        : board->cheat_progress < 7 //
            ? 0x200
            : 0x400;
    if (Buttons_IsPressed(step)) {
        board->cheat_progress++;
    } else if (
        Buttons_IsPressed(
            BUTTONS_MASK_ok | BUTTONS_MASK_bomb | BUTTONS_MASK_menu
            | BUTTONS_MASK_quit | BUTTONS_MASK_unlock_end)) {
        board->cheat_progress = 0;
    }
}

static CHAIN_STATUS M_UpdateScores(M_BOARD *const board)
{
    // The original counts the unlock sequence on the Extra page only.
    if (board->state == M_STATE_SCORES_EXTRA) {
        M_UpdateUnlock(board);
    }
    if (board->character != board->cursor && board->frame == 20) {
        board->character = board->cursor;
        M_RenderShotNames(board);
    }
    if (board->frame < 30) {
        return CHAIN_CONTINUE;
    }
    if (M_MoveCursorHorizontal(board, 2)) {
        board->frame = 0;
        M_Interrupt(board, (int16_t)(board->difficulty + 3));
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_ReturnToMenu(board, &board->saved_cursor);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateSpellCards(M_BOARD *const board)
{
    if (board->spell_page != board->cursor && board->frame == 20) {
        board->spell_page = board->cursor;
        const int32_t first = board->spell_page * M_SPELL_PAGE_SIZE;
        for (int32_t i = first; i < first + M_SPELL_PAGE_SIZE; i++) {
            if (i >= SPELL_CARD_COUNT) {
                break;
            }
            const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[i];
            // Hides the translator note, as base_tsa's hook of the spell
            // card name does for each card that shows its name.
            if (card->attempts != 0) {
                Note_Remove();
            }
            Result_Log(
                Anm_RenderText(
                    &board->text_sprites[i % M_SPELL_PAGE_SIZE], 0xffffff, 0,
                    "%s",
                    card->attempts == 0
                        ? g_Strings[STRING_RESULT_UNKNOWN_SPELL_CARD]
                        : Translation_GetSpellName(i, card->name)),
                LOG_LEVEL_WARNING);
        }
    }
    if (board->frame < 30) {
        return CHAIN_CONTINUE;
    }
    if (M_MoveCursorHorizontal(board, 7)) {
        board->frame = 0;
        M_Interrupt(board, (int16_t)(board->difficulty + 3));
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_ReturnToMenu(board, &board->saved_spell_page);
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

static CHAIN_STATUS M_UpdatePractice(M_BOARD *const board)
{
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

static const M_PAGE_STRATEGY m_PracticePage = {
    .update = M_UpdatePractice,
};

static const M_PAGE_STRATEGY *const m_Pages[] = {
    [M_STATE_OPEN_MENU] = &m_MenuPage,
    [M_STATE_MENU] = &m_MenuPage,
    [M_STATE_LEAVE] = &m_LeavePage,
    [M_STATE_SCORES_EASY] = &m_ScoresPage,
    [M_STATE_SCORES_NORMAL] = &m_ScoresPage,
    [M_STATE_SCORES_HARD] = &m_ScoresPage,
    [M_STATE_SCORES_LUNATIC] = &m_ScoresPage,
    [M_STATE_SCORES_EXTRA] = &m_ScoresPage,
    [M_STATE_SPELL_CARDS] = &m_SpellCardsPage,
    [M_STATE_NAME_ENTRY] = &m_NameEntryPage,
    [M_STATE_REPLAY_PROMPT] = &m_ReplaySavingPage,
    [M_STATE_REPLAY_REFUSED] = &m_ReplaySavingPage,
    [M_STATE_REPLAY_SLOTS] = &m_ReplaySavingPage,
    [M_STATE_REPLAY_NAME] = &m_ReplaySavingPage,
    [M_STATE_REPLAY_OVERWRITE] = &m_ReplaySavingPage,
    [M_STATE_STATISTICS] = &m_StatisticsPage,
    [M_STATE_STATISTICS_LEAVE] = &m_StatisticsPage,
    [M_STATE_PRACTICE] = &m_PracticePage,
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
    return &board->lists[index / SCORE_SHOT_COUNT][index % SCORE_SHOT_COUNT];
}

static void M_AddEntry(VEC3 pos, const HIGH_SCORE *const entry)
{
    char name[9];
    memcpy(name, entry->name, sizeof(name) - 1);
    name[8] = 0;
    // base_tsa draws the name, a 10-digit score at 0.9 width and the stage
    // or clear label as three strings.
    if (Translation_HasBaseTsa()) {
        Ascii_AddString(pos, name);
        const float scale = g_AsciiText->scale_x;
        pos.x += 9.0f * (14.0f * scale);
        Ascii_SetScale(0.9f, g_AsciiText->scale_y);
        Ascii_AddFormat(pos, "%10d", (int32_t)entry->score);
        pos.x += 10.0f * (14.0f * g_AsciiText->scale_x);
        Ascii_SetScale(scale, g_AsciiText->scale_y);
        if (entry->stage > STAGE_EXTRA) {
            Ascii_AddString(pos, g_Strings[STRING_RESULT_CLEAR_LABEL]);
        } else {
            Ascii_AddFormat(
                pos, "(%d)", entry->stage == STAGE_EXTRA ? 1 : entry->stage);
        }
        return;
    }
    if (entry->stage <= STAGE_6) {
        Ascii_AddFormat(
            pos, g_Strings[STRING_RESULT_SCORE], name, entry->score,
            entry->stage);
    } else if (entry->stage == STAGE_EXTRA) {
        Ascii_AddFormat(
            pos, g_Strings[STRING_RESULT_SCORE_EXTRA], name, entry->score);
    } else {
        Ascii_AddFormat(
            pos, g_Strings[STRING_RESULT_SCORE_CLEAR], name, entry->score);
    }
}

static void M_AddNameCursor(
    const M_BOARD *const board, const VEC3 pos, const char *const format)
{
    char name[9] = "        ";
    name[M_NamePosition(board)] = '_';
    Ascii_AddFormat(pos, format, name);
}

static void M_DrawScores(M_BOARD *const board, VEC3 pos)
{
    board->text_sprites[0].pos = pos;
    M_DrawSprite(&board->text_sprites[0], 0x100);
    pos.x += 320.0f;
    board->text_sprites[1].pos = pos;
    M_DrawSprite(&board->text_sprites[1], 0x101);
    pos.x -= 320.0f;
    pos.y += 18.0f;
    pos.y += 18.0f;
    const HIGH_SCORE_LIST *const left =
        M_List(board, board->difficulty, board->character * 2);
    const HIGH_SCORE_LIST *const right =
        M_List(board, board->difficulty, board->character * 2 + 1);
    if (left == nullptr || right == nullptr) {
        return;
    }
    const bool naming = board->state == M_STATE_NAME_ENTRY;
    const uint8_t shot_type = g_Session->run.shot_type;
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const first = &left->entries[i];
        const HIGH_SCORE *const second = &right->entries[i];
        if (!naming) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xc0, 0xc0));
        } else if (shot_type != SHOT_TYPE_A) {
            Ascii_SetColor(COLOR_ARGB(0x80, 0xff, 0xc0, 0xc0));
        } else if (first->is_new) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff));
            M_AddNameCursor(board, pos, "   %8s");
        } else {
            Ascii_SetColor(COLOR_ARGB(0x80, 0xff, 0xff, 0xc0));
        }
        Ascii_AddFormat(pos, g_Strings[STRING_RESULT_RANK], i + 1);
        pos.x += 36.0f;
        M_AddEntry(pos, first);
        pos.x += 300.0f;
        if (!naming) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xc0, 0xc0, 0xff));
        } else if (shot_type != SHOT_TYPE_B) {
            Ascii_SetColor(COLOR_ARGB(0x80, 0xc0, 0xc0, 0xff));
        } else if (second->is_new) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xf0, 0xf0));
            M_AddNameCursor(board, pos, "%8s");
        } else {
            Ascii_SetColor(COLOR_ARGB(0xc0, 0xc0, 0xc0, 0xff));
        }
        M_AddEntry(pos, second);
        pos.x -= 336.0f;
        pos.y += 18.0f;
    }
}

static void M_DrawSpellCards(M_BOARD *const board, VEC3 pos)
{
    pos.y += 16.0f;
    for (int32_t i = 0; i < M_SPELL_PAGE_SIZE; i++) {
        const int32_t index = board->spell_page * M_SPELL_PAGE_SIZE + i;
        if (index >= SPELL_CARD_COUNT) {
            break;
        }
        if (index >= 0) {
            const SPELL_CARD_HISTORY *const card =
                &g_Progress->spell_cards[index];
            ANM_VM *const text = &board->text_sprites[i];
            text->pos = pos;
            if (card->attempts == 0) {
                Ascii_SetColor(COLOR_ARGB(0x80, 0xc0, 0xc0, 0xff));
            } else if (card->captures == 0) {
                Ascii_SetColor(COLOR_ARGB(0xff, 0xc0, 0xa0, 0xa0));
            } else {
                Ascii_SetColor(
                    COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff) - (uint32_t)i * 0x80800);
            }
            Ascii_AddFormat(pos, "No.%.2d", index + 1);
            text->pos.x += 96.0f;
            M_DrawSprite(text, 0x100 + (uint32_t)i);
            if (Translation_HasBaseTsa()) {
                VEC3 capture = pos;
                capture.x += M_BASE_TSA_CAPTURE_OFFSET;
                Ascii_AddFormat(
                    capture, "%3d/%3d", card->captures, card->attempts);
            } else {
                pos.x += M_CAPTURE_OFFSET;
                Ascii_AddFormat(pos, "%3d/%3d", card->captures, card->attempts);
                pos.x -= M_CAPTURE_OFFSET;
            }
        }
        pos.y += 30.0f;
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
                Ascii_SetColor(COLOR_ARGB(0x60, 0xc0, 0xc0, 0xc0));
                Ascii_SetScale(1.0f, 1.0f);
            }
            char glyph[2] = { (char)m_NameAlphabet[index], 0 };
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
        M_DrawSprite(&board->sprites[0xf + i], 0x200 + (uint32_t)i);
    }
    Ascii_AddString(
        board->sprites[0x15].pos, g_Strings[STRING_REPLAY_SAVE_HEADER]);
    const int32_t shot =
        g_Session->run.character * 2 + g_Session->run.shot_type;
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        const VEC3 pos = board->sprites[M_SLOT_SPRITE + i].pos;
        Ascii_SetColor(
            i == board->replay_slot //
                ? COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
                : COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
        const SAVED_REPLAY *const slot = &board->slots[i];
        if (board->state == M_STATE_REPLAY_NAME) {
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], i + 1,
                (const char *)board->name, board->replay_date,
                g_Strings[m_ShotTypeNames[shot]], board->replay_score);
            Ascii_SetColor(COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff));
            M_AddNameCursor(board, pos, "      %8s");
        } else if (!slot->valid) {
            Ascii_AddFormat(pos, g_Strings[STRING_REPLAY_SAVE_EMPTY], i + 1);
        } else {
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], i + 1,
                (const char *)slot->name, slot->summary.date,
                g_Strings[m_ShotTypeNames[slot->summary.shot]],
                slot->summary.score);
        }
    }
}

static void M_DrawStatistics(const M_BOARD *const board)
{
    const ANM_VM *const panel = &board->sprites[0x25];
    Ascii_SetColor(panel->color);
    const float progress = g_Session->run.difficulty < DIFFICULTY_EXTRA
        ? (float)g_Session->run.progress_frames / 89500.0f
        : (float)g_Session->run.progress_frames / 39600.0f;
    VEC3 pos = panel->pos;
    pos.x += 224.0f;
    pos.y += 32.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->score.shown);
    pos.y += 22.0f;
    Ascii_AddString(
        pos, g_Strings[m_DifficultyNames[g_Session->run.difficulty]]);
    pos.y += 22.0f;
    if (g_Session->run.difficulty == DIFFICULTY_EASY
        || !g_Session->run.game_cleared) {
        Ascii_AddFormat(pos, "    %3.2f%%", (double)(progress * 100.0f));
    } else {
        Ascii_AddString(pos, "      100%");
    }
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->stats.continues_used);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->stats.deaths);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->stats.bombs_used);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->stats.spell_cards_captured);
    const SAVES_CLOCK *const clock = Saves_GetClock();
    float slowdown =
        (clock->achieved_frames / clock->expected_frames - 0.5f) * 2.0f;
    if (slowdown < 0.0f) {
        slowdown = 0.0f;
    } else if (slowdown >= 1.0f) {
        slowdown = 1.0f;
    }
    slowdown = (1.0f - slowdown) * 100.0f;
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "    %3.2f%%", (double)slowdown);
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
    const ANM_VM *const panel = &board->sprites[0xe];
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
}

static RESULT M_LoadGraphics(M_BOARD *const board)
{
    MUST(Anm_LoadSurface(0, "data/result/result.jpg"));
    MUST(Anm_Load(0x25, "data/result00.anm", 0x100));
    MUST(Anm_Load(0x26, "data/result01.anm", 0x108));
    MUST(Anm_Load(0x27, "data/result02.anm", 0x10f));
    MUST(Anm_Load(0x28, "data/result03.anm", 0x125));
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        ANM_VM *const sprite = &board->sprites[i];
        Anm_ClearVm(sprite);
        Anm_StartScript(sprite, M_FIRST_SCRIPT + i);
    }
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

// Opens the score browser, or after a game the name entry or the practice
// score.
static RESULT M_Begin(const bool entry)
{
    M_BOARD *const board = &m_Board;
    *board = (M_BOARD) { .cursor = 1 };
    if (entry) {
        board->state =
            g_Session->run.in_practice ? M_STATE_PRACTICE : M_STATE_NAME_ENTRY;
    }
    if (board->state != M_STATE_PRACTICE) {
        MUST(M_LoadGraphics(board));
    }
    board->saved_cursor = 0;
    board->score_loaded = true;
    Saves_LoadHighScoreLists(Saves_GetScoreFile(), board->lists);
    if (board->state != M_STATE_NAME_ENTRY
        && board->state != M_STATE_PRACTICE) {
        Progress_Load();
    }
    if (board->state == M_STATE_PRACTICE) {
        const int32_t shot =
            g_Session->run.character * 2 + g_Session->run.shot_type;
        const int32_t stage = g_Session->run.stage - 1;
        FAIL_IF(
            stage < 0 || stage >= SCORE_STAGE_COUNT
                || g_Session->run.difficulty >= SCORE_PRACTICE_DIFFICULTY_COUNT,
            "no practice score for stage %d, difficulty %d",
            g_Session->run.stage, g_Session->run.difficulty);
        Progress_KeepPracticeScore(
            shot, stage, g_Session->run.difficulty, g_Session->score.value);
    }
    return OK;
}

static void M_SaveScoreFile(const M_BOARD *const board)
{
    const SAVES_PROGRESS progress = {
        .spell_cards = g_Progress->spell_cards,
        .clears = g_Progress->clears,
        .practice = g_Progress->practice,
    };
    Saves_PutHighScoreLists(board->lists, &progress);
}

static void M_End(const SCENE to)
{
    M_BOARD *const board = &m_Board;
    if (board->score_loaded) {
        M_SaveScoreFile(board);
    }
    board->score_loaded = false;
    Anm_Free(0x25);
    Anm_Free(0x26);
    Anm_Free(0x27);
    Anm_Free(0x28);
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
