#include "th08/scenes/title.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/game_time.h"
#include "th08/loading.h"
#include "th08/menu.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/screen_effect.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"
#include "stg/replay_files.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 4
// The info screens run where the original's App calc adds the title.
#define M_INFO_CALC_PRIORITY 0
#define M_DRAW_PRIORITY 3
#define M_TITLE_SLOT 0x14
#define M_RESULT_TEXT_SLOT 0x16
#define M_IDLE_FRAMES 1500
#define M_INFO_FRAMES 6000
#define M_INFO_SKIP_FROM 180
#define M_INFO_SKIP_TO 5980
#define M_PAGE 15
#define M_ENTRIES 9
#define M_LOCKED_COLOR COLOR_ARGB(0xff, 0x40, 0x40, 0x40)

#define M_SKIP_INFO (BUTTONS_MASK_ok | BUTTONS_MASK_bomb)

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

// Names the entries of the title menu.
typedef enum {
    M_ENTRY_START,
    M_ENTRY_EXTRA_START,
    M_ENTRY_SPELL_PRACTICE,
    M_ENTRY_PRACTICE_START,
    M_ENTRY_REPLAY,
    M_ENTRY_RESULT,
    M_ENTRY_MUSIC_ROOM,
    M_ENTRY_OPTION,
    M_ENTRY_QUIT,
} M_ENTRY;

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

// Names the info screens, in the order the title shows them.
typedef enum {
    M_INFO_EXTRA,
    M_INFO_FINAL_A,
    M_INFO_ALL_EXTRA,
    M_INFO_COUNT,
} M_INFO;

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
    ANM_VM card_name; // the spell card name of the chosen replay
    // Holds the info screens still to show, and the frames of the one shown.
    bool infos[M_INFO_COUNT];
    int32_t info;
    int32_t info_frames;
    // Holds the previous button word of the calc that added the title. The
    // info screens never update it, as the original reads the buttons alone.
    uint16_t info_previous;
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
    "demo/demorpy0.rpy",
    "demo/demorpy1.rpy",
    "demo/demorpy2.rpy",
    "demo/demorpy3.rpy",
};

// By demo, the calc on which the demo fades out.
static const int32_t m_DemoFadeFrames[TITLE_DEMO_COUNT] = {
    6000,
    4800,
    4920,
    6900,
};

static const char *const m_InfoPaths[M_INFO_COUNT] = {
    [M_INFO_EXTRA] = "title/info00.jpg",
    [M_INFO_FINAL_A] = "title/info02.jpg",
    [M_INFO_ALL_EXTRA] = "title/info01.jpg",
};

static const STRING m_TitleHelp[M_ENTRIES] = {
    STRING_HELP_MENU_START,          STRING_HELP_MENU_EXTRA_START,
    STRING_HELP_MENU_SPELL_PRACTICE, STRING_HELP_MENU_PRACTICE_START,
    STRING_HELP_MENU_REPLAY,         STRING_HELP_MENU_RESULT,
    STRING_HELP_MENU_MUSIC_ROOM,     STRING_HELP_MENU_OPTION,
    STRING_HELP_MENU_QUIT,
};

static const char *const m_ShotNames[SHOT_TYPE_COUNT] = {
    "Rm & Yk", "Ms & Al", "Sk & Rr", "Ym & Yy", "Reimu  ", "Yukari ",
    "Marisa ", "Alice  ", "Sakuya ", "Remilia", "Youmu  ", "Yuyuko ",
};

static const char *const m_DifficultyNames[5] = {
    "Easy    ", "Normal  ", "Hard    ", "Lunatic ", "Extra   ",
};

static const char *const m_StageNames[STAGE_COUNT] = {
    "Stage1 ", "Stage2 ", "Stage3 ", "Stage4A", "Stage4B",
    "Stage5 ", "Stage6A", "Stage6B", "StageEX",
};

static M_TITLE m_Title;
static CHAIN_ELEM m_InfoElem;
static int32_t m_DemoIndex; // the demo played last
// Holds, by info screen, whether its content was open when the title last
// came up.
static bool m_InfoWasOpen[M_INFO_COUNT];

static const char *M_Name(
    const char *const *const names, const size_t count, const int32_t index)
{
    return index >= 0 && (size_t)index < count ? names[index] : "";
}

