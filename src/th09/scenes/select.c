#include "th09/scenes/select.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/menu.h"
#include "th09/network.h"
#include "th09/progress.h"
#include "th09/scene.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 0
#define M_CHARACTER_COUNT 16
#define M_STORY_CHARACTER_COUNT 14
#define M_DIFFICULTY_EXTRA 4
#define M_DIFFICULTY_NORMAL 1

// Numbers the menu's sprites that the selects use.
#define M_MATCH_ENTRIES 0x83
#define M_DIFFICULTY_ENTRIES 0x88
#define M_LEFT_HALVES 0x8d
#define M_RIGHT_HALVES 0x93
#define M_CLEAR_MARK 0x99
#define M_PORTRAITS 0x3c
#define M_NAMES 0x5c
#define M_CURSORS 0xbd
#define M_CHARACTER_LIST 0xbf
#define M_STAGE_LIST 0xcf
// Numbers title01.anm's sprites that the selects show, from its first.
#define M_FULL_HALF 0xc3
#define M_CHARACTER_NAME 0xeb
#define M_STAGE_NAME 0xfb

#define M_LIT_COLOR COLOR_WHITE
#define M_DIM_COLOR COLOR_ARGB(0xff, 0xa0, 0xa0, 0xa0)

// Names the original's states that the select runs, by their numbers.
typedef enum {
    M_STATE_STORY_DIFFICULTY = 2,
    M_STATE_STORY = 3,
    M_STATE_EXTRA_DIFFICULTY = 4,
    M_STATE_EXTRA = 5,
    M_STATE_MATCH = 6,
    M_STATE_MATCH_DIFFICULTY = 7,
    M_STATE_VERSUS = 8,
    M_STATE_STAGE = 16,
} M_STATE;

typedef enum {
    M_SUB_ENTER = 0,
    M_SUB_MENU = 1,
    M_SUB_LEAVE = 3,
} M_SUB_STATE;

// Names the lists of open characters: to play against, in the story and
// in the Extra story.
typedef enum {
    M_OPEN_VERSUS,
    M_OPEN_STORY,
    M_OPEN_EXTRA,
} M_OPEN;

typedef struct {
    M_STATE state;
    M_STATE prev_state;
    int32_t sub_state;
    int32_t state_frames;
    int32_t input_lockout;
    // The difficulty or the stage at the cursor: the original keeps both in
    // one field.
    int32_t cursor;
    // The entries of P1 and P2 in the character list, and whether each
    // chose.
    int32_t entries[2];
    bool chosen[2];
    // The lives that each side starts with, and whether the story select
    // lets them change.
    int32_t lives[2];
    bool lives_open;
    bool reselect_match;
    // The stage select's open entries, then -1s.
    int8_t stages[M_CHARACTER_COUNT];
} M_SELECT;

// The character lists, in the order the selects show them: the story's,
// the matches' and the stage select's.
static const int8_t m_StoryCharacters[M_CHARACTER_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 9, 12, 13, 0, 0,
};

static const int8_t m_VsCharacters[M_CHARACTER_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 14, 15, 7, 8, 10, 11, 9, 12, 13,
};

static const int8_t m_CharacterOrder[M_CHARACTER_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 9, 12, 13, 14, 15,
};

static M_SELECT m_Select;

static void M_SetState(M_SELECT *const select, const M_STATE state)
{
    select->prev_state = select->state;
    select->state = state;
    select->state_frames = 0;
    select->input_lockout = 0;
    select->sub_state = M_SUB_ENTER;
}

static CHAIN_STATUS M_Count(M_SELECT *const select)
{
    select->state_frames++;
    select->input_lockout++;
    return CHAIN_CONTINUE;
}

// Pops itself and the title after a file failed to load, which quits.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_CONTINUE;
}

// Goes back to the title menu, at entry.
static CHAIN_STATUS M_Leave(const int32_t entry)
{
    Network_Close();
    Menu_SetReturn(MENU_RETURN_MENU, entry);
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_CONTINUE;
}

static bool M_IsOpen(const M_OPEN open, const int32_t character)
{
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    switch (open) {
    case M_OPEN_VERSUS:
        return stats->versus_open[character] != 0;
    case M_OPEN_STORY:
        return stats->story_open[character] != 0;
    case M_OPEN_EXTRA:
        return stats->extra_open[character] != 0;
    }
    return false;
}

// Returns the list that opens the characters of the story select.
static M_OPEN M_StoryOpen(void)
{
    const bool extra = g_Settings->difficulty == M_DIFFICULTY_EXTRA;
    return extra ? M_OPEN_EXTRA : M_OPEN_STORY;
}

// Moves the entry of player by delta until it is on an open character.
// netplay: the original opens every entry during network play.
static void M_SkipClosed(
    M_SELECT *const select, const int32_t player, const int32_t delta,
    const M_OPEN open, const int8_t *const entries, const int32_t count)
{
    int32_t *const entry = &select->entries[player];
    while (!M_IsOpen(open, entries[*entry])) {
        *entry += delta;
        if (*entry < 0) {
            *entry += count;
        }
        if (*entry >= count) {
            *entry -= count;
        }
    }
}

// Finds character in entries, or returns count.
static int32_t M_Find(
    const int8_t *const entries, const int32_t count, const int32_t character)
{
    int32_t i = 0;
    while (i < count && entries[i] != character) {
        i++;
    }
    return i;
}

