#include "th07/scenes/title.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/game_time.h"
#include "th07/menu.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"
#include "stg/replay_files.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 3
#define M_DRAW_PRIORITY 0
#define M_IDLE_FRAMES 900
#define M_SPLASH_FRAMES 900
#define M_PAGE 15

#define M_SKIP_SPLASH (BUTTONS_MASK_ok | BUTTONS_MASK_bomb)

// The options and the select run pushed over the title while it is in
// their state; M_STATE_LEAVE removes the title.
typedef enum {
    M_STATE_TITLE,
    M_STATE_OPTIONS,
    M_STATE_SELECT,
    M_STATE_REPLAYS,
    M_STATE_LEAVE,
} M_STATE;

static const M_STATE m_ReturnStates[] = {
    [MENU_RETURN_MENU] = M_STATE_TITLE,
    [MENU_RETURN_LEAVE] = M_STATE_LEAVE,
};

// Names the steps of the states. Each state starts at M_SUB_ENTER.
typedef enum {
    M_SUB_ENTER = 0,
    M_SUB_MENU = 1,
    M_SUB_QUIT = 2, // the title menu: leaving the game
    M_SUB_OPEN_OPTIONS = 3, // the title menu
    M_SUB_REPLAY_STAGE = 2,
    M_SUB_REPLAY_PLAYBACK = 3,
    M_SUB_REPLAY_LEAVE = 4,
} M_SUB_STATE;

typedef struct {
    int32_t cursor;
    int32_t prev_cursor;
    M_STATE state;
    M_STATE prev_state;
    int32_t sub_state;
    int32_t state_frames;
    int32_t input_lockout;
    int32_t idle_frames;
    SAVED_REPLAY replays[SAVED_REPLAY_COUNT];
    int32_t replay_count;
    int32_t replay_cursor;
    int32_t replay_stage;
    int32_t replay_scan;
    bool splash;
    int32_t splash_frames;
    // Holds the previous button word of the calc that opened the splash.
    // The splash never updates it, as the original reads the buttons alone.
    uint16_t splash_previous;
    // Holds the scene that the title began from.
    SCENE from;
    bool added;
} M_TITLE;

// Runs one screen of the title, for each state that the screen spans.
typedef struct {
    // Runs the calc of the state. CHAIN_REMOVE leaves the title before the
    // sprites step.
    CHAIN_STATUS (*update)(M_TITLE *title);
} M_SCREEN_STRATEGY;

static const char *const m_DemoPaths[TITLE_DEMO_COUNT] = {
    "data/demo/demorpy0.rpy",
    "data/demo/demorpy1.rpy",
    "data/demo/demorpy2.rpy",
};

// By demo, the calc on which the demo fades out.
static const int32_t m_DemoFadeFrames[TITLE_DEMO_COUNT] = { 8100, 7020, 4620 };

static const STRING m_TitleHelp[] = {
    STRING_HELP_MENU_START,          STRING_HELP_MENU_EXTRA_START,
    STRING_HELP_MENU_PRACTICE_START, STRING_HELP_MENU_REPLAY,
    STRING_HELP_MENU_RESULT,         STRING_HELP_MENU_MUSIC_ROOM,
    STRING_HELP_MENU_OPTION,         STRING_HELP_MENU_QUIT,
};

static const STRING m_ShotNames[6] = {
    STRING_SHOT_TYPE_REIMU_A,  STRING_SHOT_TYPE_REIMU_B,
    STRING_SHOT_TYPE_MARISA_A, STRING_SHOT_TYPE_MARISA_B,
    STRING_SHOT_TYPE_SAKUYA_A, STRING_SHOT_TYPE_SAKUYA_B,
};

static const char *const m_DifficultyNames[6] = {
    "Easy    ", "Normal  ", "Hard    ", "Lunatic ", "Extra   ", "Phantasm",
};

static const char *const m_StageNames[8] = {
    "Stage1  ", "Stage2  ", "Stage3  ", "Stage4  ",
    "Stage5  ", "Stage6  ", "Extra   ", "Phantasm",
};

static M_TITLE m_Title;
static int32_t m_DemoIndex; // the demo played last
static bool m_PhantasmWasOpen; // when the title last came up

