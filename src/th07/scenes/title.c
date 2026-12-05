#include "th07/scenes/title.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/game_manager.h"
#include "th07/game_time.h"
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

#include <string.h>

#define M_CALC_PRIORITY 3
#define M_DRAW_PRIORITY 0
#define M_VM_COUNT 0xa4
#define M_HELP_COUNT 0xe
#define M_IDLE_FRAMES 900
#define M_SPLASH_FRAMES 900
#define M_PAGE 15
#define M_TITLE_MUSIC "bgm/th07_01.mid"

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
    [TITLE_RETURN_MENU] = M_STATE_TITLE,
    [TITLE_RETURN_LEAVE] = M_STATE_LEAVE,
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
    ANM_VM sprites[M_VM_COUNT];
    bool sprites_started;
    ANM_VM help_sprites[M_HELP_COUNT];
    int32_t help; // the help sprite shown, or -1 for none
    int32_t cursor;
    int32_t prev_cursor;
    M_STATE state;
    M_STATE prev_state;
    // Holds the state that a popping scene asked for, or the pushed one's.
    M_STATE next_state;
    int32_t sub_state;
    int32_t state_frames;
    int32_t input_lockout;
    int32_t idle_frames;
    bool returning_from_practice;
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
} M_MENU;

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

static M_MENU m_Menu;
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

void Title_SetSprite(ANM_VM *const vm, const int32_t variant)
{
    Anm_SetSprite(vm, vm->base_sprite + variant);
}

void Title_Highlight(
    const int32_t first, const int32_t count, const int32_t chosen)
{
    for (int32_t i = 0; i < count; i++) {
        Title_SetSprite(&m_Menu.sprites[first + i], 1);
    }
    Title_SetSprite(&m_Menu.sprites[first + chosen], 0);
}

void Title_Interrupt(const int16_t interrupt)
{
    Anm_SendInterrupt(m_Menu.sprites, M_VM_COUNT, interrupt);
}

static void M_InterruptHelp(M_MENU *const menu, const int16_t interrupt)
{
    if (menu->help >= 0) {
        menu->help_sprites[menu->help].pending_interrupt = interrupt;
    }
}

void Title_RenderHelp(const STRING *const texts, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        Result_Log(
            Anm_RenderTextCentered(
                &m_Menu.help_sprites[i], 0xfff0e0, 0x300000, "%s",
                g_Strings[texts[i]]),
            LOG_LEVEL_WARNING);
    }
}

void Title_ShowHelp(const int32_t index)
{
    m_Menu.help = index;
    m_Menu.help_sprites[index].pending_interrupt = 1;
}

void Title_HideHelp(void)
{
    m_Menu.help = -1;
}

static void M_ShowHelp(M_MENU *const menu)
{
    if (menu->prev_cursor != menu->cursor) {
        Title_ShowHelp(menu->cursor);
    }
    menu->prev_cursor = menu->cursor;
}

static void M_SetState(M_MENU *const menu, const M_STATE state)
{
    menu->prev_state = menu->state;
    menu->state = state;
    menu->state_frames = 0;
    menu->input_lockout = 0;
    menu->sub_state = M_SUB_ENTER;
}

static CHAIN_STATUS M_Count(M_MENU *const menu)
{
    menu->state_frames++;
    menu->input_lockout++;
    return CHAIN_CONTINUE;
}

int32_t Title_MoveCursor(int32_t *const cursor, const int32_t count)
{
    if (count == 0) {
        return 0;
    }
    int32_t moved;
    if (Buttons_Repeated(BUTTONS_MASK_up)) {
        (*cursor)--;
        moved = -1;
    } else if (Buttons_Repeated(BUTTONS_MASK_down)) {
        (*cursor)++;
        moved = 1;
    } else {
        return 0;
    }
    Sound_Queue(SOUND_SELECT);
    if (*cursor < 0) {
        *cursor = count - 1;
    }
    if (*cursor >= count) {
        *cursor = 0;
    }
    return moved;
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

static bool M_StartDemo(M_MENU *const menu)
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
        || !Result_Log(Replay_Read(&reader, &file), LOG_LEVEL_WARNING)) {
        LOG_ERROR("Demo Play is not ready");
        menu->idle_frames = 0;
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
    M_MENU *const menu, const M_STATE state, const SCENE_EVENT event)
{
    M_SetState(menu, state);
    menu->next_state = state;
    Scene_Notify(event);
}

