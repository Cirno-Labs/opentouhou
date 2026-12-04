#include "th06/scenes/title.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/game_manager.h"
#include "th06/game_time.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/screen_effect.h"
#include "th06/settings.h"
#include "th06/sound.h"
#include "th06/strings.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 0
#define M_VM_COUNT 0x7a
#define M_DRAWN_VM_COUNT 0x62
#define M_IDLE_FRAMES 720

#define M_OPENING                                                              \
    (BUTTONS_MASK_ok | BUTTONS_MASK_bomb | BUTTONS_MASK_menu                   \
     | BUTTONS_MASK_quit | BUTTONS_MASK_unlock_end)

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
    ANM_VM sprites[M_VM_COUNT];
    int32_t cursor;
    int32_t replay_cursor;
    int32_t replay_count;
    M_STATE state;
    // Holds the state that a popping scene asked for, or M_STATE_PUSHED.
    M_STATE next_state;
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
} M_MENU;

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
    [TITLE_RETURN_MENU] = M_STATE_TITLE_MENU,
    [TITLE_RETURN_CLOSE] = M_STATE_CLOSE_SELECT,
    [TITLE_RETURN_LEAVE] = M_STATE_LEAVE,
};

static M_MENU m_Menu;
// Remembers that the first title played its music. The original plays it
// on the first start only after its three-second wait.
static bool m_MusicStarted;
// Makes the next title begin at its replay menu, as th06's original does
// for SCENE_TITLE_REPLAYS.
static bool m_OpenReplays;

void Title_Interrupt(const int16_t interrupt)
{
    for (int32_t i = 0; i < M_VM_COUNT; i++) {
        m_Menu.sprites[i].pending_interrupt = interrupt;
    }
}

static bool M_HasTexture(const ANM_VM *const vm)
{
    return vm->sprite_data != nullptr && vm->sprite_data->slot >= 0
        && Anm_GetTexture(vm->sprite_data->slot) != nullptr;
}

// Up takes precedence over down.
int32_t Title_MoveCursor(int32_t *const cursor, const int32_t count)
{
    int32_t moved = 0;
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

// The highlights take the original's path for its default color add
// emulation: precolored sprites in white instead of tints.
void Title_HighlightEntry(
    ANM_VM *const vm, const int32_t index, const int32_t cursor,
    const uint32_t selected_color, const uint32_t color,
    const int32_t sprite_offset)
{
    if (index == cursor) {
        Anm_SetSprite(vm, vm->base_sprite + sprite_offset);
        vm->color = (selected_color & 0xff000000) | 0xffffff;
        vm->pos_offset = (VEC3) { -4.0f, -4.0f, 0.0f };
    } else {
        Anm_SetSprite(vm, vm->base_sprite);
        vm->color = (color & 0xff000000) | 0xffffff;
        vm->pos_offset = (VEC3) {};
    }
}

void Title_StartScripts(
    const int32_t first_vm, const int32_t first_script, const int32_t count,
    const bool colored)
{
    for (int32_t i = 0; i < count; i++) {
        ANM_VM *const vm = &m_Menu.sprites[first_vm + i];
        Anm_StartScriptAtOrigin(vm, first_script + i);
        vm->shown = false;
        if (colored) {
            vm->color_op = true;
            vm->color = COLOR_WHITE;
            vm->pos_offset = (VEC3) {};
        }
        vm->base_sprite = vm->sprite;
        vm->z_write_off = true;
    }
}

static RESULT M_LoadTitleResources(M_MENU *const menu)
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
    Title_StartScripts(0, 0x100, 0x50, false);
    return Anm_LoadSurface(0, "data/title/title00.jpg");
}

static RESULT M_LoadReplayResources(M_MENU *const menu)
{
    for (int32_t i = 0x15; i <= 0x1a; i++) {
        Anm_Free(i);
    }
    MUST(Anm_LoadSurface(0, "data/title/select00.jpg"));
    MUST(Anm_Load(0x24, "data/replay00.anm", 0x160));
    Title_StartScripts(0x60, 0x160, 0x1a, true);
    return OK;
}

// Quits after a file failed to load, as the original does.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Scene_Pop();
    return CHAIN_REMOVE;
}

