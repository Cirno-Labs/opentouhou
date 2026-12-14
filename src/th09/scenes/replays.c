#include "th09/scenes/replays.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/buttons.h"
#include "th09/menu.h"
#include "th09/saves.h"
#include "th09/session.h"
#include "th09/sound.h"
#include "th09/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/log.h"
#include "stg/chain.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 0
#define M_OPEN_FRAMES 8
#define M_MOVE_FRAMES 10
// The title menu's entry that the menu goes back to.
#define M_REPLAY_ENTRY 3
#define M_LIT_COLOR COLOR_WHITE
#define M_DIM_COLOR COLOR_ARGB(0xff, 0x80, 0x80, 0x80)
#define M_LINE_HEIGHT 13.0f
#define M_DIFFICULTY_COUNT 5
#define M_MATCH_COUNT 4
#define M_CHARACTER_COUNT 17

typedef enum {
    M_SUB_ENTER,
    M_SUB_LIST,
    M_SUB_ROUNDS,
} M_SUB_STATE;

typedef struct {
    M_SUB_STATE sub_state;
    int32_t input_lockout;
    // The replay or the round at the cursor, and the replay whose rounds
    // M_SUB_ROUNDS lists.
    int32_t cursor;
    int32_t chosen;
} M_REPLAYS;

static M_REPLAYS m_Replays;

// Returns the replay at index of the list: the slots, then the user files.
static const SAVED_REPLAY *M_GetReplay(const int32_t index)
{
    if (index < SAVED_REPLAY_SLOT_COUNT) {
        return Saves_GetSlot(index);
    }
    return Saves_GetUserReplay(index - SAVED_REPLAY_SLOT_COUNT);
}

// Returns entry index of the count strings from first, or "" past them,
// where the original reads past its table.
static const char *M_GetName(
    const STRING first, const int32_t count, const int32_t index)
{
    if (index < 0 || index >= count) {
        return "";
    }
    return g_Strings[first + index];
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

static void M_MoveCursor(M_REPLAYS *const replays, const int32_t step)
{
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
    replays->cursor += step;
    if (replays->cursor < 0) {
        replays->cursor += SAVED_REPLAY_COUNT;
    }
    if (replays->cursor >= SAVED_REPLAY_COUNT) {
        replays->cursor -= SAVED_REPLAY_COUNT;
    }
}

// Moves the cursor by one with up and down, and by a column with left and
// right, each on its own, as the original's.
static void M_MoveListCursor(M_REPLAYS *const replays)
{
    const int32_t column = SAVED_REPLAY_SLOT_COUNT;
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_up)) {
        M_MoveCursor(replays, -1);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_down)) {
        M_MoveCursor(replays, 1);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_left)) {
        M_MoveCursor(replays, -column);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_right)) {
        M_MoveCursor(replays, column);
    }
}

// Lists the rounds of the replay at the cursor, from its first.
static void M_ChooseReplay(M_REPLAYS *const replays)
{
    const SAVED_REPLAY *const replay = M_GetReplay(replays->cursor);
    if (!replay->valid) {
        Sound_PlayEffect(SOUND_EFFECT_INVALID);
        return;
    }
    Sound_PlayEffect(SOUND_EFFECT_OK);
    replays->chosen = replays->cursor;
    replays->sub_state = M_SUB_ROUNDS;
    replays->cursor = 0;
    replays->input_lockout = 0;
    while (replays->cursor < REPLAY_ROUND_COUNT - 1
           && !replay->summary.rounds[replays->cursor]) {
        replays->cursor++;
    }
}

static CHAIN_STATUS M_UpdateList(M_REPLAYS *const replays)
{
    M_MoveListCursor(replays);
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Menu_SetReturn(MENU_RETURN_MENU, M_REPLAY_ENTRY);
        Scene_Notify(SCENE_EVENT_DONE);
        return CHAIN_CONTINUE;
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        M_ChooseReplay(replays);
    }
    return CHAIN_AGAIN;
}

// By the replay's kind of match: whether the CPU plays P1 and P2.
static const bool m_MatchCpus[SESSION_MATCH_COUNT][2] = {
    [SESSION_MATCH_HUMAN_VS_HUMAN] = { false, false },
    [SESSION_MATCH_HUMAN_VS_COM] = { false, true },
    [SESSION_MATCH_COM_VS_HUMAN] = { true, false },
    [SESSION_MATCH_COM_VS_COM] = { true, true },
    [SESSION_MATCH_NETPLAY] = { false, false },
};