// Opens the select of the title menu's entry at the cursor.
static void M_OpenSelect(M_MENU *const menu)
{
    Title_Interrupt(5);
    M_InterruptHelp(menu, 2);
    M_Push(menu, M_STATE_SELECT, SCENE_EVENT_OPEN_SELECT);
}

static void M_OpenReplays(M_MENU *const menu)
{
    Session_SetPractice(false);
    M_SetState(menu, M_STATE_REPLAYS);
    Title_Interrupt(13);
    M_InterruptHelp(menu, 2);
}

// Runs the title menu's entry at the cursor. Sets stay when the title menu
// stays and its calc goes on.
static CHAIN_STATUS M_ConfirmTitleEntry(M_MENU *const menu, bool *const stay)
{
    *stay = false;
    switch (menu->cursor) {
    case 0:
    case 2:
        Session_SetPractice(menu->cursor == 2);
        M_OpenSelect(menu);
        return CHAIN_CONTINUE;
    case 1:
        if (Progress_IsAnyExtraUnlocked()) {
            Session_SetPractice(false);
            M_OpenSelect(menu);
            return CHAIN_CONTINUE;
        }
        // The original falls through to the replay menu.
        [[fallthrough]];
    case 3:
        M_OpenReplays(menu);
        return CHAIN_CONTINUE;
    case 5:
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
        M_InterruptHelp(menu, 2);
        return CHAIN_REMOVE;
    case 4:
        Scene_Notify(SCENE_EVENT_OPEN_SCORES);
        M_InterruptHelp(menu, 2);
        return CHAIN_REMOVE;
    case 6:
        menu->cursor = 0;
        menu->input_lockout = 0;
        menu->sub_state = M_SUB_OPEN_OPTIONS;
        menu->state_frames = 0;
        // Counts the frames once more, as the original runs the options'
        // calc here.
        M_Count(menu);
        break;
    case 7:
        menu->sub_state = M_SUB_QUIT;
        menu->state_frames = 0;
        Title_Interrupt(1);
        break;
    default:
        break;
    }
    *stay = true;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_EnterTitle(M_MENU *const menu)
{
    const SCENE previous = menu->from;
    if (menu->prev_state == M_STATE_TITLE && previous != SCENE_SCORE_BROWSE) {
        Sound_PlayMusic(M_TITLE_MUSIC);
    }
    const M_STATE prev = menu->prev_state;
    if (prev == M_STATE_TITLE || prev == M_STATE_SELECT
        || prev == M_STATE_REPLAYS) {
        const RESULT result = Anm_LoadSurface(0, "data/title/title00.jpg");
        if (!IS_OK(result)) {
            return M_FailLoad(result);
        }
    }
    if (!menu->sprites_started) {
        menu->sprites_started = true;
        Anm_StartVmSeries(menu->sprites, 0x900, M_VM_COUNT);
    }
    Title_Interrupt(2);
    Title_Highlight(1, 8, menu->cursor);
    menu->state_frames = 0;
    menu->prev_cursor = -1;
    menu->sub_state = M_SUB_MENU;
    menu->idle_frames = 0;
    if (g_Session->run.in_replay) {
        M_SetState(menu, M_STATE_REPLAYS);
        Title_Interrupt(13);
        M_InterruptHelp(menu, 2);
        Session_SetReplay(false);
        return CHAIN_AGAIN;
    }
    if (menu->returning_from_practice) {
        M_OpenSelect(menu);
        menu->returning_from_practice = false;
        return CHAIN_AGAIN;
    }
    Title_RenderHelp(m_TitleHelp, ARRAY_SIZE(m_TitleHelp));
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateTitleMenu(M_MENU *const menu)
{
    const int32_t moved = Title_MoveCursor(&menu->cursor, 8);
    if (moved != 0) {
        while (!Progress_IsAnyExtraUnlocked() && menu->cursor == 1) {
            menu->cursor += moved;
        }
        Title_Highlight(1, 8, menu->cursor);
    }
    menu->idle_frames++;
    if (g_Buttons->word != 0) {
        menu->idle_frames = 0;
    }
    if (menu->idle_frames > M_IDLE_FRAMES && M_StartDemo(menu)) {
        return CHAIN_REMOVE;
    }
    M_ShowHelp(menu);
    if (menu->input_lockout < 10) {
        return M_Count(menu);
    }
    if (Buttons_Pressed(BUTTONS_MASK_ok)) {
        Sound_Queue(SOUND_OK);
        bool stay;
        const CHAIN_STATUS status = M_ConfirmTitleEntry(menu, &stay);
        if (!stay) {
            return status;
        }
    }
    if (Buttons_Pressed(BUTTONS_MASK_cancel)) {
        Title_SetSprite(&menu->sprites[menu->cursor + 1], 1);
        menu->cursor = 7;
        Title_SetSprite(&menu->sprites[menu->cursor + 1], 0);
        Sound_Queue(SOUND_CANCEL);
    }
    return M_Count(menu);
}

static CHAIN_STATUS M_UpdateTitle(M_MENU *const menu)
{
    switch (menu->sub_state) {
    case M_SUB_ENTER: {
        const CHAIN_STATUS status = M_EnterTitle(menu);
        if (status != CHAIN_CONTINUE) {
            // The original returns 1 from the switch to another state.
            return status == CHAIN_AGAIN ? CHAIN_CONTINUE : status;
        }
        return M_UpdateTitleMenu(menu);
    }
    case M_SUB_MENU:
        return M_UpdateTitleMenu(menu);
    case M_SUB_QUIT:
        if (menu->state_frames >= 60) {
            Scene_Notify(SCENE_EVENT_SHUTDOWN);
            return CHAIN_REMOVE;
        }
        break;
    case M_SUB_OPEN_OPTIONS:
        if (menu->state_frames >= 30) {
            M_Push(menu, M_STATE_OPTIONS, SCENE_EVENT_OPEN_OPTIONS);
            return CHAIN_CONTINUE;
        }
        break;
    default:
        break;
    }
    return M_Count(menu);
}

static bool M_StagePresent(const M_MENU *const menu, const int32_t index)
{
    return menu->replays[menu->replay_cursor].summary.stages[index + 1];
}

static void M_CopyReplays(M_MENU *const menu)
{
    menu->replay_count = Saves_ListReplays(menu->replays);
    menu->replay_scan = Saves_GetReplayScan();
}

static void M_ChoosePlayback(M_MENU *const menu)
{
    for (int32_t i = 0; i < 3; i++) {
        menu->sprites[0x9e + i].pending_interrupt = 21;
    }
    menu->sprites[0x9e + menu->cursor].pending_interrupt = 20;
}

static void M_MarkReplay(M_MENU *const menu, const int16_t interrupt)
{
    Title_Interrupt(interrupt);
    menu->sprites[menu->replay_cursor % M_PAGE + 0x87].pending_interrupt = 17;
}

static void M_UpdateReplayList(M_MENU *const menu)
{
    Title_MoveCursor(&menu->cursor, menu->replay_count);
    if (menu->replay_count > M_PAGE) {
        if (Buttons_Repeated(BUTTONS_MASK_left)) {
            menu->cursor -= M_PAGE;
            if (menu->cursor < 0) {
                menu->cursor += menu->replay_count;
            }
            Sound_Queue(SOUND_SELECT);
        }
        if (Buttons_Repeated(BUTTONS_MASK_right)) {
            menu->cursor += M_PAGE;
            if (menu->cursor >= menu->replay_count) {
                menu->cursor -= menu->replay_count;
            }
            Sound_Queue(SOUND_SELECT);
        }
    }
    menu->replay_cursor = menu->cursor;
    if (menu->state_frames < 10) {
        return;
    }
    if (Buttons_Pressed(BUTTONS_MASK_ok)) {
        if (menu->replay_count == 0) {
            return;
        }
        Sound_Queue(SOUND_OK);
        menu->sub_state = M_SUB_REPLAY_STAGE;
        M_MarkReplay(menu, 15);
        menu->cursor = 0;
        while (menu->cursor < 7 && !M_StagePresent(menu, menu->cursor)) {
            menu->cursor++;
        }
        return;
    }
    if (Buttons_Pressed(BUTTONS_MASK_cancel)) {
        Sound_Queue(SOUND_CANCEL);
        menu->sub_state = M_SUB_REPLAY_LEAVE;
        menu->state_frames = 0;
        Title_Interrupt(16);
    }
}

static void M_UpdateReplayStage(M_MENU *const menu)
{
    const int32_t moved = Title_MoveCursor(&menu->cursor, 7);
    if (moved < 0) {
        while (!M_StagePresent(menu, menu->cursor)) {
            menu->cursor--;
            if (menu->cursor < 0) {
                menu->cursor = 6;
            }
        }
    } else if (moved > 0) {
        while (!M_StagePresent(menu, menu->cursor)) {
            menu->cursor++;
            if (menu->cursor >= 7) {
                menu->cursor = 0;
            }
        }
    }
    menu->replay_stage = menu->cursor;
    if (Buttons_Pressed(BUTTONS_MASK_ok)) {
        M_MarkReplay(menu, 19);
        menu->sub_state = M_SUB_REPLAY_PLAYBACK;
        menu->cursor = 0;
        M_ChoosePlayback(menu);
        return;
    }
    if (Buttons_Pressed(BUTTONS_MASK_cancel)) {
        menu->sub_state = M_SUB_MENU;
        menu->input_lockout = 0;
        Title_Interrupt(14);
        menu->cursor = menu->replay_cursor;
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

static CHAIN_STATUS M_UpdateReplayPlayback(M_MENU *const menu)
{
    if (Title_MoveCursor(&menu->cursor, 3) != 0) {
        M_ChoosePlayback(menu);
    }
    if (Buttons_Pressed(BUTTONS_MASK_ok)) {
        const SAVED_REPLAY *const replay = &menu->replays[menu->replay_cursor];
        if (Result_Log(
                M_SetUpReplay(
                    &replay->summary, replay->path, menu->replay_stage,
                    (REPLAY_SPEED)menu->cursor),
                LOG_LEVEL_ERROR)) {
            return CHAIN_REMOVE;
        }
    }
    if (Buttons_Pressed(BUTTONS_MASK_cancel)) {
        menu->sub_state = M_SUB_REPLAY_STAGE;
        menu->input_lockout = 0;
        menu->cursor = menu->replay_stage;
        M_MarkReplay(menu, 15);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateReplays(M_MENU *const menu)
{
    // A list that opened before the scan of the replay directory takes the
    // scanned list once it arrives.
    if (menu->replay_scan != Saves_GetReplayScan()) {
        M_CopyReplays(menu);
        if (menu->cursor >= menu->replay_count) {
            menu->cursor = 0;
        }
        menu->replay_cursor = menu->cursor;
    }
    switch (menu->sub_state) {
    case M_SUB_ENTER:
        if (menu->input_lockout == 0) {
            if (menu->prev_state != M_STATE_REPLAYS) {
                const RESULT result =
                    Anm_LoadSurface(0, "data/title/select00.jpg");
                if (!IS_OK(result)) {
                    return M_FailLoad(result);
                }
            }
            Title_Interrupt(14);
            menu->cursor = 0;
            menu->state_frames = 0;
            menu->help = -1;
            M_CopyReplays(menu);
            Saves_RequestReplayScan();
        }
        if (menu->input_lockout >= 30) {
            menu->sub_state = M_SUB_MENU;
            menu->state_frames = 0;
        }
        break;
    case M_SUB_MENU:
        M_UpdateReplayList(menu);
        break;
    case M_SUB_REPLAY_STAGE:
        M_UpdateReplayStage(menu);
        break;
    case M_SUB_REPLAY_PLAYBACK:
        if (M_UpdateReplayPlayback(menu) == CHAIN_REMOVE) {
            return CHAIN_REMOVE;
        }
        break;
    case M_SUB_REPLAY_LEAVE:
        if (menu->state_frames >= 30) {
            M_SetState(menu, M_STATE_TITLE);
            menu->cursor = 3;
            return CHAIN_CONTINUE;
        }
        break;
    default:
        break;
    }
    return M_Count(menu);
}

static RESULT M_FinishAdded(M_MENU *menu);

static CHAIN_STATUS M_UpdateSplash(M_MENU *const menu)
{
    const uint16_t word = g_Buttons->word & M_SKIP_SPLASH;
    if (menu->splash_frames >= 120 && menu->splash_frames < 840 && word != 0
        && word != (menu->splash_previous & M_SKIP_SPLASH)) {
        menu->splash_frames = 840;
        Sound_Queue(SOUND_OK);
    }
    menu->splash_frames++;
    if (menu->splash_frames < M_SPLASH_FRAMES) {
        return CHAIN_CONTINUE;
    }
    menu->splash = false;
    Anm_FreeSurface(0);
    const RESULT result = M_FinishAdded(menu);
    return IS_OK(result) ? CHAIN_CONTINUE : M_FailLoad(result);
}

static CHAIN_STATUS M_RunState(M_MENU *const menu)
{
    switch (menu->state) {
    case M_STATE_TITLE:
        return M_UpdateTitle(menu);
    case M_STATE_REPLAYS:
        return M_UpdateReplays(menu);
    case M_STATE_OPTIONS:
    case M_STATE_SELECT:
        // A scene that popped in this calc asked for the state that runs
        // from the next calc, or for leaving in this one.
        if (menu->next_state == menu->state) {
            break;
        }
        if (menu->next_state == M_STATE_LEAVE) {
            return CHAIN_REMOVE;
        }
        M_SetState(menu, menu->next_state);
        break;
    case M_STATE_LEAVE:
        return CHAIN_REMOVE;
    }
    return CHAIN_CONTINUE;
}

void Title_Step(void)
{
    M_MENU *const menu = &m_Menu;
    if (menu->sprites_started) {
        Anm_StepVms(menu->sprites, M_VM_COUNT);
    }
    if (menu->help >= 0) {
        Anm_Step(&menu->help_sprites[menu->help]);
    }
}

static CHAIN_STATUS M_Update(void)
{
    M_MENU *const menu = &m_Menu;
    if (menu->splash) {
        const CHAIN_STATUS status = M_UpdateSplash(menu);
        // The original runs the splash inside the calc that adds the
        // title, so the title's first update follows the splash's last
        // frame in the same calc.
        if (menu->splash || status != CHAIN_CONTINUE) {
            return status;
        }
    }
    const CHAIN_STATUS status = M_RunState(menu);
    if (status == CHAIN_REMOVE) {
        return CHAIN_REMOVE;
    }
    Title_Step();
    return status;
}

static ANM_DRAW M_ScreenDraw(const uint32_t part)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    draw.part = part;
    return draw;
}

static bool M_HasTexture(const ANM_VM *const vm)
{
    return vm->sprite_data != nullptr && vm->sprite_data->slot >= 0
        && Anm_GetTexture(vm->sprite_data->slot) != nullptr;
}

static void M_DrawSplash(const M_MENU *const menu)
{
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    const int32_t frame = menu->splash_frames;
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

static void M_DrawReplays(const M_MENU *const menu)
{
    const ANM_VM *text = &menu->sprites[0x86];
    Ascii_AddString(text->pos, g_Strings[STRING_MENU_REPLAY_HEADER]);
    const int32_t top = menu->replay_cursor - menu->replay_cursor % M_PAGE;
    for (int32_t j = top; j < top + M_PAGE && j < menu->replay_count; j++) {
        const SAVED_REPLAY *const replay = &menu->replays[j];
        text++;
        Ascii_SetHighlight(j == menu->replay_cursor);
        M_SetRowColor(
            j == menu->replay_cursor, COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
        Ascii_AddFormat(
            text->pos, g_Strings[STRING_MENU_REPLAY], replay->label,
            replay->summary.name, replay->summary.date,
            M_StringName(m_ShotNames, 6, replay->summary.shot),
            M_Name(m_DifficultyNames, 6, replay->summary.difficulty));
    }
    if (menu->sub_state == M_SUB_REPLAY_STAGE
        || menu->sub_state == M_SUB_REPLAY_PLAYBACK) {
        const REPLAY_SUMMARY *const summary =
            &menu->replays[menu->replay_cursor].summary;
        Ascii_SetColor(COLOR_WHITE);
        Ascii_SetHighlight(false);
        Ascii_AddFormat(
            menu->sprites[0x85].pos, "       %2.3f%%",
            (double)summary->slowdown);
        Ascii_AddString(
            menu->sprites[0x96].pos, g_Strings[STRING_MENU_STAGE_HEADER]);
        for (int32_t i = 0; i < 7; i++) {
            const bool chosen = i == menu->replay_stage;
            if (menu->sub_state != M_SUB_REPLAY_PLAYBACK) {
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
            const VEC3 pos = menu->sprites[0x97 + i].pos;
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
    M_MENU *const menu = &m_Menu;
    if (menu->splash) {
        M_DrawSplash(menu);
        return;
    }
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    if (menu->state == M_STATE_REPLAYS) {
        M_DrawReplays(menu);
    }
    for (int32_t i = 0; i < M_VM_COUNT; i++) {
        if (M_HasTexture(&menu->sprites[i])) {
            ANM_VM vm = menu->sprites[i];
            vm.pos = Vec3_Add(vm.pos, vm.pos_offset);
            const ANM_DRAW draw = M_ScreenDraw((uint32_t)i);
            if (vm.rotation.z != 0.0f) {
                Anm_Draw(&vm, &draw);
            } else {
                Anm_DrawUnrotated(&vm, &draw);
            }
        }
    }
    if (menu->help >= 0) {
        const ANM_DRAW draw = M_ScreenDraw(M_VM_COUNT);
        Anm_DrawUnrotated(&menu->help_sprites[menu->help], &draw);
    }
}

// Runs the part of the original's InitTitleScene after the Phantasm splash.
static RESULT M_FinishAdded(M_MENU *const menu)
{
    menu->state = M_STATE_TITLE;
    const SCENE previous = menu->from;
    switch (previous) {
    case SCENE_GAMEPLAY:
    case SCENE_SCORE_ENTRY:
        menu->cursor = g_Session->run.difficulty >= DIFFICULTY_EXTRA;
        break;
    case SCENE_SCORE_BROWSE:
        menu->cursor = 4;
        break;
    case SCENE_MUSIC_ROOM:
        menu->cursor = 5;
        break;
    default:
        menu->cursor = 0;
        break;
    }
    menu->returning_from_practice = false;
    if (g_Session->run.in_practice) {
        menu->cursor = 2;
        menu->returning_from_practice = true;
    }
    Session_SetPractice(false);
    MUST(Anm_Load(0x20, "data/title01.anm", 0x900));
    if (!g_Session->run.in_demo) {
        ScreenEffect_FadeIn(70, 0xffffff);
    }
    for (int32_t i = 0; i < M_HELP_COUNT; i++) {
        ANM_VM *const vm = &menu->help_sprites[i];
        Anm_StartScript(vm, 0x706);
        Anm_SetSprite(vm, vm->sprite + i);
    }
    menu->help = 0;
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
    M_MENU *const menu = &m_Menu;
    *menu = (M_MENU) {};
    for (int32_t i = 0; i < M_VM_COUNT; i++) {
        Anm_ClearVm(&menu->sprites[i]);
    }
    for (int32_t i = 0; i < M_HELP_COUNT; i++) {
        Anm_ClearVm(&menu->help_sprites[i]);
    }
    menu->help = -1;
    menu->from = from;
    GameManager_ClosePause();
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
        menu->splash = true;
        menu->splash_frames = 0;
        menu->splash_previous = g_Buttons->previous_word;
        menu->added = true;
        return OK;
    }
    m_PhantasmWasOpen = open;
    MUST(M_FinishAdded(menu));
    menu->added = true;
    return OK;
}

static void M_End(const SCENE to)
{
    M_MENU *const menu = &m_Menu;
    for (int32_t i = 0x20; i <= 0x29; i++) {
        Anm_Free(i);
    }
    Anm_FreeSurface(0);
    menu->added = false;
    // The original removes the game manager on this switch.
    if (to == SCENE_ENDING) {
        GameManager_Remove();
        Ascii_Reset();
    }
}

const char *Title_GetDemoPath(const int32_t index)
{
    return m_DemoPaths[index];
}

bool Title_IsIdle(void)
{
    return m_Menu.added
        && ((m_Menu.state == M_STATE_TITLE && m_Menu.sub_state == M_SUB_MENU)
            || m_Menu.state == M_STATE_REPLAYS);
}

bool Title_IsSplashing(void)
{
    return m_Menu.added && m_Menu.splash;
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

ANM_VM *Title_GetSprite(const int32_t index)
{
    return &m_Menu.sprites[index];
}

int32_t Title_GetCursor(void)
{
    return m_Menu.cursor;
}

bool Title_IsReturningFromPractice(void)
{
    return m_Menu.returning_from_practice;
}

void Title_Return(const TITLE_RETURN to, const int32_t cursor)
{
    m_Menu.next_state = m_ReturnStates[to];
    m_Menu.cursor = cursor;
}