static CHAIN_STATUS M_StartTitle(M_MENU *const menu)
{
    const RESULT result = M_LoadTitleResources(menu);
    if (!IS_OK(result)) {
        return M_FailLoad(result);
    }
    if (!m_MusicStarted) {
        m_MusicStarted = true;
        Sound_PlayMusic(TITLE_MUSIC);
    }
    for (int32_t i = 0; i < M_VM_COUNT; i++) {
        ANM_VM *const vm = &menu->sprites[i];
        vm->pending_interrupt = 1;
        vm->color_op = true;
        vm->color = COLOR_WHITE;
        vm->pos_offset = (VEC3) {};
    }
    menu->state = M_STATE_WAIT_FOR_KEY;
    return CHAIN_CONTINUE;
}

// Returns whether the title still waits for its key.
static bool M_WaitForKey(M_MENU *const menu)
{
    if (menu->state_frames < 30 || !Buttons_Repeated(M_OPENING)) {
        return true;
    }
    menu->state_frames = 0;
    menu->state = M_STATE_TITLE_MENU;
    Title_Interrupt(2);
    menu->sprites[menu->cursor].color = COLOR_ARGB(0xff, 0xff, 0x00, 0x00);
    menu->sprites[menu->cursor].pos_offset = (VEC3) { -6.0f, -6.0f, 0.0f };
    menu->fade_from_color = 0;
    menu->fade_to_color = COLOR_ARGB(0x40, 0x00, 0x00, 0x00);
    menu->fade_frame = 0;
    menu->fade_in_frames = 60;
    return false;
}

static void M_OpenScreen(M_MENU *const menu, const M_STATE state)
{
    Title_Interrupt(4);
    menu->state = state;
    menu->state_frames = 0;
    menu->fade_from_color = COLOR_ARGB(0x40, 0x00, 0x00, 0x00);
    menu->fade_to_color = COLOR_ARGB(0xff, 0x00, 0x00, 0x00);
    menu->fade_frame = 0;
    menu->fade_in_frames = 60;
    Sound_Queue(SOUND_OK);
}

static void M_Push(M_MENU *const menu, const SCENE scene)
{
    menu->state = M_STATE_PUSHED;
    menu->next_state = M_STATE_PUSHED;
    Scene_Push(scene);
}

// Fades the black of M_OpenScreen out over the frames it faded in.
static void M_FadeOut(M_MENU *const menu)
{
    menu->fade_from_color = 0;
    menu->fade_out_frames = menu->fade_in_frames;
    menu->fade_in_frames = 0;
}

static void M_StartSelect(M_MENU *const menu, const bool practice)
{
    M_OpenScreen(menu, M_STATE_OPEN_SELECT);
    g_GameManager.mode.in_practice = practice;
    if (g_GameManager.run.difficulty >= DIFFICULTY_EXTRA) {
        g_GameManager.run.difficulty = DIFFICULTY_NORMAL;
    }
    if (g_Settings.difficulty >= DIFFICULTY_EXTRA) {
        g_Settings.difficulty = DIFFICULTY_NORMAL;
    }
}

