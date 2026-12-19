#include "th06/scenes/title.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/game_time.h"
#include "th06/menu.h"
#include "th06/progress.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/settings.h"
#include "th06/sound.h"
#include "th06/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 0
#define M_IDLE_FRAMES 720
#define M_DEMO_FADE_FRAME 3600 // the calc on which the demo fades out

// The options and the select run pushed over the title while it is in
// M_STATE_PUSHED; M_STATE_LEAVE removes the title.
typedef enum {
    M_STATE_START,
    M_STATE_WAIT_FOR_KEY,
    M_STATE_TITLE_MENU,
    M_STATE_QUIT,
    M_STATE_SCORES,
    M_STATE_MUSIC_ROOM,
    M_STATE_OPEN_SELECT,
    M_STATE_CLOSE_SELECT,
    M_STATE_OPEN_REPLAYS,
    M_STATE_REPLAYS,
    M_STATE_CLOSE_REPLAYS,
    M_STATE_REPLAY_STAGE,
    M_STATE_PUSHED,
    M_STATE_LEAVE,
} M_STATE;

typedef struct {
    int32_t cursor;
    int32_t replay_cursor;
    int32_t replay_count;
    M_STATE state;
    int32_t state_frames;
    int32_t idle_frames;
    uint32_t fade_from_color;
    uint32_t fade_to_color;
    int32_t fade_frame;
    int32_t fade_in_frames;
    int32_t fade_out_frames;
    SAVED_REPLAY replays[SAVED_REPLAY_COUNT];
    int32_t replay_scan;
    bool added;
} M_TITLE;

// Runs one screen of the title, for each state that the screen spans.
typedef struct {
    // Runs the calc of the state. CHAIN_REMOVE leaves the title before the
    // sprites step.
    CHAIN_STATUS (*update)(M_TITLE *title);
} M_SCREEN_STRATEGY;

static const STRING m_StageNames[7] = {
    STRING_MENU_STAGE_1,     STRING_MENU_STAGE_2, STRING_MENU_STAGE_3,
    STRING_MENU_STAGE_4,     STRING_MENU_STAGE_5, STRING_MENU_STAGE_6,
    STRING_MENU_STAGE_EXTRA,
};

static const STRING m_ShotTypeNames[4] = {
    STRING_MENU_SHOT_TYPE_REIMU_A,
    STRING_MENU_SHOT_TYPE_REIMU_B,
    STRING_MENU_SHOT_TYPE_MARISA_A,
    STRING_MENU_SHOT_TYPE_MARISA_B,
};

static const STRING m_DifficultyNames[5] = {
    STRING_MENU_DIFFICULTY_EASY,  STRING_MENU_DIFFICULTY_NORMAL,
    STRING_MENU_DIFFICULTY_HARD,  STRING_MENU_DIFFICULTY_LUNATIC,
    STRING_MENU_DIFFICULTY_EXTRA,
};

static const M_STATE m_ReturnStates[] = {
    [MENU_RETURN_MENU] = M_STATE_TITLE_MENU,
    [MENU_RETURN_CLOSE] = M_STATE_CLOSE_SELECT,
    [MENU_RETURN_LEAVE] = M_STATE_LEAVE,
};

static M_TITLE m_Title;
// Remembers that the first title played its music. The original plays it
// on the first start only after its three-second wait.
static bool m_MusicStarted;

static RESULT M_LoadTitleResources(M_TITLE *const title)
{
    for (int32_t i = 0x1b; i <= 0x24; i++) {
        Anm_Free(i);
    }
    MUST(Anm_Load(0x15, "data/title01.anm", 0x100));
    MUST(Anm_Load(0x18, "data/title02.anm", 0x11b));
    MUST(Anm_Load(0x19, "data/title03.anm", 0x11f));
    MUST(Anm_Load(0x1a, "data/title04.anm", 0x122));
    MUST(Anm_Load(0x16, "data/title01s.anm", 0x17a));
    MUST(Anm_Load(0x17, "data/title04s.anm", 0x195));
    Menu_StartSprites(0, 0x100, 0x50, false);
    return Anm_LoadSurface(0, "data/title/title00.jpg");
}