static void M_SetRgb(const int32_t index, const uint32_t rgb)
{
    ANM_VM *const vm = Menu_GetSprite(index);
    vm->color = (vm->color & 0xff000000u) | (rgb & 0xffffffu);
}

// Lights or dims character's portrait and name of player.
static void M_ShowChosen(
    const int32_t player, const int32_t character, const uint32_t rgb)
{
    M_SetRgb(M_NAMES + player + character * 2, rgb);
    M_SetRgb(M_PORTRAITS + player + character * 2, rgb);
}

static void M_ShowFrame(ANM_VM *const vm, const int32_t sprite)
{
    Anm_SetSprite(vm, MENU_FIRST_SPRITE + sprite);
}

// Shows count entries from first, stride apart, as Menu_ShowChoice does,
// stepping each at once.
static void M_SelectStep(
    const int32_t chosen, const int32_t first, const int32_t count,
    const int32_t stride)
{
    for (int32_t i = first; i < first + count * stride; i += stride) {
        ANM_VM *const vm = Menu_GetSprite(i);
        Anm_SetSprite(vm, vm->base_sprite + 1);
        vm->pending_interrupt = 8;
        Anm_Step(vm);
    }
    ANM_VM *const vm = Menu_GetSprite(first + chosen * stride);
    Anm_SetSprite(vm, vm->base_sprite);
    vm->pending_interrupt = 7;
    Anm_Step(vm);
}

// Shows count entries from first, stride apart, with interrupts 15 and 14.
static void M_SelectBack(
    const int32_t chosen, const int32_t first, const int32_t count,
    const int32_t stride)
{
    for (int32_t i = first; i < first + count * stride; i += stride) {
        ANM_VM *const vm = Menu_GetSprite(i);
        Anm_SetSprite(vm, vm->base_sprite + 1);
        vm->pending_interrupt = 15;
    }
    ANM_VM *const vm = Menu_GetSprite(first + chosen * stride);
    Anm_SetSprite(vm, vm->base_sprite);
    vm->pending_interrupt = 14;
}

// Shows the character of player at the portraits and the names, stepping
// from the side that the cursor moved to.
static void M_ShowCharacter(
    const int32_t player, const int32_t character, const bool step,
    const int32_t count)
{
    if (step) {
        M_SelectStep(character, M_NAMES + player, count, 2);
        M_SelectStep(character, M_PORTRAITS + player, count, 2);
    } else {
        M_SelectBack(character, M_NAMES + player, count, 2);
        M_SelectBack(character, M_PORTRAITS + player, count, 2);
    }
}

// Shows lives in halves on five sprites from first: full, half or empty.
static void M_ShowHalves(const int32_t first, const int32_t lives)
{
    for (int32_t i = 0; i < 5; i++) {
        const int32_t left = lives - i * 2;
        int32_t frame = M_FULL_HALF;
        if (left <= 0) {
            frame = M_FULL_HALF + 2;
        } else if (left == 1) {
            frame = M_FULL_HALF + 1;
        }
        M_ShowFrame(Menu_GetSprite(first + 1 + i), frame);
    }
}

static void M_FlashHalves(const M_SELECT *const select)
{
    for (int32_t i = M_LEFT_HALVES; i < M_LEFT_HALVES + 12; i++) {
        Menu_GetSprite(i)->pending_interrupt = 9;
    }
    M_ShowHalves(M_LEFT_HALVES, select->lives[0]);
    M_ShowHalves(M_RIGHT_HALVES, select->lives[1]);
}

// Marks a clear of the character chosen, or hides the mark.
static void M_FlashClear(const int32_t character)
{
    const bool cleared = Progress_GetClears(character, g_Settings->difficulty);
    Menu_GetSprite(M_CLEAR_MARK)->pending_interrupt = cleared ? 9 : 10;
}

// Returns the row of selected among the entries before it that open
// counts.
static int32_t M_Row(
    const M_SELECT *const select, const int32_t selected,
    const int8_t *const entries)
{
    int32_t row = 0;
    for (int32_t i = 0; i < M_CHARACTER_COUNT && entries[i] != selected; i++) {
        M_OPEN open = M_OPEN_EXTRA;
        if (select->state == M_STATE_VERSUS) {
            open = M_OPEN_VERSUS;
        } else if (select->state == M_STATE_STORY) {
            open = M_OPEN_STORY;
        }
        if (M_IsOpen(open, entries[i])) {
            row++;
        }
    }
    return row;
}

static void M_MoveTo(ANM_VM *const vm, const int32_t row)
{
    const VEC3 to = { vm->pos.x, (float)row * 16.0f + 128.0f, 0.0f };
    Anm_StartMoveInterp(vm, 8, 4, vm->pos, to);
}

// Lights the rows of the list from first that are row or row2, and dims
// the others: one row per character that open accepts, or that is past
// open_from.
static void M_LightRows(
    const int32_t first, const int8_t *const entries, const int32_t row,
    const int32_t row2, const int32_t open_from)
{
    int32_t j = 0;
    for (int32_t i = 0; i < M_CHARACTER_COUNT; i++) {
        if (i < open_from && !M_IsOpen(M_OPEN_VERSUS, entries[i])) {
            continue;
        }
        ANM_VM *const vm = Menu_GetSprite(first + j);
        const uint32_t to = row == j || row2 == j ? M_LIT_COLOR : M_DIM_COLOR;
        Anm_StartColorInterp(vm, 8, 4, vm->color, to);
        j++;
    }
}