static const char *M_Name(
    const char *const *const names, const size_t count, const int32_t index)
{
    return index >= 0 && (size_t)index < count ? names[index] : "";
}

static const char *M_StringName(
    const STRING *const names, const size_t count, const int32_t index)
{
    return index >= 0 && (size_t)index < count ? g_Strings[names[index]] : "";
}

static void M_ShowHelp(M_TITLE *const title)
{
    if (title->prev_cursor != title->cursor) {
        Menu_ShowHelp(title->cursor);
    }
    title->prev_cursor = title->cursor;
}

static void M_SetState(M_TITLE *const title, const M_STATE state)
{
    title->prev_state = title->state;
    title->state = state;
    title->state_frames = 0;
    title->input_lockout = 0;
    title->sub_state = M_SUB_ENTER;
}

static CHAIN_STATUS M_Count(M_TITLE *const title)
{
    title->state_frames++;
    title->input_lockout++;
    return CHAIN_CONTINUE;
}

// Quits after a file failed to load. The original removes the title and
// leaves the game in no scene.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_REMOVE;
}

// Copies path into start. Returns false when it is too long.
static bool M_SetReplayPath(
    SCENE_EVENT_START_ARGS *const start, const char *const path)
{
    const size_t size = strlen(path) + 1;
    if (size > sizeof(start->replay_path)) {
        return false;
    }
    memcpy(start->replay_path, path, size);
    return true;
}

static bool M_StartDemo(M_TITLE *const title)
{
    m_DemoIndex = (m_DemoIndex + 1) % TITLE_DEMO_COUNT;
    const char *const path = m_DemoPaths[m_DemoIndex];
    size_t size;
    const uint8_t *const data = ReplayFiles_Find(path, &size);
    REPLAY_FILE *file = nullptr;
    READER reader;
    if (data != nullptr) {
        Reader_OpenBuffer(&reader, data, size, nullptr);
    }
    if (data == nullptr
        || !Result_Log(Replay_Load(&reader, &file), LOG_LEVEL_WARNING)) {
        LOG_ERROR("Demo Play is not ready");
        title->idle_frames = 0;
        return false;
    }
    SCENE_EVENT_START_ARGS start = {
        .kind = SCENE_EVENT_START_DEMO,
        .demo_fade_frame = m_DemoFadeFrames[m_DemoIndex],
    };
    const bool fits = M_SetReplayPath(&start, path);
    ASSERT(fits);
    Session_SetDifficulty(file->difficulty);
    Session_SetCharacter(file->shot / 2);
    Session_SetShotType(file->shot % 2);
    Session_SetShotIndex(file->shot);
    int32_t slot = 1;
    while (slot < 7 && file->stages[slot] == nullptr) {
        slot++;
    }
    Session_SetStage(slot - 1);
    Replay_Free(file);
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Replay_SetSpeed(REPLAY_SPEED_NORMAL);
    return true;
}

static void M_Push(
    M_TITLE *const title, const M_STATE state, const SCENE_EVENT event)
{
    M_SetState(title, state);
    // The scene starts from the cursor and sets the return as it pops.
    Menu_SetReturn(MENU_RETURN_NONE, title->cursor);
    Scene_Notify(event);
}

// Opens the select of the title menu's entry at the cursor.
static void M_OpenSelect(M_TITLE *const title)
{
    Menu_Interrupt(5);
    Menu_InterruptHelp(2);
    M_Push(title, M_STATE_SELECT, SCENE_EVENT_OPEN_SELECT);
}

static void M_OpenReplays(M_TITLE *const title)
{
    Session_SetPractice(false);
    M_SetState(title, M_STATE_REPLAYS);
    Menu_Interrupt(13);
    Menu_InterruptHelp(2);
}