static bool M_IsInfoOpen(const M_INFO info)
{
    switch (info) {
    case M_INFO_EXTRA:
        return Progress_AnyShotHasExtraOpen();
    case M_INFO_FINAL_A:
        return Progress_AnyShotHasClearedFinalA();
    case M_INFO_ALL_EXTRA:
        return Progress_AllShotsHaveExtraOpen();
    case M_INFO_COUNT:
        break;
    }
    return false;
}

static bool M_IsEntryOpen(const int32_t entry)
{
    switch (entry) {
    case M_ENTRY_EXTRA_START:
        return Progress_AnyShotHasExtraOpen();
    case M_ENTRY_SPELL_PRACTICE:
        return Progress_AnyShotHasClearedFinalA();
    default:
        return true;
    }
}

// Shows the entry at the cursor chosen and the locked entries dark.
static void M_ShowEntries(const M_TITLE *const title)
{
    Menu_ShowChoice(1, M_ENTRIES, title->cursor);
    if (!M_IsEntryOpen(M_ENTRY_SPELL_PRACTICE)) {
        Menu_GetSprite(M_ENTRY_SPELL_PRACTICE + 1)->color = M_LOCKED_COLOR;
    }
    if (!M_IsEntryOpen(M_ENTRY_EXTRA_START)) {
        Menu_GetSprite(M_ENTRY_EXTRA_START + 1)->color = M_LOCKED_COLOR;
    }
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
    Session_SetCharacter(file->shot);
    Session_SetShotType(file->shot % 2);
    int32_t stage = 0;
    while (stage < STAGE_COUNT - 1 && file->stages[stage] == nullptr) {
        stage++;
    }
    Session_SetStage(stage);
    Replay_Free(file);
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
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

// Opens the spell card practice and turns it on in the session.
static void M_OpenSpellSelect(M_TITLE *const title)
{
    Session_SetPractice(true);
    Session_SetSpellCardPractice(true);
    Menu_Interrupt(5);
    Menu_InterruptHelp(2);
    M_Push(title, M_STATE_SELECT, SCENE_EVENT_OPEN_SPELL_SELECT);
}

static void M_OpenReplays(M_TITLE *const title)
{
    Session_SetPractice(false);
    Session_SetSpellCardPractice(false);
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
    case M_ENTRY_START:
    case M_ENTRY_PRACTICE_START:
        Session_SetPractice(title->cursor == M_ENTRY_PRACTICE_START);
        Session_SetSpellCardPractice(false);
        M_OpenSelect(title);
        return CHAIN_CONTINUE;
    case M_ENTRY_EXTRA_START:
        if (M_IsEntryOpen(M_ENTRY_EXTRA_START)) {
            Session_SetPractice(false);
            Session_SetSpellCardPractice(false);
            M_OpenSelect(title);
            return CHAIN_CONTINUE;
        }
        // The original falls through to the spell card practice.
        [[fallthrough]];
    case M_ENTRY_SPELL_PRACTICE:
        if (M_IsEntryOpen(M_ENTRY_SPELL_PRACTICE)) {
            M_OpenSpellSelect(title);
            return CHAIN_CONTINUE;
        }
        // The original falls through to the replay menu.
        [[fallthrough]];
    case M_ENTRY_REPLAY:
        M_OpenReplays(title);
        return CHAIN_CONTINUE;
    case M_ENTRY_MUSIC_ROOM:
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
        Menu_InterruptHelp(2);
        return CHAIN_REMOVE;
    case M_ENTRY_RESULT:
        Scene_Notify(SCENE_EVENT_OPEN_SCORES);
        Menu_InterruptHelp(2);
        return CHAIN_REMOVE;
    case M_ENTRY_OPTION:
        title->cursor = 0;
        title->input_lockout = 0;
        title->sub_state = M_SUB_OPEN_OPTIONS;
        title->state_frames = 0;
        // Counts the frames once more, as the original runs the options'
        // calc here.
        M_Count(title);
        break;
    case M_ENTRY_QUIT:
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
    if (title->input_lockout == 0) {
        const M_STATE prev = title->prev_state;
        if (prev == M_STATE_TITLE && title->from != SCENE_SCORE_BROWSE) {
            Sound_PlayMusic(MENU_MUSIC);
        }
        if (prev == M_STATE_TITLE || prev == M_STATE_SELECT
            || prev == M_STATE_REPLAYS) {
            const RESULT result = Anm_LoadSurface(0, "title/title00.png");
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
        }
        Menu_StartSprites();
        Menu_Interrupt(2);
        if (g_Session->run.in_replay) {
            M_SetState(title, M_STATE_REPLAYS);
            Menu_Interrupt(13);
            Menu_InterruptHelp(2);
            Session_SetReplay(false);
            return CHAIN_AGAIN;
        }
        if (g_Menu->from_practice) {
            if (title->cursor == M_ENTRY_SPELL_PRACTICE) {
                M_OpenSpellSelect(title);
            } else {
                M_OpenSelect(title);
            }
            Menu_SetFromPractice(false);
            return CHAIN_AGAIN;
        }
        M_ShowEntries(title);
    }
    // The original renders one help text a calc.
    if (title->input_lockout < M_ENTRIES) {
        Menu_RenderHelpText(
            title->input_lockout, m_TitleHelp[title->input_lockout]);
        return M_Count(title);
    }
    title->input_lockout = 0;
    title->state_frames = 0;
    title->prev_cursor = -1;
    title->sub_state = M_SUB_MENU;
    title->idle_frames = 0;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateTitleMenu(M_TITLE *const title)
{
    const int32_t moved = Menu_MoveCursor(&title->cursor, M_ENTRIES);
    if (moved != 0) {
        while (!M_IsEntryOpen(title->cursor)) {
            title->cursor += moved;
        }
        M_ShowEntries(title);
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
        title->cursor = M_ENTRY_QUIT;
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
        if (status != CHAIN_CONTINUE || title->sub_state == M_SUB_ENTER) {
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

static const REPLAY_SUMMARY *M_GetSummary(const M_TITLE *const title)
{
    return &title->replays[title->replay_cursor].summary;
}

static bool M_StagePresent(const M_TITLE *const title, const int32_t index)
{
    return M_GetSummary(title)->stages[index];
}

static bool M_IsSpellCardReplay(const M_TITLE *const title)
{
    return M_GetSummary(title)->spell_card >= 0;
}

static void M_CopyReplays(M_TITLE *const title)
{
    title->replay_count = Saves_ListReplays(title->replays);
    title->replay_scan = Saves_GetReplayScan();
}

// Marks the playback choice at the cursor. A spell card replay has no
// third choice.
static void M_ChoosePlayback(M_TITLE *const title)
{
    for (int32_t i = 0; i < 2; i++) {
        Menu_GetSprite(0x6c + i)->pending_interrupt = 21;
    }
    if (!M_IsSpellCardReplay(title)) {
        Menu_GetSprite(0x6e)->pending_interrupt = 21;
    } else {
        Anm_SetAlpha(Menu_GetSprite(0x6e), 0);
    }
    Menu_GetSprite(0x6c + title->cursor)->pending_interrupt = 20;
}

static void M_MarkReplay(M_TITLE *const title, const int16_t interrupt)
{
    Menu_Interrupt(interrupt);
    Menu_GetSprite(title->replay_cursor % M_PAGE + 0x50)->pending_interrupt =
        17;
}

// Renders the spell card name of the chosen replay, as the original does
// for every replay that it opens.
static void M_RenderCardName(M_TITLE *const title)
{
    const REPLAY_SUMMARY *const summary =
        &title->replays[title->replay_cursor].summary;
    ANM_VM *const vm = &title->card_name;
    Anm_ClearVm(vm);
    Anm_ResetVm(vm);
    Anm_SetSprite(vm, MENU_FIRST_RESULT_TEXT_SPRITE + 11);
    vm->anchor = 3;
    vm->font_width = 15;
    vm->font_height = 15;
    const RESULT result =
        Anm_RenderText(vm, 0xffffff, 0, "%s", summary->spell_card_name);
    Result_Log(result, LOG_LEVEL_WARNING);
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
        while (title->cursor < STAGE_COUNT - 1
               && !M_StagePresent(title, title->cursor)) {
            title->cursor++;
        }
        M_RenderCardName(title);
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
    const int32_t moved = Menu_MoveCursor(&title->cursor, STAGE_COUNT);
    if (moved < 0) {
        while (!M_StagePresent(title, title->cursor)) {
            title->cursor--;
            if (title->cursor < 0) {
                title->cursor = STAGE_COUNT - 1;
            }
        }
    } else if (moved > 0) {
        while (!M_StagePresent(title, title->cursor)) {
            title->cursor++;
            if (title->cursor >= STAGE_COUNT) {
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

// Sets the session up to play the replay at path from stage and notifies
// SCENE_EVENT_START. choice is the replay menu's playback choice.
static RESULT M_SetUpReplay(
    const REPLAY_SUMMARY *const summary, const char *const path,
    const int32_t stage, const int32_t choice)
{
    SCENE_EVENT_START_ARGS start = {
        .kind = SCENE_EVENT_START_REPLAY,
        .replay_choice = choice,
    };
    FAIL_IF(!M_SetReplayPath(&start, path), "replay path is too long");
    Session_SetDifficulty(summary->difficulty);
    Session_SetCharacter(summary->shot);
    Session_SetSpellCardPractice(summary->spell_card >= 0);
    Session_SetPracticeSpellCard(summary->spell_card);
    Session_SetStage(stage);
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Sound_StopMusic();
    return OK;
}

static CHAIN_STATUS M_UpdateReplayPlayback(M_TITLE *const title)
{
    const int32_t count = M_IsSpellCardReplay(title) ? 2 : 3;
    if (Menu_MoveCursor(&title->cursor, count) != 0) {
        M_ChoosePlayback(title);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        const SAVED_REPLAY *const replay =
            &title->replays[title->replay_cursor];
        const RESULT result = M_SetUpReplay(
            &replay->summary, replay->path, title->replay_stage, title->cursor);
        if (Result_Log(result, LOG_LEVEL_ERROR)) {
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
    // the stage pick, the playback choice, and the way back.
    switch (title->sub_state) {
    case M_SUB_ENTER:
        if (title->input_lockout == 0) {
            if (title->prev_state != M_STATE_REPLAYS) {
                const RESULT result = Anm_LoadSurface(0, "title/select00.png");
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
        if (title->input_lockout >= 8) {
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
            title->cursor = M_ENTRY_REPLAY;
            return CHAIN_CONTINUE;
        }
        break;
    default:
        break;
    }
    return M_Count(title);
}

static RESULT M_FinishAdded(M_TITLE *title);

// Moves on to the next info screen to show, or returns false after the
// last.
static bool M_NextInfo(M_TITLE *const title)
{
    while (title->info < M_INFO_COUNT && !title->infos[title->info]) {
        title->info++;
    }
    if (title->info >= M_INFO_COUNT) {
        return false;
    }
    title->infos[title->info] = false;
    title->info_frames = 0;
    Result_Log(Anm_LoadSurface(0, m_InfoPaths[title->info]), LOG_LEVEL_WARNING);
    return true;
}

// Runs the info screens. The original shows them inside the calc that adds
// the title, so what the title starts after the last screen runs in that
// same calc: the fade in, then the title's first update. No other calc
// runs while a screen shows.
static CHAIN_STATUS M_CalcInfo(void *const arg)
{
    M_TITLE *const title = &m_Title;
    const uint16_t word = g_Buttons->word & M_SKIP_INFO;
    if (title->info_frames >= M_INFO_SKIP_FROM
        && title->info_frames < M_INFO_SKIP_TO && word != 0
        && word != (title->info_previous & M_SKIP_INFO)) {
        title->info_frames = M_INFO_SKIP_TO;
        Sound_PlayEffect(SOUND_EFFECT_OK);
    }
    title->info_frames++;
    if (title->info_frames < M_INFO_FRAMES || M_NextInfo(title)) {
        return CHAIN_STOP;
    }
    title->info = M_INFO_COUNT;
    Anm_FreeSurface(0);
    const RESULT result = M_FinishAdded(title);
    if (!IS_OK(result)) {
        title->state = M_STATE_LEAVE;
        return M_FailLoad(result);
    }
    return CHAIN_REMOVE;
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

static bool M_ShowsInfo(const M_TITLE *const title)
{
    return title->info < M_INFO_COUNT;
}

static CHAIN_STATUS M_Update(void)
{
    M_TITLE *const title = &m_Title;
    if (M_ShowsInfo(title)) {
        return CHAIN_CONTINUE;
    }
    const CHAIN_STATUS status = m_Screens[title->state]->update(title);
    if (status == CHAIN_REMOVE) {
        return CHAIN_REMOVE;
    }
    Menu_Step();
    return status;
}

// Draws the info screen with its fades, whose alpha wraps to a byte as in
// the original.
static void M_DrawInfo(const M_TITLE *const title)
{
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    const int32_t frame = title->info_frames;
    const GFX_RECT screen = { 0, 0, 639, 479 };
    if (frame < 20) {
        const uint8_t alpha = (uint8_t)((60 - frame) * 255 / 20);
        Anm_DrawRect(screen, (uint32_t)alpha << 24);
    } else if (frame > M_INFO_FRAMES - 60) {
        const uint8_t alpha = (uint8_t)((frame - M_INFO_SKIP_TO) * 255 / 20);
        Anm_DrawRect(screen, (uint32_t)alpha << 24);
    }
}

static void M_SetRowColor(const bool chosen, const uint32_t other)
{
    Ascii_SetColor(chosen ? COLOR_WHITE : other);
}

// Draws the spell card name a row below the score of a spell card replay.
static void M_DrawCardName(const M_TITLE *const title)
{
    ANM_VM vm = title->card_name;
    vm.pos = g_Menu->sprites[0x61].pos;
    vm.pos.y += 16.0f;
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    Anm_DrawUnrotated(&vm, &draw);
}

static void M_DrawReplayStages(
    const M_TITLE *const title, const REPLAY_SUMMARY *const summary)
{
    for (int32_t i = 0; i < STAGE_COUNT; i++) {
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
        const VEC3 pos = g_Menu->sprites[0x60 + i].pos;
        if (summary->stages[i]) {
            Ascii_AddFormat(
                pos, g_Strings[STRING_MENU_STAGE], m_StageNames[i],
                summary->stage_scores[i]);
        } else {
            Ascii_AddFormat(
                pos, g_Strings[STRING_MENU_STAGE_EMPTY], m_StageNames[i]);
        }
    }
}

static void M_DrawReplays(const M_TITLE *const title)
{
    const ANM_VM *text = &g_Menu->sprites[0x4f];
    Ascii_AddString(text->pos, g_Strings[STRING_MENU_REPLAY_HEADER]);
    const int32_t top = title->replay_cursor - title->replay_cursor % M_PAGE;
    for (int32_t j = top; j < top + M_PAGE && j < title->replay_count; j++) {
        const REPLAY_SUMMARY *const summary = &title->replays[j].summary;
        const char *const label = title->replays[j].label;
        const char *const shot = M_Name(m_ShotNames, 12, summary->shot);
        text++;
        Ascii_SetHighlight(j == title->replay_cursor);
        M_SetRowColor(
            j == title->replay_cursor, COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
        if (summary->spell_card < 0) {
            Ascii_AddFormat(
                text->pos, g_Strings[STRING_MENU_REPLAY], label, summary->name,
                summary->date, shot,
                M_Name(m_DifficultyNames, 5, summary->difficulty));
        } else {
            Ascii_AddFormat(
                text->pos, g_Strings[STRING_MENU_REPLAY_SPELL_CARD], label,
                summary->name, summary->date, shot, summary->spell_card + 1);
        }
    }
    if (title->sub_state == M_SUB_REPLAY_STAGE
        || title->sub_state == M_SUB_REPLAY_PLAYBACK) {
        const REPLAY_SUMMARY *const summary = M_GetSummary(title);
        Ascii_SetColor(COLOR_WHITE);
        Ascii_SetHighlight(false);
        if (isnan(summary->slowdown) && signbit(summary->slowdown)) {
            Ascii_AddString(g_Menu->sprites[0x4e].pos, "       -nan(ind)%");
        } else {
            Ascii_AddFormat(
                g_Menu->sprites[0x4e].pos, g_Strings[STRING_MENU_SLOWDOWN],
                (double)summary->slowdown);
        }
        Ascii_AddString(
            g_Menu->sprites[0x5f].pos, g_Strings[STRING_MENU_STAGE_HEADER]);
        if (summary->spell_card < 0) {
            M_DrawReplayStages(title, summary);
        } else {
            Ascii_AddFormat(
                g_Menu->sprites[0x61].pos,
                g_Strings[STRING_MENU_SPELL_CARD_SCORE],
                summary->spell_card + 1, (int32_t)summary->score);
            M_DrawCardName(title);
        }
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
}

static void M_Draw(void)
{
    M_TITLE *const title = &m_Title;
    if (M_ShowsInfo(title)) {
        M_DrawInfo(title);
        return;
    }
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    Loading_DrawOverCopy();
    Menu_Draw();
    if (title->state == M_STATE_REPLAYS) {
        M_DrawReplays(title);
    }
}

// Runs the part of the original's InitTitleScene after the info screens,
// and its loading thread.
static RESULT M_FinishAdded(M_TITLE *const title)
{
    title->state = M_STATE_TITLE;
    switch (title->from) {
    case SCENE_GAMEPLAY:
    case SCENE_SCORE_ENTRY:
        title->cursor = g_Session->run.difficulty >= DIFFICULTY_EXTRA;
        break;
    case SCENE_SCORE_BROWSE:
        title->cursor = M_ENTRY_RESULT;
        break;
    case SCENE_MUSIC_ROOM:
        title->cursor = M_ENTRY_MUSIC_ROOM;
        break;
    default:
        title->cursor = M_ENTRY_START;
        break;
    }
    if (g_Session->run.in_practice) {
        title->cursor = g_Session->run.in_spell_card_practice
            ? M_ENTRY_SPELL_PRACTICE
            : M_ENTRY_PRACTICE_START;
        Menu_SetFromPractice(true);
    }
    Session_SetPractice(false);
    Session_SetSpellCardPractice(false);
    if (title->from != SCENE_NONE) {
        Loading_Start((VEC3) { 500.0f, 440.0f, 0.0f });
    }
    if (title->from == SCENE_GAMEPLAY) {
        ScreenEffect_StartLoadingFade();
    }
    MUST(Anm_Load(M_TITLE_SLOT, "title01.anm", MENU_FIRST_SPRITE));
    MUST(Anm_Load(
        M_RESULT_TEXT_SLOT, "resulttext.anm", MENU_FIRST_RESULT_TEXT_SPRITE));
    Menu_StartHelp();
    ScreenEffect_FadeIn(70, 0xffffff);
    Loading_Stop();
    ScreenEffect_EndLoadingFade();
    Session_SetDemo(false);
    return OK;
}

static RESULT M_Init(void)
{
    m_DemoIndex = TITLE_DEMO_COUNT - 1;
    for (int32_t i = 0; i < M_INFO_COUNT; i++) {
        m_InfoWasOpen[i] = true;
    }
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    M_TITLE *const title = &m_Title;
    memset(title, 0, sizeof(*title));
    ScreenEffect_StopFor(0);
    Menu_Clear();
    title->from = from;
    GameTime_Resume();
    if (g_Session->run.in_replay) {
        Session_SetCharacter(SHOT_TYPE_BARRIER_TEAM);
    }
    if (g_Session->run.in_demo) {
        Session_SetReplay(false);
    }
    title->info = M_INFO_COUNT;
    for (int32_t i = 0; i < M_INFO_COUNT; i++) {
        title->infos[i] = M_IsInfoOpen((M_INFO)i) && !m_InfoWasOpen[i];
    }
    Progress_LoadTitleProgress();
    for (int32_t i = 0; i < M_INFO_COUNT; i++) {
        m_InfoWasOpen[i] = M_IsInfoOpen((M_INFO)i);
    }
    Progress_UnlockLastWords();
    title->added = true;
    title->info = 0;
    title->info_previous = g_Buttons->previous_word;
    if (M_NextInfo(title)) {
        Chain_InitElem(&m_InfoElem, M_CalcInfo, nullptr);
        return Chain_AddCalc(&m_InfoElem, M_INFO_CALC_PRIORITY);
    }
    return M_FinishAdded(title);
}

static void M_End(const SCENE to)
{
    M_TITLE *const title = &m_Title;
    Chain_Remove(&m_InfoElem);
    Anm_Free(M_TITLE_SLOT);
    Anm_Free(M_RESULT_TEXT_SLOT);
    Anm_FreeSurface(0);
    title->added = false;
}

const char *Title_GetDemoPath(const int32_t index)
{
    return m_DemoPaths[index];
}

bool Title_IsIdle(void)
{
    return m_Title.added && !M_ShowsInfo(&m_Title)
        && ((m_Title.state == M_STATE_TITLE && m_Title.sub_state == M_SUB_MENU)
            || m_Title.state == M_STATE_REPLAYS);
}

bool Title_IsSplashing(void)
{
    return m_Title.added && M_ShowsInfo(&m_Title);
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