// Plays round cursor of the chosen replay in its mode, with the sides
// played as its kind of match says, and leaves the menu with the title.
// The round's streams then set the rest. A kind past the known ones
// leaves who plays each side as it was, as in the original.
static void M_PlayRound(const M_REPLAYS *const replays)
{
    const SAVED_REPLAY *const replay = M_GetReplay(replays->chosen);
    const REPLAY_SUMMARY *const summary = &replay->summary;
    if (summary->mode == 0 || summary->mode == 1) {
        Session_SetMode(
            summary->mode == 0 ? SESSION_MODE_STORY : SESSION_MODE_EXTRA);
        Session_SetCpu(SIDE_P1, false);
        Session_SetCpu(SIDE_P2, true);
    } else {
        Session_SetMode(SESSION_MODE_MATCH);
        if (summary->match < SESSION_MATCH_COUNT) {
            Session_SetCpu(SIDE_P1, m_MatchCpus[summary->match][0]);
            Session_SetCpu(SIDE_P2, m_MatchCpus[summary->match][1]);
        }
    }
    Session_SetRound(replays->cursor);
    SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_REPLAY };
    const size_t size = strlen(replay->path) + 1;
    ASSERT(size <= sizeof(start.replay_path));
    memcpy(start.replay_path, replay->path, size);
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
}

// Moves the cursor among the rounds present, wrapping.
static void M_UpdateRounds(M_REPLAYS *const replays)
{
    const REPLAY_SUMMARY *const summary =
        &M_GetReplay(replays->chosen)->summary;
    const int32_t moved = Menu_MoveCursor(&replays->cursor, REPLAY_ROUND_COUNT);
    if (moved != 0) {
        while (!summary->rounds[replays->cursor]) {
            replays->cursor += moved;
            if (replays->cursor >= REPLAY_ROUND_COUNT) {
                replays->cursor -= REPLAY_ROUND_COUNT;
            }
            if (replays->cursor < 0) {
                replays->cursor += REPLAY_ROUND_COUNT;
            }
        }
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        replays->sub_state = M_SUB_LIST;
        replays->cursor = replays->chosen;
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        M_PlayRound(replays);
    }
}

static CHAIN_STATUS M_Update(void)
{
    M_REPLAYS *const replays = &m_Replays;
    switch (replays->sub_state) {
    case M_SUB_ENTER:
        if (replays->input_lockout == 0) {
            const RESULT result = Anm_LoadSurface(0, "title/replay00.png");
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
            Menu_Interrupt(22);
            replays->cursor = 0;
            Menu_HideHelp();
            // The original reads the replay directory here; the list
            // shows the scan once it arrives after this tick.
            Saves_RequestReplayScan();
        }
        if (replays->input_lockout >= M_OPEN_FRAMES) {
            replays->sub_state = M_SUB_LIST;
        }
        break;
    case M_SUB_LIST: {
        const CHAIN_STATUS status = M_UpdateList(replays);
        if (status != CHAIN_AGAIN) {
            return status;
        }
        break;
    }
    case M_SUB_ROUNDS:
        M_UpdateRounds(replays);
        break;
    }
    replays->input_lockout++;
    return CHAIN_CONTINUE;
}

// Adds the line of replay index at pos: its slot or the four characters of
// its file's name, its name and its date.
static void M_AddReplayLine(const VEC3 pos, const int32_t index)
{
    const SAVED_REPLAY *const replay = M_GetReplay(index);
    const char *const name = replay->valid
        ? replay->summary.name
        : g_Strings[STRING_MENU_REPLAY_NO_NAME];
    const char *const date = replay->valid
        ? replay->summary.date
        : g_Strings[STRING_MENU_REPLAY_NO_DATE];
    if (index < SAVED_REPLAY_SLOT_COUNT) {
        Ascii_AddFormat(
            pos, g_Strings[STRING_MENU_REPLAY], index + 1, name, date);
        return;
    }
    const char *const label = replay->valid ? replay->label : "user";
    Ascii_AddFormat(
        pos, g_Strings[STRING_MENU_REPLAY_USER], label[0], label[1], label[2],
        label[3], name, date);
}