// Moves player's cursor to the row of selected, and lights the rows of
// selected and selected2.
static void M_MoveCharacterCursor(
    const M_SELECT *const select, const int32_t player, const int32_t selected,
    const int32_t selected2, const int8_t *const entries)
{
    const int32_t row = M_Row(select, selected, entries);
    M_MoveTo(Menu_GetSprite(M_CURSORS + player), row);
    const int32_t row2 = M_Row(select, selected2, entries);
    M_LightRows(M_CHARACTER_LIST, entries, row, row2, M_CHARACTER_COUNT);
}

// Moves both cursors to the row of the stage selected, and lights it. The
// last two entries are always open.
static void M_MoveStageCursor(const int32_t selected)
{
    const int32_t open_from = M_STORY_CHARACTER_COUNT;
    int32_t row = 0;
    for (int32_t i = 0;
         i < M_CHARACTER_COUNT && m_CharacterOrder[i] != selected; i++) {
        if (i >= open_from || M_IsOpen(M_OPEN_VERSUS, m_CharacterOrder[i])) {
            row++;
        }
    }
    M_MoveTo(Menu_GetSprite(M_CURSORS), row);
    M_MoveTo(Menu_GetSprite(M_CURSORS + 1), row);
    M_LightRows(M_STAGE_LIST, m_CharacterOrder, row, row, open_from);
}

// Lists the names of the characters of entries that open accepts.
static void M_ListCharacters(
    const int8_t *const entries, const int32_t count, const M_OPEN open)
{
    int32_t n = 0;
    for (int32_t i = 0; i < count; i++) {
        if (M_IsOpen(open, entries[i])) {
            ANM_VM *const vm = Menu_GetSprite(M_CHARACTER_LIST + n);
            M_ShowFrame(vm, entries[i] + M_CHARACTER_NAME);
            vm->visible = true;
            n++;
        }
    }
    for (; n < M_CHARACTER_COUNT; n++) {
        Menu_GetSprite(M_CHARACTER_LIST + n)->visible = false;
    }
}

// Records the match chosen, stops the music and starts the match from the
// story's first round, leaving the select and the title.
static CHAIN_STATUS M_Start(
    const M_SELECT *const select, const SESSION_MODE mode, const bool cpu1,
    const bool cpu2)
{
    Session_SetMode(mode);
    Session_SetCpu(SIDE_P1, cpu1);
    Session_SetCpu(SIDE_P2, cpu2);
    Session_SetDifficulty(g_Settings->difficulty);
    Session_SetLives(SIDE_P1, select->lives[0]);
    Session_SetLives(SIDE_P2, select->lives[1]);
    Session_SetRound(0);
    Session_SetReplay(false);
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Sound_StopMusic();
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_CONTINUE;
}

// Starts the match of the match menu, whose kind says who plays each side.
static CHAIN_STATUS M_StartMatch(const M_SELECT *const select)
{
    switch (g_Session->run.match) {
    case SESSION_MATCH_HUMAN_VS_COM:
        return M_Start(select, SESSION_MODE_MATCH, false, true);
    case SESSION_MATCH_COM_VS_HUMAN:
        return M_Start(select, SESSION_MODE_MATCH, true, false);
    case SESSION_MATCH_COM_VS_COM:
        return M_Start(select, SESSION_MODE_MATCH, true, true);
    default:
        return M_Start(select, SESSION_MODE_MATCH, false, false);
    }
}

static CHAIN_STATUS M_UpdateDifficulty(M_SELECT *select);
static CHAIN_STATUS M_UpdateStory(M_SELECT *select);
static CHAIN_STATUS M_UpdateVersus(M_SELECT *select);

// Runs the character select of the match kind chosen.
static void M_RunVersus(M_SELECT *const select)
{
    M_SetState(select, M_STATE_VERSUS);
    M_UpdateVersus(select);
}

// Goes back from a character select to its difficulty select, keeping
// P1's character c0.
static CHAIN_STATUS M_BackToDifficulty(M_SELECT *const select, const int32_t c0)
{
    Session_SetDifficulty(select->cursor);
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    select->state_frames = 0;
    Session_SetCharacter(SIDE_P1, c0);
    if (select->state == M_STATE_STORY) {
        M_SetState(select, M_STATE_STORY_DIFFICULTY);
    } else if (select->state == M_STATE_EXTRA) {
        M_SetState(select, M_STATE_EXTRA_DIFFICULTY);
    } else {
        M_SetState(select, M_STATE_MATCH_DIFFICULTY);
    }
    return CHAIN_CONTINUE;
}

// Opens the network as [netplay] and the command line say. Returns false
// when it cannot, which the log explains.
static bool M_OpenNetwork(void)
{
    if (!Network_IsAvailable()) {
        return false;
    }
    NETWORK_CONFIG config;
    const RESULT got =
        Network_GetConfig(&g_Settings->netplay, &g_NetworkArgs, &config);
    if (!Result_Log(got, LOG_LEVEL_ERROR)) {
        return false;
    }
    return Result_Log(Network_Open(&config), LOG_LEVEL_ERROR);
}