static RESULT M_LoadReplayResources(M_TITLE *const title)
{
    for (int32_t i = 0x15; i <= 0x1a; i++) {
        Anm_Free(i);
    }
    MUST(Anm_LoadSurface(0, "data/title/select00.jpg"));
    MUST(Anm_Load(0x24, "data/replay00.anm", 0x160));
    Menu_StartSprites(0x60, 0x160, 0x1a, true);
    return OK;
}

// Quits after a file failed to load, as the original does.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_REMOVE;
}

static CHAIN_STATUS M_StartTitle(M_TITLE *const title)
{
    const RESULT result = M_LoadTitleResources(title);
    if (!IS_OK(result)) {
        return M_FailLoad(result);
    }
    if (!m_MusicStarted) {
        m_MusicStarted = true;
        Sound_PlayMusic(MENU_MUSIC);
    }
    for (int32_t i = 0; i < MENU_SPRITE_COUNT; i++) {
        ANM_VM *const vm = Menu_GetSprite(i);
        vm->pending_interrupt = 1;
        vm->color_op = true;
        vm->color = COLOR_WHITE;
        vm->pos_offset = (VEC3) {};
    }
    title->state = M_STATE_WAIT_FOR_KEY;
    return CHAIN_CONTINUE;
}

// Returns whether the title still waits for its key.
static bool M_WaitForKey(M_TITLE *const title)
{
    const uint16_t opening = BUTTONS_MASK_ok | BUTTONS_MASK_bomb
        | BUTTONS_MASK_menu | BUTTONS_MASK_quit | BUTTONS_MASK_unlock_end;
    if (title->state_frames < 30 || !Buttons_IsRepeated(opening)) {
        return true;
    }
    title->state_frames = 0;
    title->state = M_STATE_TITLE_MENU;
    Menu_Interrupt(2);
    ANM_VM *const chosen = Menu_GetSprite(title->cursor);
    chosen->color = COLOR_ARGB(0xff, 0xff, 0x00, 0x00);
    chosen->pos_offset = (VEC3) { -6.0f, -6.0f, 0.0f };
    title->fade_from_color = 0;
    title->fade_to_color = COLOR_ARGB(0x40, 0x00, 0x00, 0x00);
    title->fade_frame = 0;
    title->fade_in_frames = 60;
    return false;
}

static void M_OpenScreen(M_TITLE *const title, const M_STATE state)
{
    Menu_Interrupt(4);
    title->state = state;
    title->state_frames = 0;
    title->fade_from_color = COLOR_ARGB(0x40, 0x00, 0x00, 0x00);
    title->fade_to_color = COLOR_ARGB(0xff, 0x00, 0x00, 0x00);
    title->fade_frame = 0;
    title->fade_in_frames = 60;
    Sound_PlayEffect(SOUND_EFFECT_OK);
}

static void M_Push(M_TITLE *const title, const SCENE_EVENT event)
{
    title->state = M_STATE_PUSHED;
    // The scene starts from the cursor and sets the return as it pops.
    Menu_SetReturn(MENU_RETURN_NONE, title->cursor);
    Scene_Notify(event);
}

// Fades the black of M_OpenScreen out over the frames it faded in.
static void M_FadeOut(M_TITLE *const title)
{
    title->fade_from_color = 0;
    title->fade_out_frames = title->fade_in_frames;
    title->fade_in_frames = 0;
}

static void M_StartSelect(M_TITLE *const title, const bool practice)
{
    M_OpenScreen(title, M_STATE_OPEN_SELECT);
    Session_SetPractice(practice);
    if (g_Session->run.difficulty >= DIFFICULTY_EXTRA) {
        Session_SetDifficulty(DIFFICULTY_NORMAL);
    }
    if (g_Settings->difficulty >= DIFFICULTY_EXTRA) {
        Settings_SetDifficulty(DIFFICULTY_NORMAL);
    }
}