static void M_UpdateTitleMenu(M_MENU *const menu)
{
    const int32_t moved = Title_MoveCursor(&menu->cursor, 8);
    if (menu->cursor == 1 && !GameManager_IsAnyExtraUnlocked()) {
        menu->cursor += moved;
    }
    for (int32_t i = 0; i < 8; i++) {
        Title_HighlightEntry(
            &menu->sprites[i], i, menu->cursor,
            COLOR_ARGB(0xff, 0xff, 0x00, 0x00),
            COLOR_ARGB(0x80, 0x30, 0x00, 0x00), 0x7a);
    }
    if (menu->state_frames < 20) {
        return;
    }
    if (Buttons_Pressed(BUTTONS_MASK_ok)) {
        switch (menu->cursor) {
        case 0:
            M_StartSelect(menu, false);
            break;
        case 1:
            if (GameManager_IsAnyExtraUnlocked()) {
                M_OpenScreen(menu, M_STATE_OPEN_SELECT);
                g_GameManager.mode.in_practice = false;
                g_GameManager.run.difficulty = DIFFICULTY_EXTRA;
            } else {
                Sound_Queue(SOUND_CANCEL);
            }
            break;
        case 2:
            M_StartSelect(menu, true);
            break;
        case 3:
            M_OpenScreen(menu, M_STATE_OPEN_REPLAYS);
            Saves_RequestReplayScan();
            g_GameManager.mode.in_practice = false;
            break;
        case 4:
            M_OpenScreen(menu, M_STATE_SCORES);
            break;
        case 5:
            menu->state = M_STATE_MUSIC_ROOM;
            menu->state_frames = 0;
            Title_Interrupt(4);
            Sound_Queue(SOUND_OK);
            break;
        case 6:
            menu->state = M_STATE_PUSHED;
            menu->state_frames = 0;
            Title_Interrupt(3);
            menu->cursor = 0;
            Sound_Queue(SOUND_OK);
            break;
        case 7:
            menu->state = M_STATE_QUIT;
            menu->state_frames = 0;
            Title_Interrupt(4);
            Sound_Queue(SOUND_CANCEL);
            break;
        default:
            break;
        }
    }
    if (Buttons_Pressed(BUTTONS_MASK_quit)) {
        menu->state = M_STATE_QUIT;
        menu->state_frames = 0;
        Title_Interrupt(4);
        Sound_Queue(SOUND_CANCEL);
    }
    if (Buttons_Pressed(BUTTONS_MASK_cancel)) {
        menu->cursor = 7;
        Sound_Queue(SOUND_CANCEL);
    }
    // The options open after quit and cancel, which may still change the
    // state and the cursor.
    if (menu->state == M_STATE_PUSHED) {
        M_Push(menu, SCENE_OPTIONS);
    }
}