static CHAIN_STATUS M_UpdateMatch(M_SELECT *const select)
{
    switch (select->sub_state) {
    case M_SUB_ENTER:
        if (select->input_lockout == 0) {
            if (select->prev_state != M_STATE_MATCH_DIFFICULTY) {
                const RESULT result = Anm_LoadSurface(0, "title/select00.png");
                if (!IS_OK(result)) {
                    return M_FailLoad(result);
                }
            }
            Menu_Interrupt(11);
            Menu_StepSprites();
            if (select->reselect_match) {
                M_SetState(select, M_STATE_MATCH_DIFFICULTY);
                M_UpdateDifficulty(select);
                const int32_t match = g_Session->run.match;
                Menu_GetSprite(M_MATCH_ENTRIES + match)->pending_interrupt = 9;
                return CHAIN_CONTINUE;
            }
            select->cursor = g_Session->run.match;
            Menu_ShowChoice(M_MATCH_ENTRIES, 5, select->cursor);
            select->state_frames = 0;
            Menu_HideHelp();
        }
        if (select->input_lockout == 8) {
            select->sub_state = M_SUB_MENU;
        }
        break;
    case M_SUB_MENU:
        if (Menu_MoveCursor(&select->cursor, 5) != 0) {
            Menu_ShowChoice(M_MATCH_ENTRIES, 5, select->cursor);
        }
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
            if (select->cursor == SESSION_MATCH_NETPLAY && !M_OpenNetwork()) {
                Sound_PlayEffect(SOUND_EFFECT_CANCEL);
                return CHAIN_CONTINUE;
            }
            Session_SetMatch(select->cursor);
            if (select->cursor == SESSION_MATCH_NETPLAY) {
                Settings_SetDifficulty(M_DIFFICULTY_NORMAL);
                Session_SetCharacter(SIDE_P1, 0);
                Session_SetCharacter(SIDE_P2, 1);
            }
            Sound_PlayEffect(SOUND_EFFECT_OK);
            M_SetState(select, M_STATE_MATCH_DIFFICULTY);
            M_UpdateDifficulty(select);
            const int32_t match = g_Session->run.match;
            Menu_GetSprite(M_MATCH_ENTRIES + match)->pending_interrupt = 9;
            return CHAIN_CONTINUE;
        }
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
            Session_SetMatch(select->cursor);
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            select->sub_state = M_SUB_LEAVE;
            select->state_frames = 0;
            Menu_Interrupt(6);
        }
        break;
    case M_SUB_LEAVE:
        if (select->state_frames >= 20) {
            return M_Leave(2);
        }
        break;
    }
    return M_Count(select);
}

// Leaves the difficulty select for the match menu or the title.
static CHAIN_STATUS M_LeaveDifficulty(M_SELECT *const select)
{
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    select->state_frames = 0;
    if (select->state == M_STATE_MATCH_DIFFICULTY) {
        M_SetState(select, M_STATE_MATCH);
        return CHAIN_CONTINUE;
    }
    Menu_Interrupt(6);
    select->sub_state = M_SUB_LEAVE;
    return CHAIN_AGAIN;
}

// Waits on the difficulty select for the other side; cancel stops. Once
// the setup is in, both sides start the lockstep on the same seed and run
// the character select from the next frame on.
static CHAIN_STATUS M_WaitNetwork(M_SELECT *const select)
{
    const bool cancel = Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel);
    if (!Network_IsOpen() || cancel) {
        Network_Close();
        return M_LeaveDifficulty(select);
    }
    if (!Network_IsReady()) {
        return M_Count(select);
    }
    Random_Seed(Network_GetSeed());
    Settings_SetDifficulty(M_DIFFICULTY_NORMAL);
    Network_Start();
    M_SetState(select, M_STATE_VERSUS);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateDifficulty(M_SELECT *const select)
{
    switch (select->sub_state) {
    case M_SUB_ENTER:
        if (select->input_lockout == 0) {
            const RESULT result = Anm_LoadSurface(0, "title/select00.png");
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
            const bool extra = select->state == M_STATE_EXTRA_DIFFICULTY;
            Menu_Interrupt(extra ? 25 : 12);
            Menu_StepSprites();
            if (select->state == M_STATE_MATCH_DIFFICULTY) {
                const int32_t match = g_Session->run.match;
                Menu_GetSprite(M_MATCH_ENTRIES + match)->pending_interrupt = 9;
                if (select->reselect_match) {
                    select->reselect_match = false;
                    M_SetState(select, M_STATE_VERSUS);
                    M_UpdateVersus(select);
                    const int32_t entry =
                        M_DIFFICULTY_ENTRIES + g_Settings->difficulty;
                    Menu_GetSprite(entry)->pending_interrupt = 10;
                    return CHAIN_CONTINUE;
                }
            }
            select->cursor = g_Settings->difficulty;
            if (extra) {
                select->cursor = M_DIFFICULTY_EXTRA;
            } else if (select->cursor >= M_DIFFICULTY_EXTRA) {
                select->cursor = M_DIFFICULTY_NORMAL;
            }
            Menu_ShowChoice(M_DIFFICULTY_ENTRIES, 4, select->cursor);
            select->state_frames = 0;
            Menu_HideHelp();
        }
        if (select->input_lockout == 8) {
            select->sub_state = M_SUB_MENU;
        }
        break;
    case M_SUB_MENU:
        if (select->state != M_STATE_EXTRA_DIFFICULTY) {
            if (Menu_MoveCursor(&select->cursor, 4) != 0) {
                Menu_ShowChoice(M_DIFFICULTY_ENTRIES, 4, select->cursor);
            }
        } else if (
            Buttons_IsPressed(
                SIDE_SHARED, BUTTONS_MASK_up | BUTTONS_MASK_down)) {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
        }
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
            Settings_SetDifficulty(select->cursor);
            Sound_PlayEffect(SOUND_EFFECT_OK);
            const int32_t entry = M_DIFFICULTY_ENTRIES + g_Settings->difficulty;
            if (select->state == M_STATE_MATCH_DIFFICULTY) {
                M_RunVersus(select);
                Menu_GetSprite(entry)->pending_interrupt = 10;
                return CHAIN_CONTINUE;
            }
            const bool story = select->state == M_STATE_STORY_DIFFICULTY;
            M_SetState(select, story ? M_STATE_STORY : M_STATE_EXTRA);
            M_UpdateStory(select);
            Menu_GetSprite(entry)->pending_interrupt = 9;
            return CHAIN_CONTINUE;
        }
        if (g_Session->run.match == SESSION_MATCH_NETPLAY) {
            return M_WaitNetwork(select);
        }
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
            Settings_SetDifficulty(select->cursor);
            if (M_LeaveDifficulty(select) == CHAIN_CONTINUE) {
                return CHAIN_CONTINUE;
            }
        }
        break;
    case M_SUB_LEAVE:
        if (select->state_frames >= 20) {
            return M_Leave(select->state != M_STATE_STORY_DIFFICULTY);
        }
        break;
    }
    return M_Count(select);
}