// Runs the title menu's entry at the cursor. Sets stay when the title menu
// stays and its calc goes on.
static CHAIN_STATUS M_ConfirmTitleEntry(M_TITLE *const title, bool *const stay)
{
    *stay = false;
    switch (title->cursor) {
    case 0:
    case 2:
        Session_SetPractice(title->cursor == 2);
        M_OpenSelect(title);
        return CHAIN_CONTINUE;
    case 1:
        if (Progress_IsAnyExtraUnlocked()) {
            Session_SetPractice(false);
            M_OpenSelect(title);
            return CHAIN_CONTINUE;
        }
        // The original falls through to the replay menu.
        [[fallthrough]];
    case 3:
        M_OpenReplays(title);
        return CHAIN_CONTINUE;
    case 5:
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
        Menu_InterruptHelp(2);
        return CHAIN_REMOVE;
    case 4:
        Scene_Notify(SCENE_EVENT_OPEN_SCORES);
        Menu_InterruptHelp(2);
        return CHAIN_REMOVE;
    case 6:
        title->cursor = 0;
        title->input_lockout = 0;
        title->sub_state = M_SUB_OPEN_OPTIONS;
        title->state_frames = 0;
        // Counts the frames once more, as the original runs the options'
        // calc here.
        M_Count(title);
        break;
    case 7:
        title->sub_state = M_SUB_QUIT;
        title->state_frames = 0;
        Menu_Interrupt(1);
        break;
    default:
        break;
    }
    *stay = true;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_EnterTitle(M_TITLE *const title)
{
    const SCENE previous = title->from;
    if (title->prev_state == M_STATE_TITLE && previous != SCENE_SCORE_BROWSE) {
        Sound_PlayMusic(MENU_MUSIC);
    }
    const M_STATE prev = title->prev_state;
    if (prev == M_STATE_TITLE || prev == M_STATE_SELECT
        || prev == M_STATE_REPLAYS) {
        const RESULT result = Anm_LoadSurface(0, "data/title/title00.jpg");
        if (!IS_OK(result)) {
            return M_FailLoad(result);
        }
    }
    Menu_StartSprites();
    Menu_Interrupt(2);
    Menu_ShowChoice(1, 8, title->cursor);
    title->state_frames = 0;
    title->prev_cursor = -1;
    title->sub_state = M_SUB_MENU;
    title->idle_frames = 0;
    if (g_Session->run.in_replay) {
        M_SetState(title, M_STATE_REPLAYS);
        Menu_Interrupt(13);
        Menu_InterruptHelp(2);
        Session_SetReplay(false);
        return CHAIN_AGAIN;
    }
    if (g_Menu->from_practice) {
        M_OpenSelect(title);
        Menu_SetFromPractice(false);
        return CHAIN_AGAIN;
    }
    Menu_RenderHelp(m_TitleHelp, ARRAY_SIZE(m_TitleHelp));
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateTitleMenu(M_TITLE *const title)
{
    const int32_t moved = Menu_MoveCursor(&title->cursor, 8);
    if (moved != 0) {
        while (!Progress_IsAnyExtraUnlocked() && title->cursor == 1) {
            title->cursor += moved;
        }
        Menu_ShowChoice(1, 8, title->cursor);
    }
    title->idle_frames++;
    if (g_Buttons->word != 0) {
        title->idle_frames = 0;
    }
    if (title->idle_frames > M_IDLE_FRAMES && M_StartDemo(title)) {
        return CHAIN_REMOVE;
    }
    M_ShowHelp(title);
    if (title->input_lockout < 10) {
        return M_Count(title);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        bool stay;
        const CHAIN_STATUS status = M_ConfirmTitleEntry(title, &stay);
        if (!stay) {
            return status;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Menu_SetSprite(Menu_GetSprite(title->cursor + 1), 1);
        title->cursor = 7;
        Menu_SetSprite(Menu_GetSprite(title->cursor + 1), 0);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    return M_Count(title);
}

static CHAIN_STATUS M_UpdateTitle(M_TITLE *const title)
{
    // The original's sequence of the title screen: the entry, the menu, and
    // the fade out of quitting or opening the options.
    switch (title->sub_state) {
    case M_SUB_ENTER: {
        const CHAIN_STATUS status = M_EnterTitle(title);
        if (status != CHAIN_CONTINUE) {
            // The original returns 1 from the switch to another state.
            return status == CHAIN_AGAIN ? CHAIN_CONTINUE : status;
        }
        return M_UpdateTitleMenu(title);
    }
    case M_SUB_MENU:
        return M_UpdateTitleMenu(title);
    case M_SUB_QUIT:
        if (title->state_frames >= 60) {
            Scene_Notify(SCENE_EVENT_SHUTDOWN);
            return CHAIN_REMOVE;
        }
        break;
    case M_SUB_OPEN_OPTIONS:
        if (title->state_frames >= 30) {
            M_Push(title, M_STATE_OPTIONS, SCENE_EVENT_OPEN_OPTIONS);
            return CHAIN_CONTINUE;
        }
        break;
    default:
        break;
    }
    return M_Count(title);
}

static bool M_StagePresent(const M_TITLE *const title, const int32_t index)
{
    return title->replays[title->replay_cursor].summary.stages[index + 1];
}

static void M_CopyReplays(M_TITLE *const title)
{
    title->replay_count = Saves_ListReplays(title->replays);
    title->replay_scan = Saves_GetReplayScan();
}

static void M_ChoosePlayback(M_TITLE *const title)
{
    for (int32_t i = 0; i < 3; i++) {
        Menu_GetSprite(0x9e + i)->pending_interrupt = 21;
    }
    Menu_GetSprite(0x9e + title->cursor)->pending_interrupt = 20;
}

static void M_MarkReplay(M_TITLE *const title, const int16_t interrupt)
{
    Menu_Interrupt(interrupt);
    Menu_GetSprite(title->replay_cursor % M_PAGE + 0x87)->pending_interrupt =
        17;
}

static void M_UpdateReplayList(M_TITLE *const title)
{
    Menu_MoveCursor(&title->cursor, title->replay_count);
    if (title->replay_count > M_PAGE) {
        if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
            title->cursor -= M_PAGE;
            if (title->cursor < 0) {
                title->cursor += title->replay_count;
            }
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
        }
        if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
            title->cursor += M_PAGE;
            if (title->cursor >= title->replay_count) {
                title->cursor -= title->replay_count;
            }
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
        }
    }
    title->replay_cursor = title->cursor;
    if (title->state_frames < 10) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (title->replay_count == 0) {
            return;
        }
        Sound_PlayEffect(SOUND_EFFECT_OK);
        title->sub_state = M_SUB_REPLAY_STAGE;
        M_MarkReplay(title, 15);
        title->cursor = 0;
        while (title->cursor < 7 && !M_StagePresent(title, title->cursor)) {
            title->cursor++;
        }
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        title->sub_state = M_SUB_REPLAY_LEAVE;
        title->state_frames = 0;
        Menu_Interrupt(16);
    }
}

static void M_UpdateReplayStage(M_TITLE *const title)
{
    const int32_t moved = Menu_MoveCursor(&title->cursor, 7);
    if (moved < 0) {
        while (!M_StagePresent(title, title->cursor)) {
            title->cursor--;
            if (title->cursor < 0) {
                title->cursor = 6;
            }
        }
    } else if (moved > 0) {
        while (!M_StagePresent(title, title->cursor)) {
            title->cursor++;
            if (title->cursor >= 7) {
                title->cursor = 0;
            }
        }
    }
    title->replay_stage = title->cursor;
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_MarkReplay(title, 19);
        title->sub_state = M_SUB_REPLAY_PLAYBACK;
        title->cursor = 0;
        M_ChoosePlayback(title);
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        title->sub_state = M_SUB_MENU;
        title->input_lockout = 0;
        Menu_Interrupt(14);
        title->cursor = title->replay_cursor;
    }
}