static void M_StartDemo(void)
{
    GAME_MANAGER *const gm = &g_GameManager;
    gm->mode.in_replay = true;
    gm->mode.in_demo = true;
    gm->mode.demo_frames = 0;
    memcpy(gm->mode.replay_path, TITLE_DEMO_PATH, sizeof(TITLE_DEMO_PATH));
    gm->run.stage = 3;
    gm->run.difficulty = DIFFICULTY_LUNATIC;
    Scene_Request(SCENE_GAMEPLAY);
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

static void M_ListReplays(M_MENU *const menu)
{
    M_CopyReplays(menu);
    M_FadeOut(menu);
    menu->state = M_STATE_REPLAYS;
    Title_Interrupt(15);
    menu->cursor = 0;
}

static void M_UpdateReplays(M_MENU *const menu)
{
    // A list that opened before the scan of the replay directory, as the
    // one after a replay does, takes the scanned list once it arrives.
    if (menu->replay_scan != Saves_GetReplayScan()) {
        M_CopyReplays(menu);
        if (menu->cursor >= menu->replay_count) {
            menu->cursor = 0;
        }
        menu->replay_cursor = menu->cursor;
    }
    if (menu->state_frames < 40) {
        return;
    }
    if (menu->replay_count != 0) {
        Title_MoveCursor(&menu->cursor, menu->replay_count);
        menu->replay_cursor = menu->cursor;
        if (Buttons_Pressed(BUTTONS_MASK_ok)) {
            menu->state = M_STATE_REPLAY_STAGE;
            for (int32_t i = 0x61; i < 0x61 + 0x19; i++) {
                menu->sprites[i].pending_interrupt = 0x11;
            }
            // The original reaches past its sprites for a cursor on a
            // later page.
            const int32_t row = menu->replay_cursor + 0x63;
            if (row < M_VM_COUNT) {
                menu->sprites[row].pending_interrupt = 0x10;
            }
            menu->state_frames = 0;
            menu->cursor = 0;
            Sound_Queue(SOUND_OK);
            while (!M_StagePresent(menu, menu->cursor)) {
                menu->cursor++;
                if (menu->cursor >= 7) {
                    break;
                }
            }
        }
    }
    if (Buttons_Pressed(BUTTONS_MASK_cancel)) {
        menu->state = M_STATE_CLOSE_REPLAYS;
        menu->state_frames = 0;
        Title_Interrupt(4);
        Sound_Queue(SOUND_CANCEL);
        menu->cursor = 0;
    }
}

// Sets g_GameManager up to play the replay at path from stage, from 0 for
// stage 1, and requests SCENE_GAMEPLAY. The lives and bombs come from the
// first stage of the replay, not from stage.
static RESULT M_SetUpReplay(
    const REPLAY_SUMMARY *const summary, const char *const path,
    const int32_t stage)
{
    GAME_MANAGER *const gm = &g_GameManager;
    FAIL_IF(
        strlen(path) >= sizeof(gm->mode.replay_path),
        "replay path is too long");
    gm->mode.in_replay = true;
    memcpy(gm->mode.replay_path, path, strlen(path) + 1);
    gm->run.difficulty = summary->difficulty;
    gm->run.character = summary->shot / 2;
    gm->run.shot_type = summary->shot % 2;
    gm->player.lives = (int8_t)summary->lives;
    gm->player.bombs = (int8_t)summary->bombs;
    gm->run.stage = stage;
    Scene_Request(SCENE_GAMEPLAY);
    return OK;
}

static CHAIN_STATUS M_UpdateReplayStage(M_MENU *const menu)
{
    if (menu->state_frames < 40) {
        return CHAIN_CONTINUE;
    }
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
    if (Buttons_Pressed(BUTTONS_MASK_ok)) {
        const SAVED_REPLAY *const replay = &menu->replays[menu->replay_cursor];
        if (Result_Log(
                M_SetUpReplay(&replay->summary, replay->path, menu->cursor),
                LOG_LEVEL_ERROR)) {
            return CHAIN_REMOVE;
        }
    }
    if (Buttons_Pressed(BUTTONS_MASK_cancel)) {
        menu->state = M_STATE_REPLAYS;
        menu->state_frames = 0;
        Title_Interrupt(4);
        Sound_Queue(SOUND_CANCEL);
        Title_Interrupt(15);
        menu->cursor = menu->replay_cursor;
    }
    return CHAIN_CONTINUE;
}

// Leaves for scene after 60 frames, or quits for SCENE_NONE.
static CHAIN_STATUS M_Leave(const int32_t frames, const SCENE scene)
{
    if (frames < 60) {
        return CHAIN_CONTINUE;
    }
    if (scene == SCENE_NONE) {
        Scene_Pop();
    } else {
        Scene_Request(scene);
    }
    return CHAIN_REMOVE;
}

// Runs the calc of the state. CHAIN_REMOVE leaves the title before the
// sprites step.
static CHAIN_STATUS M_UpdateState(M_MENU *const menu)
{
    CHAIN_STATUS status = CHAIN_CONTINUE;
    switch (menu->state) {
    case M_STATE_START:
        if (M_StartTitle(menu) == CHAIN_REMOVE) {
            return CHAIN_REMOVE;
        }
        [[fallthrough]];
    case M_STATE_WAIT_FOR_KEY:
        menu->idle_frames++;
        if (g_Buttons.word != 0) {
            menu->idle_frames = 0;
        }
        if (menu->idle_frames >= M_IDLE_FRAMES) {
            M_StartDemo();
            return CHAIN_REMOVE;
        }
        if (M_WaitForKey(menu)) {
            break;
        }
        menu->idle_frames = 0;
        [[fallthrough]];
    case M_STATE_TITLE_MENU:
        M_UpdateTitleMenu(menu);
        if (g_Buttons.word != 0) {
            menu->idle_frames = 0;
        }
        menu->idle_frames++;
        if (menu->idle_frames >= M_IDLE_FRAMES) {
            M_StartDemo();
            return CHAIN_REMOVE;
        }
        break;
    case M_STATE_OPEN_REPLAYS:
        if (menu->state_frames == 60) {
            const RESULT result = M_LoadReplayResources(menu);
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
            M_ListReplays(menu);
        }
        break;
    case M_STATE_CLOSE_REPLAYS:
    case M_STATE_CLOSE_SELECT:
        if (menu->state_frames == 36) {
            menu->state = M_STATE_START;
            menu->state_frames = 0;
        }
        break;
    case M_STATE_REPLAYS:
        M_UpdateReplays(menu);
        break;
    case M_STATE_REPLAY_STAGE:
        status = M_UpdateReplayStage(menu);
        break;
    case M_STATE_OPEN_SELECT:
        // The select opens at the 60th frame, over a black screen.
        if (menu->state_frames != 60) {
            break;
        }
        M_FadeOut(menu);
        M_Push(menu, SCENE_SELECT);
        [[fallthrough]];
    case M_STATE_PUSHED:
        // A scene that popped in this calc asked for the state that runs
        // from the next calc, or for leaving in this one.
        if (menu->next_state == M_STATE_PUSHED) {
            break;
        }
        menu->state = menu->next_state;
        menu->state_frames = 0;
        if (menu->state != M_STATE_LEAVE) {
            break;
        }
        [[fallthrough]];
    case M_STATE_LEAVE:
        return CHAIN_REMOVE;
    case M_STATE_QUIT:
        status = M_Leave(menu->state_frames, SCENE_NONE);
        break;
    case M_STATE_SCORES:
        status = M_Leave(menu->state_frames, SCENE_SCORE_BROWSE);
        break;
    case M_STATE_MUSIC_ROOM:
        status = M_Leave(menu->state_frames, SCENE_MUSIC_ROOM);
        break;
    }
    return status;
}

static CHAIN_STATUS M_Update(void)
{
    M_MENU *const menu = &m_Menu;
    if (M_UpdateState(menu) == CHAIN_REMOVE) {
        return CHAIN_REMOVE;
    }
    menu->state_frames++;
    for (int32_t i = 0; i < M_VM_COUNT; i++) {
        if (M_HasTexture(&menu->sprites[i])) {
            Anm_Step(&menu->sprites[i]);
        }
    }
    return CHAIN_CONTINUE;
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

static uint32_t M_FadeColor(const M_MENU *const menu, const int32_t frames)
{
    const uint32_t from = (menu->fade_from_color & 0xff000000) >> 24;
    const uint32_t alpha = ((menu->fade_to_color & 0xff000000) >> 24) - from;
    return (alpha * (uint32_t)menu->fade_frame / (uint32_t)frames + from) << 24
        | (menu->fade_to_color & 0xffffff);
}

static void M_SelectReplayText(const bool selected)
{
    Ascii_SetHighlight(selected);
    Ascii_SetColor(selected ? COLOR_WHITE : COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
}

static void M_DrawReplays(const M_MENU *const menu)
{
    Ascii_AddString(
        menu->sprites[0x62].pos, g_Strings[STRING_MENU_REPLAY_HEADER]);
    const int32_t top = menu->replay_cursor - menu->replay_cursor % 15;
    for (int32_t i = top; i < top + 15 && i < menu->replay_count; i++) {
        const SAVED_REPLAY *const replay = &menu->replays[i];
        M_SelectReplayText(i == menu->replay_cursor);
        Ascii_AddFormat(
            menu->sprites[0x63 + i - top].pos, g_Strings[STRING_MENU_REPLAY],
            replay->label, (const char *)replay->name, replay->summary.date,
            g_Strings[m_ShotTypeNames[replay->summary.shot]],
            g_Strings[m_DifficultyNames[replay->summary.difficulty]]);
    }
    if (menu->state == M_STATE_REPLAY_STAGE) {
        const REPLAY_SUMMARY *const summary =
            &menu->replays[menu->replay_cursor].summary;
        Ascii_SetColor(COLOR_WHITE);
        Ascii_SetHighlight(false);
        Ascii_AddFormat(
            menu->sprites[0x61].pos, "       %2.3f%%",
            (double)summary->slowdown);
        Ascii_AddString(
            menu->sprites[0x72].pos, g_Strings[STRING_MENU_STAGE_HEADER]);
        for (int32_t i = 0; i < 7; i++) {
            const VEC3 pos = menu->sprites[0x73 + i].pos;
            M_SelectReplayText(i == menu->cursor);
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
    M_MENU *const menu = &m_Menu;
    if (menu->state == M_STATE_START) {
        return;
    }
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    const GFX_RECT screen = { 0, 0, 640, 480 };
    if (menu->fade_in_frames != 0) {
        if (menu->fade_frame < menu->fade_in_frames) {
            menu->fade_frame++;
        }
        Anm_DrawRect(screen, M_FadeColor(menu, menu->fade_in_frames));
    } else if (menu->fade_frame != 0) {
        menu->fade_frame--;
        Anm_DrawRect(screen, M_FadeColor(menu, menu->fade_out_frames));
    }
    for (int32_t i = 0; i < M_DRAWN_VM_COUNT; i++) {
        if (M_HasTexture(&menu->sprites[i])) {
            ANM_VM vm = menu->sprites[i];
            vm.pos = Vec3_Add(vm.pos, vm.pos_offset);
            const ANM_DRAW draw = M_ScreenDraw((uint32_t)i);
            Anm_Draw(&vm, &draw);
        }
    }
    if (menu->state == M_STATE_REPLAYS || menu->state == M_STATE_CLOSE_REPLAYS
        || menu->state == M_STATE_REPLAY_STAGE) {
        M_DrawReplays(menu);
    }
}

// Opens the title menu, or with replays the replay menu.
static RESULT M_Begin(const SCENE from, const bool replays)
{
    M_MENU *const menu = &m_Menu;
    GAME_MANAGER *const gm = &g_GameManager;
    *menu = (M_MENU) {};
    for (int32_t i = 0; i < M_VM_COUNT; i++) {
        Anm_ClearVm(&menu->sprites[i]);
    }
    gm->mode.paused = 0;
    menu->state = replays ? M_STATE_OPEN_REPLAYS : M_STATE_START;
    if (replays) {
        Saves_RequestReplayScan();
    }
    Anm_ClearMenuScripts();
    switch (from) {
    case SCENE_GAMEPLAY:
    case SCENE_NEXT_STAGE:
    case SCENE_SCORE_ENTRY:
        menu->cursor = gm->run.difficulty == DIFFICULTY_EXTRA ? 1 : 0;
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
    if (gm->mode.in_practice) {
        menu->cursor = 2;
    }
    gm->mode.in_practice = false;
    menu->fade_from_color = 0;
    menu->fade_to_color = COLOR_ARGB(0x40, 0x00, 0x00, 0x00);
    menu->fade_frame = 0;
    menu->fade_in_frames = 0;
    Saves_LoadTitleRecords(gm->records.clears, gm->records.practice);
    if (!gm->mode.in_demo) {
        if (m_MusicStarted) {
            Sound_PlayMusic(TITLE_MUSIC);
            ScreenEffect_FadeIn(120, 0xffffff);
        } else {
            if (from == SCENE_NONE) {
                GameTime_SlowDown(0.0f);
            }
            ScreenEffect_FadeIn(200, 0xffffff);
        }
    }
    gm->mode.in_demo = false;
    gm->mode.demo_frames = 0;
    menu->added = true;
    // A first calc of the title can take the opening key at once, and the
    // replay menu loads on its first calc.
    menu->state_frames = 60;
    return OK;
}

static void M_End(const SCENE to)
{
    M_MENU *const menu = &m_Menu;
    for (int32_t i = 0x15; i <= 0x24; i++) {
        Anm_Free(i);
    }
    Anm_FreeSurface(0);
    Anm_ClearMenuScripts();
    menu->added = false;
}

static RESULT M_BeginMenu(const SCENE from)
{
    const bool replays = m_OpenReplays;
    m_OpenReplays = false;
    return M_Begin(from, replays);
}

static RESULT M_BeginReplays(const SCENE from)
{
    m_OpenReplays = true;
    Scene_Request(SCENE_TITLE);
    return OK;
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_BeginMenu,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

const SCENE_STRATEGY g_SceneTitleReplays = {
    .begin = M_BeginReplays,
};

bool Title_IsIdle(void)
{
    return m_Menu.added
        && (m_Menu.state == M_STATE_WAIT_FOR_KEY
            || m_Menu.state == M_STATE_TITLE_MENU
            || m_Menu.state == M_STATE_REPLAYS);
}

ANM_VM *Title_GetSprite(const int32_t index)
{
    return &m_Menu.sprites[index];
}

int32_t Title_GetCursor(void)
{
    return m_Menu.cursor;
}

void Title_Return(const TITLE_RETURN to, const int32_t cursor)
{
    m_Menu.next_state = m_ReturnStates[to];
    m_Menu.cursor = cursor;
}