static void M_EnterStory(M_SELECT *const select)
{
    const M_OPEN open = M_StoryOpen();
    Menu_Interrupt(13);
    Menu_StepSprites();
    M_ListCharacters(m_StoryCharacters, M_STORY_CHARACTER_COUNT, open);
    Menu_GetSprite(M_CURSORS)->visible = true;
    Menu_GetSprite(M_CURSORS + 1)->visible = false;
    select->entries[0] = M_Find(
        m_StoryCharacters, M_CHARACTER_COUNT, g_Session->run.characters[0]);
    select->entries[0] %= M_CHARACTER_COUNT;
    M_SkipClosed(
        select, 0, 1, open, m_StoryCharacters, M_STORY_CHARACTER_COUNT);
    const int32_t c0 = m_StoryCharacters[select->entries[0]];
    const int32_t c1 = m_StoryCharacters[select->entries[1]];
    M_ShowChosen(1, c0, M_LIT_COLOR);
    M_ShowChosen(1, c1, M_LIT_COLOR);
    M_SelectStep(c0, M_NAMES, M_STORY_CHARACTER_COUNT, 2);
    M_SelectStep(c0, M_PORTRAITS, M_STORY_CHARACTER_COUNT, 2);
    select->chosen[0] = false;
    select->state_frames = 0;
    Menu_HideHelp();
    select->chosen[1] = true;
    M_MoveCharacterCursor(select, 0, c0, c0, m_StoryCharacters);
    select->lives_open = false;
    select->lives[0] = 10;
    select->lives[1] = 10;
    if ((g_Buttons[SIDE_SHARED].word & BUTTONS_MASK_focus) != 0) {
        select->lives_open = true;
        M_FlashHalves(select);
    }
    M_FlashClear(c0);
}

// Changes the lives of player by left and right of side, from 1 to 10.
static void M_ChangeLives(
    M_SELECT *const select, const int32_t player, const SIDE_ID side)
{
    int32_t *const lives = &select->lives[player];
    if (Buttons_IsRepeated(side, BUTTONS_MASK_left)) {
        if (*lives > 1) {
            (*lives)--;
        }
        M_FlashHalves(select);
    }
    if (Buttons_IsRepeated(side, BUTTONS_MASK_right)) {
        if (*lives < 10) {
            (*lives)++;
        }
        M_FlashHalves(select);
    }
}

static CHAIN_STATUS M_UpdateStory(M_SELECT *const select)
{
    if (select->sub_state == M_SUB_ENTER) {
        if (select->input_lockout == 0) {
            M_EnterStory(select);
        }
        if (select->input_lockout == 8) {
            select->sub_state = M_SUB_MENU;
        }
        return M_Count(select);
    }
    const BUTTONS *const shared = &g_Buttons[SIDE_SHARED];
    if (!select->chosen[0]) {
        if ((shared->word & BUTTONS_MASK_focus) == 0) {
            const int32_t delta = Menu_MoveCursor4(
                SIDE_SHARED, &select->entries[0], M_STORY_CHARACTER_COUNT);
            if (delta != 0) {
                M_SkipClosed(
                    select, 0, delta, M_StoryOpen(), m_StoryCharacters,
                    M_STORY_CHARACTER_COUNT);
                const int32_t c0 = m_StoryCharacters[select->entries[0]];
                M_FlashClear(c0);
                M_ShowCharacter(0, c0, delta > 0, M_STORY_CHARACTER_COUNT);
                M_MoveCharacterCursor(select, 0, c0, c0, m_StoryCharacters);
            }
        } else if (select->lives_open) {
            M_ChangeLives(select, 0, SIDE_SHARED);
        }
    }
    const int32_t c0 = m_StoryCharacters[select->entries[0]];
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok) && !select->chosen[0]) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        select->chosen[0] = true;
        M_ShowChosen(0, c0, 0x808080);
        Session_SetVariant(SIDE_P1, (shared->word & BUTTONS_MASK_focus) != 0);
    }
    if (select->chosen[0] && select->chosen[1]) {
        Session_SetCharacter(SIDE_P1, c0);
        Session_SetCharacter(SIDE_P2, 0);
        Session_SetVariant(SIDE_P2, (shared->word & BUTTONS_MASK_retry) != 0);
        const bool extra = select->state == M_STATE_EXTRA;
        return M_Start(
            select, extra ? SESSION_MODE_EXTRA : SESSION_MODE_STORY, false,
            true);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)
        && !select->chosen[0]) {
        return M_BackToDifficulty(select, c0);
    }
    return M_Count(select);
}