// Sets the session up to play the replay at path from stage, from 0 for
// stage 1, and notifies SCENE_EVENT_START. A Phantasm replay always starts at
// stage 8. speed is the replay menu's choice.
static RESULT M_SetUpReplay(
    const REPLAY_SUMMARY *const summary, const char *const path,
    const int32_t stage, const REPLAY_SPEED speed)
{
    SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_REPLAY };
    FAIL_IF(!M_SetReplayPath(&start, path), "replay path is too long");
    Session_SetDifficulty(summary->difficulty);
    Session_SetCharacter(summary->shot / 2);
    Session_SetShotType(summary->shot % 2);
    Session_SetShotIndex(summary->shot);
    Session_SetStage(
        g_Session->run.difficulty >= DIFFICULTY_PHANTASM ? 7 : stage);
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Replay_SetSpeed(speed);
    Sound_StopMusic();
    return OK;
}

static CHAIN_STATUS M_UpdateReplayPlayback(M_TITLE *const title)
{
    if (Menu_MoveCursor(&title->cursor, 3) != 0) {
        M_ChoosePlayback(title);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        const SAVED_REPLAY *const replay =
            &title->replays[title->replay_cursor];
        if (Result_Log(
                M_SetUpReplay(
                    &replay->summary, replay->path, title->replay_stage,
                    (REPLAY_SPEED)title->cursor),
                LOG_LEVEL_ERROR)) {
            return CHAIN_REMOVE;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        title->sub_state = M_SUB_REPLAY_STAGE;
        title->input_lockout = 0;
        title->cursor = title->replay_stage;
        M_MarkReplay(title, 15);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateReplays(M_TITLE *const title)
{
    // A list that opened before the scan of the replay directory takes the
    // scanned list once it arrives.
    if (title->replay_scan != Saves_GetReplayScan()) {
        M_CopyReplays(title);
        if (title->cursor >= title->replay_count) {
            title->cursor = 0;
        }
        title->replay_cursor = title->cursor;
    }
    // The original's sequence of the replay screen: the fade in, the list,
    // the stage pick, the playback speed, and the way back.
    switch (title->sub_state) {
    case M_SUB_ENTER:
        if (title->input_lockout == 0) {
            if (title->prev_state != M_STATE_REPLAYS) {
                const RESULT result =
                    Anm_LoadSurface(0, "data/title/select00.jpg");
                if (!IS_OK(result)) {
                    return M_FailLoad(result);
                }
            }
            Menu_Interrupt(14);
            title->cursor = 0;
            title->state_frames = 0;
            Menu_HideHelp();
            M_CopyReplays(title);
            Saves_RequestReplayScan();
        }
        if (title->input_lockout >= 30) {
            title->sub_state = M_SUB_MENU;
            title->state_frames = 0;
        }
        break;
    case M_SUB_MENU:
        M_UpdateReplayList(title);
        break;
    case M_SUB_REPLAY_STAGE:
        M_UpdateReplayStage(title);
        break;
    case M_SUB_REPLAY_PLAYBACK:
        if (M_UpdateReplayPlayback(title) == CHAIN_REMOVE) {
            return CHAIN_REMOVE;
        }
        break;
    case M_SUB_REPLAY_LEAVE:
        if (title->state_frames >= 30) {
            M_SetState(title, M_STATE_TITLE);
            title->cursor = 3;
            return CHAIN_CONTINUE;
        }
        break;
    default:
        break;
    }
    return M_Count(title);
}

static RESULT M_FinishAdded(M_TITLE *title);

static CHAIN_STATUS M_UpdateSplash(M_TITLE *const title)
{
    const uint16_t word = g_Buttons->word & M_SKIP_SPLASH;
    if (title->splash_frames >= 120 && title->splash_frames < 840 && word != 0
        && word != (title->splash_previous & M_SKIP_SPLASH)) {
        title->splash_frames = 840;
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    title->splash_frames++;
    if (title->splash_frames < M_SPLASH_FRAMES) {
        return CHAIN_CONTINUE;
    }
    title->splash = false;
    Anm_FreeSurface(0);
    const RESULT result = M_FinishAdded(title);
    return IS_OK(result) ? CHAIN_CONTINUE : M_FailLoad(result);
}

static CHAIN_STATUS M_UpdateLeave(M_TITLE *const title)
{
    return CHAIN_REMOVE;
}

static CHAIN_STATUS M_UpdatePushed(M_TITLE *const title)
{
    // A scene that popped in this calc asked for the state that runs from
    // the next calc, or for leaving in this one.
    if (g_Menu->return_to == MENU_RETURN_NONE) {
        return CHAIN_CONTINUE;
    }
    if (g_Menu->return_to == MENU_RETURN_LEAVE) {
        return M_UpdateLeave(title);
    }
    title->cursor = g_Menu->cursor;
    M_SetState(title, m_ReturnStates[g_Menu->return_to]);
    return CHAIN_CONTINUE;
}

static const M_SCREEN_STRATEGY m_TitleScreen = {
    .update = M_UpdateTitle,
};

static const M_SCREEN_STRATEGY m_ReplaysScreen = {
    .update = M_UpdateReplays,
};

static const M_SCREEN_STRATEGY m_PushedScreen = {
    .update = M_UpdatePushed,
};

static const M_SCREEN_STRATEGY m_LeaveScreen = {
    .update = M_UpdateLeave,
};

static const M_SCREEN_STRATEGY *const m_Screens[] = {
    [M_STATE_TITLE] = &m_TitleScreen,   [M_STATE_OPTIONS] = &m_PushedScreen,
    [M_STATE_SELECT] = &m_PushedScreen, [M_STATE_REPLAYS] = &m_ReplaysScreen,
    [M_STATE_LEAVE] = &m_LeaveScreen,
};

static CHAIN_STATUS M_Update(void)
{
    M_TITLE *const title = &m_Title;
    if (title->splash) {
        const CHAIN_STATUS status = M_UpdateSplash(title);
        // The original runs the splash inside the calc that adds the
        // title, so the title's first update follows the splash's last
        // frame in the same calc.
        if (title->splash || status != CHAIN_CONTINUE) {
            return status;
        }
    }
    const CHAIN_STATUS status = m_Screens[title->state]->update(title);
    if (status == CHAIN_REMOVE) {
        return CHAIN_REMOVE;
    }
    Menu_Step();
    return status;
}

static void M_DrawSplash(const M_TITLE *const title)
{
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    const int32_t frame = title->splash_frames;
    const GFX_RECT screen = { 0, 0, 640, 480 };
    if (frame < 60) {
        Anm_DrawRect(screen, (uint32_t)((60 - frame) * 255 / 60) << 24);
    } else if (frame > 840) {
        Anm_DrawRect(screen, (uint32_t)((frame - 840) * 255 / 60) << 24);
    }
}

static void M_SetRowColor(const bool chosen, const uint32_t other)
{
    Ascii_SetColor(chosen ? COLOR_WHITE : other);
}

static void M_DrawReplays(const M_TITLE *const title)
{
    const ANM_VM *text = &g_Menu->sprites[0x86];
    Ascii_AddString(text->pos, g_Strings[STRING_MENU_REPLAY_HEADER]);
    const int32_t top = title->replay_cursor - title->replay_cursor % M_PAGE;
    for (int32_t j = top; j < top + M_PAGE && j < title->replay_count; j++) {
        const SAVED_REPLAY *const replay = &title->replays[j];
        text++;
        Ascii_SetHighlight(j == title->replay_cursor);
        M_SetRowColor(
            j == title->replay_cursor, COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
        Ascii_AddFormat(
            text->pos, g_Strings[STRING_MENU_REPLAY], replay->label,
            replay->summary.name, replay->summary.date,
            M_StringName(m_ShotNames, 6, replay->summary.shot),
            M_Name(m_DifficultyNames, 6, replay->summary.difficulty));
    }
    if (title->sub_state == M_SUB_REPLAY_STAGE
        || title->sub_state == M_SUB_REPLAY_PLAYBACK) {
        const REPLAY_SUMMARY *const summary =
            &title->replays[title->replay_cursor].summary;
        Ascii_SetColor(COLOR_WHITE);
        Ascii_SetHighlight(false);
        if (isnan(summary->slowdown) && signbit(summary->slowdown)) {
            Ascii_AddString(g_Menu->sprites[0x85].pos, "       -nan(ind)%");
        } else {
            Ascii_AddFormat(
                g_Menu->sprites[0x85].pos, "       %2.3f%%",
                (double)summary->slowdown);
        }
        Ascii_AddString(
            g_Menu->sprites[0x96].pos, g_Strings[STRING_MENU_STAGE_HEADER]);
        for (int32_t i = 0; i < 7; i++) {
            const bool chosen = i == title->replay_stage;
            if (title->sub_state != M_SUB_REPLAY_PLAYBACK) {
                Ascii_SetHighlight(chosen);
                M_SetRowColor(chosen, COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
            } else {
                Ascii_SetColor(
                    chosen //
                        ? COLOR_ARGB(0x60, 0xff, 0xff, 0xff)
                        : COLOR_ARGB(0x60, 0x80, 0x80, 0x80));
            }
            const char *const name =
                i < 6 || summary->difficulty <= DIFFICULTY_EXTRA
                ? m_StageNames[i]
                : m_StageNames[7];
            const VEC3 pos = g_Menu->sprites[0x97 + i].pos;
            if (summary->stages[i + 1]) {
                Ascii_AddFormat(
                    pos, g_Strings[STRING_MENU_STAGE], name,
                    summary->stage_scores[i + 1]);
            } else {
                Ascii_AddFormat(pos, g_Strings[STRING_MENU_STAGE_EMPTY], name);
            }
        }
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
}

static void M_Draw(void)
{
    M_TITLE *const title = &m_Title;
    if (title->splash) {
        M_DrawSplash(title);
        return;
    }
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    if (title->state == M_STATE_REPLAYS) {
        M_DrawReplays(title);
    }
    Menu_Draw();
}

// Runs the part of the original's InitTitleScene after the Phantasm splash.
static RESULT M_FinishAdded(M_TITLE *const title)
{
    title->state = M_STATE_TITLE;
    const SCENE previous = title->from;
    switch (previous) {
    case SCENE_GAMEPLAY:
    case SCENE_SCORE_ENTRY:
        title->cursor = g_Session->run.difficulty >= DIFFICULTY_EXTRA;
        break;
    case SCENE_SCORE_BROWSE:
        title->cursor = 4;
        break;
    case SCENE_MUSIC_ROOM:
        title->cursor = 5;
        break;
    default:
        title->cursor = 0;
        break;
    }
    if (g_Session->run.in_practice) {
        title->cursor = 2;
        Menu_SetFromPractice(true);
    }
    Session_SetPractice(false);
    if (previous != SCENE_NONE) {
        ScreenEffect_DrawLoading();
    }
    MUST(Anm_Load(0x20, "data/title01.anm", 0x900));
    if (!g_Session->run.in_demo) {
        ScreenEffect_FadeIn(70, 0xffffff);
    }
    Menu_StartHelp();
    Session_SetDemo(false);
    return OK;
}

static RESULT M_Init(void)
{
    m_DemoIndex = TITLE_DEMO_COUNT - 1;
    m_PhantasmWasOpen = true;
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    M_TITLE *const title = &m_Title;
    *title = (M_TITLE) {};
    Menu_Clear();
    title->from = from;
    GameTime_Resume();
    if (g_Session->run.in_replay) {
        Session_SetCharacter(CHARACTER_REIMU);
        Session_SetShotIndex(0);
    }
    if (g_Session->run.in_demo) {
        Session_SetReplay(false);
    }
    Progress_LoadTitleProgress();
    if (g_Progress->play_stats.play_hours < 7) {
        Session_SetMaxContinues(3);
    } else if (g_Progress->play_stats.play_hours < 14) {
        Session_SetMaxContinues(4);
    } else {
        Session_SetMaxContinues(5);
    }
    Progress_UnlockPhantasm();
    const bool open = Progress_IsAnyPhantasmUnlocked();
    if (!m_PhantasmWasOpen && open) {
        m_PhantasmWasOpen = open;
        Result_Log(
            Anm_LoadSurface(0, "data/title/phantasm.jpg"), LOG_LEVEL_WARNING);
        title->splash = true;
        title->splash_frames = 0;
        title->splash_previous = g_Buttons->previous_word;
        title->added = true;
        return OK;
    }
    m_PhantasmWasOpen = open;
    MUST(M_FinishAdded(title));
    title->added = true;
    return OK;
}

static void M_End(const SCENE to)
{
    M_TITLE *const title = &m_Title;
    for (int32_t i = 0x20; i <= 0x29; i++) {
        Anm_Free(i);
    }
    Anm_FreeSurface(0);
    title->added = false;
    // The original removes the game manager on this switch, which caps the
    // score.
    if (to == SCENE_ENDING) {
        Session_EndScore();
        Ascii_Reset();
    }
}

const char *Title_GetDemoPath(const int32_t index)
{
    return m_DemoPaths[index];
}

bool Title_IsIdle(void)
{
    return m_Title.added
        && ((m_Title.state == M_STATE_TITLE && m_Title.sub_state == M_SUB_MENU)
            || m_Title.state == M_STATE_REPLAYS);
}

bool Title_IsSplashing(void)
{
    return m_Title.added && m_Title.splash;
}

const SCENE_STRATEGY g_SceneTitle = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