static void M_UpdateTitleMenu(M_TITLE *const title)
{
    const int32_t moved = Menu_MoveCursor(&title->cursor, 8);
    if (title->cursor == 1 && !Progress_IsAnyExtraUnlocked()) {
        title->cursor += moved;
    }
    for (int32_t i = 0; i < 8; i++) {
        Menu_ShowEntry(
            Menu_GetSprite(i), i, title->cursor,
            COLOR_ARGB(0xff, 0xff, 0x00, 0x00),
            COLOR_ARGB(0x80, 0x30, 0x00, 0x00), 0x7a);
    }
    if (title->state_frames < 20) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        switch (title->cursor) {
        case 0:
            M_StartSelect(title, false);
            break;
        case 1:
            if (Progress_IsAnyExtraUnlocked()) {
                M_OpenScreen(title, M_STATE_OPEN_SELECT);
                Session_SetPractice(false);
                Session_SetDifficulty(DIFFICULTY_EXTRA);
            } else {
                Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            }
            break;
        case 2:
            M_StartSelect(title, true);
            break;
        case 3:
            M_OpenScreen(title, M_STATE_OPEN_REPLAYS);
            Saves_RequestReplayScan();
            Session_SetPractice(false);
            break;
        case 4:
            M_OpenScreen(title, M_STATE_SCORES);
            break;
        case 5:
            title->state = M_STATE_MUSIC_ROOM;
            title->state_frames = 0;
            Menu_Interrupt(4);
            Sound_PlayEffect(SOUND_EFFECT_OK);
            break;
        case 6:
            title->state = M_STATE_PUSHED;
            title->state_frames = 0;
            Menu_Interrupt(3);
            title->cursor = 0;
            Sound_PlayEffect(SOUND_EFFECT_OK);
            break;
        case 7:
            title->state = M_STATE_QUIT;
            title->state_frames = 0;
            Menu_Interrupt(4);
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            break;
        default:
            break;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_quit)) {
        title->state = M_STATE_QUIT;
        title->state_frames = 0;
        Menu_Interrupt(4);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        title->cursor = 7;
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    // The options open after quit and cancel, which may still change the
    // state and the cursor.
    if (title->state == M_STATE_PUSHED) {
        M_Push(title, SCENE_EVENT_OPEN_OPTIONS);
    }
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

static void M_StartDemo(void)
{
    SCENE_EVENT_START_ARGS start = {
        .kind = SCENE_EVENT_START_DEMO,
        .demo_fade_frame = M_DEMO_FADE_FRAME,
    };
    const bool fits = M_SetReplayPath(&start, TITLE_DEMO_PATH);
    ASSERT(fits);
    Session_SetStage(3);
    Session_SetDifficulty(DIFFICULTY_LUNATIC);
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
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

static void M_ListReplays(M_TITLE *const title)
{
    M_CopyReplays(title);
    M_FadeOut(title);
    title->state = M_STATE_REPLAYS;
    Menu_Interrupt(15);
    title->cursor = 0;
}

static void M_UpdateReplayList(M_TITLE *const title)
{
    // A list that opened before the scan of the replay directory, as the
    // one after a replay does, takes the scanned list once it arrives.
    if (title->replay_scan != Saves_GetReplayScan()) {
        M_CopyReplays(title);
        if (title->cursor >= title->replay_count) {
            title->cursor = 0;
        }
        title->replay_cursor = title->cursor;
    }
    if (title->state_frames < 40) {
        return;
    }
    if (title->replay_count != 0) {
        Menu_MoveCursor(&title->cursor, title->replay_count);
        title->replay_cursor = title->cursor;
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            title->state = M_STATE_REPLAY_STAGE;
            for (int32_t i = 0x61; i < 0x61 + 0x19; i++) {
                Menu_GetSprite(i)->pending_interrupt = 0x11;
            }
            // The original reaches past its sprites for a cursor on a
            // later page.
            const int32_t row = title->replay_cursor + 0x63;
            if (row < MENU_SPRITE_COUNT) {
                Menu_GetSprite(row)->pending_interrupt = 0x10;
            }
            title->state_frames = 0;
            title->cursor = 0;
            Sound_PlayEffect(SOUND_EFFECT_OK);
            while (!M_StagePresent(title, title->cursor)) {
                title->cursor++;
                if (title->cursor >= 7) {
                    break;
                }
            }
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        title->state = M_STATE_CLOSE_REPLAYS;
        title->state_frames = 0;
        Menu_Interrupt(4);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        title->cursor = 0;
    }
}

// Sets the session up to play the replay at path from stage, from 0 for
// stage 1, and notifies SCENE_EVENT_START. The lives and bombs come from the
// first stage of the replay, not from stage.
static RESULT M_SetUpReplay(
    const REPLAY_SUMMARY *const summary, const char *const path,
    const int32_t stage)
{
    SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_REPLAY };
    FAIL_IF(!M_SetReplayPath(&start, path), "replay path is too long");
    Session_SetDifficulty(summary->difficulty);
    Session_SetCharacter(summary->shot / 2);
    Session_SetShotType(summary->shot % 2);
    Session_SetLives((int8_t)summary->lives);
    Session_SetBombs((int8_t)summary->bombs);
    Session_SetStage(stage);
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    return OK;
}

static CHAIN_STATUS M_UpdateReplayStage(M_TITLE *const title)
{
    if (title->state_frames < 40) {
        return CHAIN_CONTINUE;
    }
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
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        const SAVED_REPLAY *const replay =
            &title->replays[title->replay_cursor];
        if (Result_Log(
                M_SetUpReplay(&replay->summary, replay->path, title->cursor),
                LOG_LEVEL_ERROR)) {
            return CHAIN_REMOVE;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        title->state = M_STATE_REPLAYS;
        title->state_frames = 0;
        Menu_Interrupt(4);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Menu_Interrupt(15);
        title->cursor = title->replay_cursor;
    }
    return CHAIN_CONTINUE;
}

// Notifies event after 60 frames.
static CHAIN_STATUS M_Leave(const int32_t frames, const SCENE_EVENT event)
{
    if (frames < 60) {
        return CHAIN_CONTINUE;
    }
    Scene_Notify(event);
    return CHAIN_REMOVE;
}

// Closes the black of the select or the replays and starts the title
// again at the 36th frame.
static void M_CloseScreen(M_TITLE *const title)
{
    if (title->state_frames == 36) {
        title->state = M_STATE_START;
        title->state_frames = 0;
    }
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
    title->state = m_ReturnStates[g_Menu->return_to];
    title->cursor = g_Menu->cursor;
    title->state_frames = 0;
    if (title->state != M_STATE_LEAVE) {
        return CHAIN_CONTINUE;
    }
    return M_UpdateLeave(title);
}

static CHAIN_STATUS M_UpdateTitle(M_TITLE *const title)
{
    // The original's sequence of the title screen: loading, the wait for a
    // key, the menu, and the fade out of an entry that leaves.
    switch (title->state) {
    case M_STATE_START:
        if (M_StartTitle(title) == CHAIN_REMOVE) {
            return CHAIN_REMOVE;
        }
        [[fallthrough]];
    case M_STATE_WAIT_FOR_KEY:
        title->idle_frames++;
        if (g_Buttons->word != 0) {
            title->idle_frames = 0;
        }
        if (title->idle_frames >= M_IDLE_FRAMES) {
            M_StartDemo();
            return CHAIN_REMOVE;
        }
        if (M_WaitForKey(title)) {
            break;
        }
        title->idle_frames = 0;
        [[fallthrough]];
    case M_STATE_TITLE_MENU:
        M_UpdateTitleMenu(title);
        if (g_Buttons->word != 0) {
            title->idle_frames = 0;
        }
        title->idle_frames++;
        if (title->idle_frames >= M_IDLE_FRAMES) {
            M_StartDemo();
            return CHAIN_REMOVE;
        }
        break;
    case M_STATE_QUIT:
        return M_Leave(title->state_frames, SCENE_EVENT_SHUTDOWN);
    case M_STATE_SCORES:
        return M_Leave(title->state_frames, SCENE_EVENT_OPEN_SCORES);
    case M_STATE_MUSIC_ROOM:
        return M_Leave(title->state_frames, SCENE_EVENT_OPEN_MUSIC_ROOM);
    default:
        break;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateReplays(M_TITLE *const title)
{
    // The original's sequence of the replay screen: the list opens after the
    // fade in, a replay leads to its stage pick, and the black closes.
    switch (title->state) {
    case M_STATE_OPEN_REPLAYS:
        if (title->state_frames == 60) {
            const RESULT result = M_LoadReplayResources(title);
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
            M_ListReplays(title);
        }
        break;
    case M_STATE_REPLAYS:
        M_UpdateReplayList(title);
        break;
    case M_STATE_REPLAY_STAGE:
        return M_UpdateReplayStage(title);
    case M_STATE_CLOSE_REPLAYS:
        M_CloseScreen(title);
        break;
    default:
        break;
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateSelect(M_TITLE *const title)
{
    if (title->state == M_STATE_CLOSE_SELECT) {
        M_CloseScreen(title);
        return CHAIN_CONTINUE;
    }
    // The select opens at the 60th frame, over a black screen.
    if (title->state_frames != 60) {
        return CHAIN_CONTINUE;
    }
    M_FadeOut(title);
    M_Push(title, SCENE_EVENT_OPEN_SELECT);
    return M_UpdatePushed(title);
}

static const M_SCREEN_STRATEGY m_TitleScreen = {
    .update = M_UpdateTitle,
};

static const M_SCREEN_STRATEGY m_ReplaysScreen = {
    .update = M_UpdateReplays,
};

static const M_SCREEN_STRATEGY m_SelectScreen = {
    .update = M_UpdateSelect,
};

static const M_SCREEN_STRATEGY m_PushedScreen = {
    .update = M_UpdatePushed,
};

static const M_SCREEN_STRATEGY m_LeaveScreen = {
    .update = M_UpdateLeave,
};

static const M_SCREEN_STRATEGY *const m_Screens[] = {
    [M_STATE_START] = &m_TitleScreen,
    [M_STATE_WAIT_FOR_KEY] = &m_TitleScreen,
    [M_STATE_TITLE_MENU] = &m_TitleScreen,
    [M_STATE_QUIT] = &m_TitleScreen,
    [M_STATE_SCORES] = &m_TitleScreen,
    [M_STATE_MUSIC_ROOM] = &m_TitleScreen,
    [M_STATE_OPEN_SELECT] = &m_SelectScreen,
    [M_STATE_CLOSE_SELECT] = &m_SelectScreen,
    [M_STATE_OPEN_REPLAYS] = &m_ReplaysScreen,
    [M_STATE_REPLAYS] = &m_ReplaysScreen,
    [M_STATE_CLOSE_REPLAYS] = &m_ReplaysScreen,
    [M_STATE_REPLAY_STAGE] = &m_ReplaysScreen,
    [M_STATE_PUSHED] = &m_PushedScreen,
    [M_STATE_LEAVE] = &m_LeaveScreen,
};

static CHAIN_STATUS M_Update(void)
{
    M_TITLE *const title = &m_Title;
    if (m_Screens[title->state]->update(title) == CHAIN_REMOVE) {
        return CHAIN_REMOVE;
    }
    title->state_frames++;
    Menu_Step();
    return CHAIN_CONTINUE;
}

static uint32_t M_FadeColor(const M_TITLE *const title, const int32_t frames)
{
    const uint32_t from = (title->fade_from_color & 0xff000000) >> 24;
    const uint32_t alpha = ((title->fade_to_color & 0xff000000) >> 24) - from;
    return (alpha * (uint32_t)title->fade_frame / (uint32_t)frames + from) << 24
        | (title->fade_to_color & 0xffffff);
}

static void M_SelectReplayText(const bool selected)
{
    Ascii_SetHighlight(selected);
    Ascii_SetColor(selected ? COLOR_WHITE : COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
}

static void M_DrawReplays(const M_TITLE *const title)
{
    Ascii_AddString(
        g_Menu->sprites[0x62].pos, g_Strings[STRING_MENU_REPLAY_HEADER]);
    const int32_t top = title->replay_cursor - title->replay_cursor % 15;
    for (int32_t i = top; i < top + 15 && i < title->replay_count; i++) {
        const SAVED_REPLAY *const replay = &title->replays[i];
        M_SelectReplayText(i == title->replay_cursor);
        Ascii_AddFormat(
            g_Menu->sprites[0x63 + i - top].pos, g_Strings[STRING_MENU_REPLAY],
            replay->label, (const char *)replay->name, replay->summary.date,
            g_Strings[m_ShotTypeNames[replay->summary.shot]],
            g_Strings[m_DifficultyNames[replay->summary.difficulty]]);
    }
    if (title->state == M_STATE_REPLAY_STAGE) {
        const REPLAY_SUMMARY *const summary =
            &title->replays[title->replay_cursor].summary;
        Ascii_SetColor(COLOR_WHITE);
        Ascii_SetHighlight(false);
        if (isnan(summary->slowdown) && signbit(summary->slowdown)) {
            Ascii_AddString(g_Menu->sprites[0x61].pos, "       -nan(ind)%");
        } else {
            Ascii_AddFormat(
                g_Menu->sprites[0x61].pos, "       %2.3f%%",
                (double)summary->slowdown);
        }
        Ascii_AddString(
            g_Menu->sprites[0x72].pos, g_Strings[STRING_MENU_STAGE_HEADER]);
        for (int32_t i = 0; i < 7; i++) {
            const VEC3 pos = g_Menu->sprites[0x73 + i].pos;
            M_SelectReplayText(i == title->cursor);
            if (summary->stages[i + 1]) {
                Ascii_AddFormat(
                    pos, g_Strings[STRING_MENU_STAGE],
                    g_Strings[m_StageNames[i]], summary->stage_scores[i + 1]);
            } else {
                Ascii_AddFormat(
                    pos, g_Strings[STRING_MENU_STAGE_EMPTY],
                    g_Strings[m_StageNames[i]]);
            }
        }
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
}

static void M_Draw(void)
{
    M_TITLE *const title = &m_Title;
    if (title->state == M_STATE_START) {
        return;
    }
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    const GFX_RECT screen = { 0, 0, 640, 480 };
    if (title->fade_in_frames != 0) {
        if (title->fade_frame < title->fade_in_frames) {
            title->fade_frame++;
        }
        Anm_DrawRect(screen, M_FadeColor(title, title->fade_in_frames));
    } else if (title->fade_frame != 0) {
        title->fade_frame--;
        Anm_DrawRect(screen, M_FadeColor(title, title->fade_out_frames));
    }
    Menu_Draw();
    if (title->state == M_STATE_REPLAYS || title->state == M_STATE_CLOSE_REPLAYS
        || title->state == M_STATE_REPLAY_STAGE) {
        M_DrawReplays(title);
    }
}

// Opens the title menu, or with replays the replay menu.
static RESULT M_Begin(const SCENE from, const bool replays)
{
    M_TITLE *const title = &m_Title;
    *title = (M_TITLE) {};
    Menu_Clear();
    title->state = replays ? M_STATE_OPEN_REPLAYS : M_STATE_START;
    if (replays) {
        Saves_RequestReplayScan();
    }
    Anm_ClearMenuScripts();
    switch (from) {
    case SCENE_GAMEPLAY:
    case SCENE_SCORE_ENTRY:
        title->cursor = g_Session->run.difficulty == DIFFICULTY_EXTRA ? 1 : 0;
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
    }
    Session_SetPractice(false);
    title->fade_from_color = 0;
    title->fade_to_color = COLOR_ARGB(0x40, 0x00, 0x00, 0x00);
    title->fade_frame = 0;
    title->fade_in_frames = 0;
    Progress_LoadTitleProgress();
    if (!g_Session->run.in_demo) {
        if (m_MusicStarted) {
            Sound_PlayMusic(MENU_MUSIC);
            ScreenEffect_FadeIn(120, 0xffffff);
        } else {
            if (from == SCENE_NONE) {
                GameTime_SlowDown(0.0f);
            }
            ScreenEffect_FadeIn(200, 0xffffff);
        }
    }
    Session_SetDemo(false);
    title->added = true;
    // A first calc of the title can take the opening key at once, and the
    // replay menu loads on its first calc.
    title->state_frames = 60;
    return OK;
}

static void M_End(const SCENE to)
{
    M_TITLE *const title = &m_Title;
    for (int32_t i = 0x15; i <= 0x24; i++) {
        Anm_Free(i);
    }
    Anm_FreeSurface(0);
    Anm_ClearMenuScripts();
    title->added = false;
}

// Begins at the replay menu after a replay, as th06's original does.
static RESULT M_BeginMenu(const SCENE from)
{
    return M_Begin(from, g_SceneStack->event == SCENE_EVENT_REPLAY_END);
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_BeginMenu,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

bool Title_IsIdle(void)
{
    return m_Title.added
        && (m_Title.state == M_STATE_WAIT_FOR_KEY
            || m_Title.state == M_STATE_TITLE_MENU
            || m_Title.state == M_STATE_REPLAYS);
}