static void M_EnterVersus(M_SELECT *const select, const bool both)
{
    Menu_Interrupt(13);
    Menu_StepSprites();
    M_ListCharacters(m_VsCharacters, M_CHARACTER_COUNT, M_OPEN_VERSUS);
    Menu_GetSprite(M_CURSORS)->visible = true;
    Menu_GetSprite(M_CURSORS + 1)->visible = both;
    for (int32_t i = 0; i < 2; i++) {
        select->entries[i] = M_Find(
            m_VsCharacters, M_CHARACTER_COUNT, g_Session->run.characters[i]);
        select->entries[i] %= M_CHARACTER_COUNT;
    }
    for (int32_t i = 0; i < 2; i++) {
        M_SkipClosed(
            select, i, 1, M_OPEN_VERSUS, m_VsCharacters, M_CHARACTER_COUNT);
    }
    const int32_t c0 = m_VsCharacters[select->entries[0]];
    const int32_t c1 = m_VsCharacters[select->entries[1]];
    if (!both) {
        M_ShowChosen(1, c0, M_LIT_COLOR);
        M_ShowChosen(1, c1, M_LIT_COLOR);
    }
    M_SelectStep(c0, M_NAMES, M_CHARACTER_COUNT, 2);
    M_SelectStep(c1, M_NAMES + 1, M_CHARACTER_COUNT, 2);
    M_SelectStep(c0, M_PORTRAITS, M_CHARACTER_COUNT, 2);
    M_SelectStep(c1, M_PORTRAITS + 1, M_CHARACTER_COUNT, 2);
    select->chosen[1] = false;
    select->chosen[0] = false;
    select->state_frames = 0;
    Menu_HideHelp();
    select->lives[0] = g_Session->run.lives[0];
    select->lives[1] = g_Session->run.lives[1];
    M_FlashHalves(select);
    if (both) {
        M_MoveCharacterCursor(select, 0, c0, c1, m_VsCharacters);
        M_MoveCharacterCursor(select, 1, c1, c0, m_VsCharacters);
    } else {
        M_MoveCharacterCursor(select, 0, c0, c0, m_VsCharacters);
    }
}

// Moves the entry of player by side's input, or changes its lives while
// focus is held, as the character selects of a match do. Two humans also
// hop to a random entry while skip is held.
static void M_MovePlayer(
    M_SELECT *const select, const int32_t player, const SIDE_ID side,
    const bool both)
{
    const int32_t other = 1 - player;
    if ((g_Buttons[side].word & BUTTONS_MASK_focus) == 0) {
        const int32_t delta =
            Menu_MoveCursor4(side, &select->entries[player], M_CHARACTER_COUNT);
        if (delta != 0) {
            M_SkipClosed(
                select, player, delta, M_OPEN_VERSUS, m_VsCharacters,
                M_CHARACTER_COUNT);
            const int32_t c = m_VsCharacters[select->entries[player]];
            const int32_t c_other = m_VsCharacters[select->entries[other]];
            // P2's names step from the other side.
            const bool step = player == 0 ? delta > 0 : delta < 0;
            M_ShowCharacter(player, c, step, M_CHARACTER_COUNT);
            const int32_t lit = both || player == 1 ? c_other : c;
            M_MoveCharacterCursor(select, player, c, lit, m_VsCharacters);
        }
    } else {
        M_ChangeLives(select, player, side);
    }
    if (!both || (g_Buttons[side].word & BUTTONS_MASK_skip) == 0) {
        return;
    }
    int32_t *const entry = &select->entries[player];
    *entry += (int32_t)(Random_U32() & 0xf);
    if (*entry >= M_CHARACTER_COUNT) {
        *entry -= M_CHARACTER_COUNT;
    }
    M_SkipClosed(
        select, player, 1, M_OPEN_VERSUS, m_VsCharacters, M_CHARACTER_COUNT);
    const int32_t c = m_VsCharacters[*entry];
    const int32_t c_other = m_VsCharacters[select->entries[other]];
    M_SelectStep(c, M_NAMES + player, M_CHARACTER_COUNT, 2);
    M_SelectStep(c, M_PORTRAITS + player, M_CHARACTER_COUNT, 2);
    M_MoveCharacterCursor(select, player, c, c_other, m_VsCharacters);
}