static void M_DrawList(const M_REPLAYS *const replays)
{
    VEC3 pos = { 32.0f, 90.0f, 0.0f };
    for (int32_t i = 0; i < SAVED_REPLAY_COUNT; i++) {
        if (i == SAVED_REPLAY_SLOT_COUNT) {
            pos.x = 352.0f;
            pos.y = 90.0f;
        }
        Ascii_SetColor(i == replays->cursor ? M_LIT_COLOR : M_DIM_COLOR);
        M_AddReplayLine(pos, i);
        pos.y += M_LINE_HEIGHT;
    }
}

// Adds the mode of summary centred on the screen at y, with its
// difficulty, or its kind of match and difficulty.
static void M_AddMode(const REPLAY_SUMMARY *const summary, const float y)
{
    const char *const difficulty = M_GetName(
        STRING_MENU_REPLAY_DIFFICULTY_EASY, M_DIFFICULTY_COUNT,
        summary->difficulty);
    char text[0x100] = {};
    switch (summary->mode) {
    case 0:
        snprintf(
            text, sizeof(text), g_Strings[STRING_MENU_REPLAY_MODE],
            g_Strings[STRING_MENU_REPLAY_STORY_MODE], difficulty);
        break;
    case 1:
        snprintf(
            text, sizeof(text), "%s", g_Strings[STRING_MENU_REPLAY_EXTRA_MODE]);
        break;
    case 2: {
        const char *const match = M_GetName(
            STRING_MENU_REPLAY_HUMAN_VS_HUMAN, M_MATCH_COUNT, summary->match);
        snprintf(
            text, sizeof(text), g_Strings[STRING_MENU_REPLAY_MODE], match,
            difficulty);
        break;
    }
    default:
        return;
    }
    const VEC3 pos = { 320.0f - (float)strlen(text) * 4.5f, y, 0.0f };
    Ascii_AddString(pos, text);
}

// Draws the chosen replay's line moving up over ten calcs, its mode and
// the characters of its rounds.
static void M_DrawRounds(const M_REPLAYS *const replays)
{
    const int32_t slot = replays->chosen;
    const REPLAY_SUMMARY *const summary = &M_GetReplay(slot)->summary;
    const float x = slot >= SAVED_REPLAY_SLOT_COUNT ? 352.0f : 32.0f;
    VEC3 pos = { x, (float)slot * M_LINE_HEIGHT + 90.0f, 0.0f };
    const VEC3 end = { 216.5f, 160.0f, 0.0f };
    if (replays->input_lockout < M_MOVE_FRAMES) {
        const float t = (float)replays->input_lockout;
        pos.x += (end.x - pos.x) * t * 0.1f;
        pos.y += (end.y - pos.y) * t * 0.1f;
    } else {
        pos = end;
    }
    Ascii_SetColor(M_LIT_COLOR);
    M_AddReplayLine(pos, slot);
    M_AddMode(summary, 240.0f);
    pos = (VEC3) { 230.0f, 270.0f, 0.0f };
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        if (!summary->rounds[i]) {
            continue;
        }
        Ascii_SetColor(i == replays->cursor ? M_LIT_COLOR : M_DIM_COLOR);
        const uint8_t *const characters = summary->characters[i];
        Ascii_AddFormat(
            pos, g_Strings[STRING_MENU_REPLAY_MATCH],
            M_GetName(STRING_CHARACTER_REIMU, M_CHARACTER_COUNT, characters[0]),
            M_GetName(
                STRING_CHARACTER_REIMU, M_CHARACTER_COUNT, characters[1]));
        pos.y += M_LINE_HEIGHT;
    }
}

static void M_Draw(void)
{
    const M_REPLAYS *const replays = &m_Replays;
    if (replays->sub_state == M_SUB_LIST) {
        M_DrawList(replays);
    } else if (replays->sub_state == M_SUB_ROUNDS) {
        M_DrawRounds(replays);
    }
    Ascii_SetColor(COLOR_WHITE);
}

static RESULT M_Init(void)
{
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Replays, 0, sizeof(m_Replays));
    return OK;
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneReplays = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