// Marks the character of player chosen, with the variant of focus held on
// side: the other one when both chose the same character.
static void M_Choose(
    M_SELECT *const select, const int32_t player, const SIDE_ID side)
{
    const int32_t c = m_VsCharacters[select->entries[player]];
    const int32_t c_other = m_VsCharacters[select->entries[1 - player]];
    Sound_PlayEffect(SOUND_EFFECT_OK);
    select->chosen[player] = true;
    M_ShowChosen(player, c, 0x808080);
    const SIDE_ID own = player == 0 ? SIDE_P1 : SIDE_P2;
    const SIDE_ID other = player == 0 ? SIDE_P2 : SIDE_P1;
    Session_SetVariant(own, (g_Buttons[side].word & BUTTONS_MASK_focus) != 0);
    if (select->chosen[1 - player] && c == c_other) {
        Session_SetVariant(own, 1 - g_Session->run.variants[other]);
    }
}

// Takes back the choice of player.
static void M_Unchoose(M_SELECT *const select, const int32_t player)
{
    select->chosen[player] = false;
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    M_ShowChosen(player, m_VsCharacters[select->entries[player]], M_LIT_COLOR);
}

static CHAIN_STATUS M_UpdateStage(M_SELECT *select);

// Goes on to the stage select once both sides chose.
static CHAIN_STATUS M_BothChose(M_SELECT *const select)
{
    Session_SetCharacter(SIDE_P1, m_VsCharacters[select->entries[0]]);
    Session_SetCharacter(SIDE_P2, m_VsCharacters[select->entries[1]]);
    Session_SetLives(SIDE_P1, select->lives[0]);
    Session_SetLives(SIDE_P2, select->lives[1]);
    Sound_PlayEffect(SOUND_EFFECT_OK);
    M_SetState(select, M_STATE_STAGE);
    M_UpdateStage(select);
    return CHAIN_CONTINUE;
}

// Goes back to the difficulty select, keeping both characters.
static CHAIN_STATUS M_BackFromVersus(M_SELECT *const select)
{
    M_BackToDifficulty(select, m_VsCharacters[select->entries[0]]);
    Session_SetCharacter(SIDE_P2, m_VsCharacters[select->entries[1]]);
    return CHAIN_CONTINUE;
}

// Runs the character select of two humans, each with their own input.
static CHAIN_STATUS M_UpdateVersusHumans(M_SELECT *const select)
{
    // The original leaves a match over the network that is not open.
    if (g_Session->run.match == SESSION_MATCH_NETPLAY && !Network_IsRunning()) {
        Network_Close();
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        select->state_frames = 0;
        M_SetState(select, M_STATE_MATCH_DIFFICULTY);
        return CHAIN_CONTINUE;
    }
    if (!select->chosen[0]) {
        M_MovePlayer(select, 0, SIDE_P1, true);
    }
    if (!select->chosen[1]) {
        M_MovePlayer(select, 1, SIDE_P2, true);
    }
    if (Buttons_IsPressed(SIDE_P1, BUTTONS_MASK_ok) && !select->chosen[0]) {
        M_Choose(select, 0, SIDE_P1);
    }
    if (Buttons_IsPressed(SIDE_P2, BUTTONS_MASK_ok) && !select->chosen[1]) {
        M_Choose(select, 1, SIDE_P2);
    }
    if (select->chosen[0] && select->chosen[1]) {
        return M_BothChose(select);
    }
    const bool cancel1 = Buttons_IsPressed(SIDE_P1, BUTTONS_MASK_cancel);
    const bool cancel2 = Buttons_IsPressed(SIDE_P2, BUTTONS_MASK_cancel);
    if ((cancel1 && !select->chosen[0]) || (cancel2 && !select->chosen[1])) {
        return M_BackFromVersus(select);
    }
    if (cancel1 && select->chosen[0]) {
        M_Unchoose(select, 0);
    }
    if (cancel2 && select->chosen[1]) {
        M_Unchoose(select, 1);
    }
    return M_Count(select);
}

// Runs the character select against the CPU: the shared input picks P1's
// character, then P2's.
static CHAIN_STATUS M_UpdateVersusCom(M_SELECT *const select)
{
    if (!select->chosen[0]) {
        M_MovePlayer(select, 0, SIDE_SHARED, false);
    }
    if (select->chosen[0] && !select->chosen[1]) {
        M_MovePlayer(select, 1, SIDE_SHARED, false);
    }
    const bool ok = Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok);
    if (ok && !select->chosen[0]) {
        M_Choose(select, 0, SIDE_SHARED);
        Menu_GetSprite(M_CURSORS + 1)->visible = true;
        const int32_t c0 = m_VsCharacters[select->entries[0]];
        const int32_t c1 = m_VsCharacters[select->entries[1]];
        M_MoveCharacterCursor(select, 1, c1, c0, m_VsCharacters);
    } else if (ok && !select->chosen[1]) {
        M_Choose(select, 1, SIDE_SHARED);
    }
    if (select->chosen[0] && select->chosen[1]) {
        return M_BothChose(select);
    }
    const bool cancel = Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel);
    if (cancel && !select->chosen[0]) {
        return M_BackFromVersus(select);
    }
    if (cancel && select->chosen[1]) {
        M_Unchoose(select, 1);
    } else if (cancel && select->chosen[0]) {
        M_Unchoose(select, 0);
        Menu_GetSprite(M_CURSORS + 1)->visible = false;
        const int32_t c0 = m_VsCharacters[select->entries[0]];
        M_MoveCharacterCursor(select, 0, c0, c0, m_VsCharacters);
    }
    return M_Count(select);
}

static bool M_IsHumans(void)
{
    const SESSION_MATCH match = g_Session->run.match;
    return match == SESSION_MATCH_HUMAN_VS_HUMAN
        || match == SESSION_MATCH_NETPLAY;
}

static CHAIN_STATUS M_UpdateVersus(M_SELECT *const select)
{
    const bool humans = M_IsHumans();
    if (select->sub_state == M_SUB_ENTER) {
        if (select->input_lockout == 0) {
            M_EnterVersus(select, humans);
        }
        if (select->input_lockout == 8) {
            select->sub_state = M_SUB_MENU;
        }
        return M_Count(select);
    }
    return humans ? M_UpdateVersusHumans(select) : M_UpdateVersusCom(select);
}

static void M_EnterStage(M_SELECT *const select)
{
    Menu_Interrupt(0x1a);
    Menu_StepSprites();
    int32_t n = 0;
    for (int32_t i = 0; i < M_CHARACTER_COUNT; i++) {
        const int32_t stage = m_CharacterOrder[i];
        if (i >= M_STORY_CHARACTER_COUNT || M_IsOpen(M_OPEN_VERSUS, stage)) {
            ANM_VM *const vm = Menu_GetSprite(M_STAGE_LIST + n);
            M_ShowFrame(vm, stage + M_STAGE_NAME);
            vm->visible = true;
            select->stages[n] = (int8_t)stage;
            n++;
        }
    }
    select->cursor = n - 2;
    for (; n < M_CHARACTER_COUNT; n++) {
        Menu_GetSprite(M_STAGE_LIST + n)->visible = false;
        select->stages[n] = -1;
    }
    Menu_GetSprite(M_CURSORS)->visible = true;
    Menu_GetSprite(M_CURSORS + 1)->visible = true;
    select->state_frames = 0;
    Menu_HideHelp();
    M_MoveStageCursor(select->stages[select->cursor]);
}

static CHAIN_STATUS M_UpdateStage(M_SELECT *const select)
{
    if (select->sub_state == M_SUB_ENTER) {
        if (select->input_lockout == 0) {
            M_EnterStage(select);
        }
        if (select->input_lockout == 8) {
            select->sub_state = M_SUB_MENU;
        }
        return M_Count(select);
    }
    const int32_t delta =
        Menu_MoveCursor4(SIDE_SHARED, &select->cursor, M_CHARACTER_COUNT);
    if (delta != 0) {
        while (select->stages[select->cursor] < 0) {
            select->cursor = (select->cursor + delta + M_CHARACTER_COUNT)
                % M_CHARACTER_COUNT;
        }
        M_MoveStageCursor(select->stages[select->cursor]);
    }
    if ((g_Buttons[SIDE_SHARED].word & BUTTONS_MASK_skip) != 0) {
        select->cursor += (int32_t)(Random_U32() & 0xf);
        if (select->cursor >= M_CHARACTER_COUNT) {
            select->cursor -= M_CHARACTER_COUNT;
        }
        M_MoveStageCursor(select->stages[select->cursor]);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        const int32_t stage = select->stages[select->cursor];
        // The last two entries stand for -1 and -2.
        Session_SetStageChoice(
            stage >= M_STORY_CHARACTER_COUNT
                ? M_STORY_CHARACTER_COUNT - 1 - stage
                : stage);
        return M_StartMatch(select);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        select->state_frames = 0;
        M_SetState(select, M_STATE_VERSUS);
        // The original runs no select for a match over the network here.
        if (g_Session->run.match != SESSION_MATCH_NETPLAY) {
            M_UpdateVersus(select);
        }
        return CHAIN_CONTINUE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_Update(void)
{
    M_SELECT *const select = &m_Select;
    switch (select->state) {
    case M_STATE_STORY_DIFFICULTY:
    case M_STATE_EXTRA_DIFFICULTY:
    case M_STATE_MATCH_DIFFICULTY:
        return M_UpdateDifficulty(select);
    case M_STATE_STORY:
    case M_STATE_EXTRA:
        return M_UpdateStory(select);
    case M_STATE_MATCH:
        return M_UpdateMatch(select);
    case M_STATE_VERSUS:
        return M_UpdateVersus(select);
    case M_STATE_STAGE:
        return M_UpdateStage(select);
    }
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
}

// Opens the select of the title menu's entry: the story's, the Extra
// story's or the match menu.
static RESULT M_Begin(const SCENE from)
{
    memset(&m_Select, 0, sizeof(m_Select));
    m_Select.reselect_match = g_SceneStack->event == SCENE_EVENT_RESELECT_MATCH;
    switch (g_Menu->cursor) {
    case 1:
        M_SetState(&m_Select, M_STATE_EXTRA_DIFFICULTY);
        break;
    case 2:
        M_SetState(&m_Select, M_STATE_MATCH);
        break;
    default:
        M_SetState(&m_Select, M_STATE_STORY_DIFFICULTY);
        break;
    }
    return OK;
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneSelect = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
