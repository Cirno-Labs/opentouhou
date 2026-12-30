#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th09/addresses.h"
#include "replay/th09/harness.h"
#include "replay/th09/retail_state.h"
#include "th09/side.h"

#include "core/base/utils.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Hooks retail th09 1.50a for the retail backend, as th09retail.dll.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
typedef int(__attribute__((thiscall)) * M_RUN_CALC_CHAIN_FN)(void *chain);
typedef void(__attribute__((thiscall)) * M_ADD_STRING_FN)(
    void *text, void *pos, const char *string);
typedef int(__attribute__((fastcall)) * M_CALLBACK_FN)(void *arg);
typedef uint16_t(__attribute__((fastcall)) * M_READ_BUTTONS_FN)(int player);
typedef void(__attribute__((thiscall)) * M_FINISH_FN)(void *app);
typedef int(__attribute__((thiscall)) * M_PRELOAD_SURFACE_FN)(
    void *engine, int index, const char *path);
typedef int(__attribute__((thiscall)) * M_APP_FN)(void *app);
typedef int(__attribute__((thiscall)) * M_FADE_OUT_MUSIC_FN)(
    void *app, float seconds);
typedef int(__attribute__((thiscall)) * M_PLAY_MUSIC_BY_ID_FN)(
    void *app, int id, int arg);
typedef int(__attribute__((thiscall)) * M_PLAY_MUSIC_FN)(
    void *app, char *path, int heard);
typedef void(__attribute__((thiscall)) * M_QUEUE_SOUND_COMMAND_FN)(
    void *player, int type, int arg, char *path);
#pragma GCC diagnostic pop

// Points the calls of a function of the original at a hook.
typedef struct {
    uintptr_t target;
    uintptr_t hook;
    // Counts the calls of target in RETAIL_TEXT.
    size_t calls;
} M_CALL_HOOK;

typedef struct {
    // Counts the effects of the original's queue that M_Audio has taken.
    int32_t seen_effects;
    // Tells that M_EmptySoundQueue has run once.
    bool emptied;
    AUDIO_QUEUE queue;
} M_AUDIO;

static M_AUDIO m_Audio;

static const CLOCK_RANGE m_Pacing[] = {
    { RETAIL_GET_TIME, RETAIL_GET_TIME_SIZE },
    { RETAIL_MEASURE_REFRESH_RATE, RETAIL_MEASURE_REFRESH_RATE_SIZE },
};

static const char *const m_Private[] = { "score.dat", "scoretmp", "replay" };

// Copies the title's state while its callback still owns the menu. The
// chain can free that object before the end-of-calc hooks run.
static bool m_MenuIdle;
static bool m_TitleLoaded;
static bool m_TitleReadyAtCalc;

// Tells whether the start-up loading ended, from the first calc after it.
static bool m_Loaded;

static size_t M_Audio(
    void *const context, AUDIO_EVENT *const out, const size_t max)
{
    // The music hooks queued the calc's music changes as they ran, so the
    // effects that the calc added to the original's queue come after them.
    const int32_t *const effects = RETAIL_SOUND_PLAYER_AT->queue;
    while (m_Audio.seen_effects < RETAIL_SOUND_QUEUE_SIZE
           && effects[m_Audio.seen_effects] >= 0) {
        AudioQueue_Add(
            &m_Audio.queue, AUDIO_EVENT_EFFECT, effects[m_Audio.seen_effects],
            nullptr);
        m_Audio.seen_effects++;
    }
    return AudioQueue_Take(&m_Audio.queue, out, max);
}

// Empties the original's queue of sound effects, as PlayQueuedSounds does
// with sound on.
static void M_EmptySoundQueue(void)
{
    // PlayQueuedSounds runs after the frame's calcs. The original starts
    // the queue with zeros, which read as effect 0, so M_RunCalcChain
    // empties it once before the first calc.
    for (int32_t i = 0; i < RETAIL_SOUND_QUEUE_SIZE; i++) {
        RETAIL_SOUND_PLAYER_AT->queue[i] = -1;
    }
    m_Audio.seen_effects = 0;
    m_Audio.emptied = true;
}

static bool M_Idle(void *const context)
{
    return RETAIL_APP_AT->cur_scene == RETAIL_SCENE_TITLE && m_MenuIdle;
}

static void M_Seed(void *const context)
{
    RETAIL_RNG_AT->seed = 0;
    RETAIL_RNG_AT->generated = 0;
}

static void M_RequestFullRepaint(void *const context)
{
    RETAIL_APP_AT->redraw_frames = RETAIL_REDRAW_FRAMES;
}

// Tells whether the loads of start-up ended: the title is up, and neither
// the App's sub thread nor the title's own loading thread runs. How many
// calcs they take depends on the machine.
static bool M_IsLoaded(void)
{
    const RETAIL_APP *const app = RETAIL_APP_AT;
    if (app->cur_scene != RETAIL_SCENE_TITLE || app->loading_thread_state != 0
        || app->sub_thread_running != 0) {
        return false;
    }
    return m_TitleLoaded;
}

// Tells whether a load runs that the native port does at once: a match's,
// or the title's as it comes back after a game. A game that ends sets the
// match's loading state without a load and leaves it set at the title.
static bool M_IsLoading(void)
{
    if (RETAIL_APP_AT->cur_scene == RETAIL_SCENE_TITLE) {
        return !M_IsLoaded();
    }
    return RETAIL_GAME_MANAGER_AT->loading_thread_state != 0;
}

// Tells whether a calc only ended the match: the game manager marks the
// next load before a thread runs it, in a calc that the native port has
// too.
static bool M_EndedStage(void)
{
    return RETAIL_APP_AT->cur_scene != RETAIL_SCENE_TITLE
        && RETAIL_GAME_MANAGER_AT->loading_thread_state == 1
        && RETAIL_APP_AT->sub_thread_running == 0;
}

// Tells whether the match's loading thread reached its end and waits for
// the next calc to let it finish.
static volatile LONG m_LoadEnding;
static volatile LONG m_TitleLoadEnding;

// Lets the title's loader start its fade and finish before a calc, so the
// first ready calc runs the fade and the menu together.
static void M_FinishTitleLoad(void)
{
    if (InterlockedCompareExchange(&m_TitleLoadEnding, 0, 1) != 1) {
        return;
    }
    const volatile RETAIL_APP *const app = RETAIL_APP_AT;
    const volatile RETAIL_MAIN_MENU *const menu = RETAIL_MAIN_MENU_PTR;
    while (app->sub_thread_running != 0 && menu->loading_state != 2) {
        Sleep(0);
    }
    m_TitleLoaded = menu->loading_state == 0;
}

// Lets the match's loading thread finish before a calc when it reached
// its end, so that every calc sees it either running or done. It needs
// the calcs only while the game manager holds it.
static void M_FinishStageLoad(void)
{
    if (InterlockedCompareExchange(&m_LoadEnding, 0, 1) != 1) {
        return;
    }
    const volatile RETAIL_GAME_MANAGER *const manager = RETAIL_GAME_MANAGER_AT;
    while (manager->loading_thread_state == 1
           && (manager->state_flags & RETAIL_GAME_MANAGER_HOLD_LOADING) == 0) {
        Sleep(0);
    }
}

// Takes buttons into input as ReadButtons does after its read.
static void M_Take(RETAIL_PLAYER_INPUT *const input, const uint16_t buttons)
{
    input->previous = input->held;
    input->held = buttons;
    input->repeated = 0;
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(input->held_frames); i++) {
        uint16_t *const held = &input->held_frames[i];
        if ((buttons & (1u << i)) == 0) {
            *held = 0;
            continue;
        }
        (*held)++;
        if (*held >= RETAIL_REPEAT_START) {
            input->repeated |= (uint16_t)(1u << i);
            *held -= RETAIL_REPEAT_PERIOD;
        }
    }
    const uint16_t changed = input->held ^ input->previous;
    input->pressed = changed & input->held;
    input->released = changed & (uint16_t)~input->held;
}

// Reads what a person holds as the menus' input does, from the keyboard
// and both pads, and leaves that input as it was.
static uint32_t M_ReadHeld(void)
{
    RETAIL_PLAYER_INPUT *const input = &RETAIL_PLAYER_INPUTS_AT[SIDE_SHARED];
    const RETAIL_PLAYER_INPUT saved = *input;
    const uint16_t held = ((M_READ_BUTTONS_FN)RETAIL_READ_BUTTONS)(SIDE_SHARED);
    *input = saved;
    return held;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
// Gives the low half of the frame's buttons to P1 and the high half to P2;
// the menus' input reads both.
static void __attribute__((fastcall)) M_ReadInputs(void)
{
    const uint32_t buttons = Retail_Buttons(M_ReadHeld);
    const uint16_t p1 = (uint16_t)(buttons & ((1u << TH09_P2_SHIFT) - 1));
    const uint16_t p2 = (uint16_t)(buttons >> TH09_P2_SHIFT);
    RETAIL_PLAYER_INPUT *const inputs = RETAIL_PLAYER_INPUTS_AT;
    M_Take(&inputs[SIDE_P1], p1);
    M_Take(&inputs[SIDE_P2], p2);
    M_Take(&inputs[SIDE_SHARED], p1 | p2);
}

// Brackets each calc from the first one after start-up's loading, which
// also seeds the RNG, and skips those that a later load holds: the native
// port loads at once. Returns 0 to quit.
static int __attribute__((thiscall)) M_RunCalcChain(void *const chain)
{
    if (RETAIL_APP_AT->cur_scene != RETAIL_SCENE_TITLE) {
        m_TitleLoaded = false;
    }
    m_MenuIdle = false;
    m_TitleReadyAtCalc = false;
    if (!m_Audio.emptied) {
        M_EmptySoundQueue();
    }
    M_FinishTitleLoad();
    m_Loaded = m_Loaded || M_IsLoaded();
    if (!m_Loaded) {
        const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
        M_EmptySoundQueue();
        return result;
    }
    M_FinishStageLoad();
    const bool title_threads_ready =
        RETAIL_APP_AT->cur_scene == RETAIL_SCENE_TITLE
        && RETAIL_APP_AT->loading_thread_state == 0
        && RETAIL_APP_AT->sub_thread_running == 0;
    const bool loading = M_IsLoading();
    Retail_StartCalc();
    const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
    // A title's own loader can finish between calcs. Its live callback
    // observes that before updating, even when the previous snapshot did
    // not; that calc was ready when it started and must not be skipped.
    if ((loading && !(title_threads_ready && m_TitleReadyAtCalc))
        || (M_IsLoading() && !M_EndedStage())) {
        Retail_SkipCalc();
        // A skipped calc's effects, such as those of the loading thread,
        // stay queued and count with the next calc that ends.
        return result;
    }
    Retail_EndCalc();
    M_EmptySoundQueue();
    return result;
}

// Shows the driver's rate in place of the one that DrawFps formatted.
static void __attribute__((thiscall)) M_AddFps(
    void *const text, void *const pos, const char *const string)
{
    const FPS measured = {
        .available = string[0] != '\0',
        .rate = strtof(string, nullptr),
    };
    const FPS shown = Retail_Fps(measured);
    char buffer[32] = "";
    if (shown.available) {
        snprintf(buffer, sizeof(buffer), "%.02ffps", (double)shown.rate);
    }
    ((M_ADD_STRING_FN)RETAIL_ADD_STRING)(text, pos, buffer);
}

// Ends the calc's row when the chain restarts within the frame.
static int __attribute__((fastcall)) M_PlayOnUpdate2(void *const replay)
{
    const int result = ((M_CALLBACK_FN)RETAIL_PLAY_ON_UPDATE_2)(replay);
    if (result == RETAIL_CHAIN_RESTART) {
        Retail_RestartCalc();
    }
    return result;
}

// Holds the match's loading thread at its end until a calc starts, for
// M_FinishStageLoad.
static void __attribute__((thiscall)) M_FinishLoadingSprites(void *const app)
{
    ((M_FINISH_FN)RETAIL_FINISH_LOADING_SPRITES)(app);
    InterlockedExchange(&m_LoadEnding, 1);
    while (InterlockedCompareExchange(&m_LoadEnding, 1, 1) != 0) {
        Sleep(0);
    }
}

// Holds the title's loader before its fade until a calc can finish it.
static int __attribute__((thiscall)) M_PreloadTitle(
    void *const engine, const int index, const char *const path)
{
    const int result =
        ((M_PRELOAD_SURFACE_FN)RETAIL_PRELOAD_SURFACE)(engine, index, path);
    InterlockedExchange(&m_TitleLoadEnding, 1);
    while (InterlockedCompareExchange(&m_TitleLoadEnding, 1, 1) != 0) {
        Sleep(0);
    }
    return result;
}

// Pins the calendar outside the original's wall clock, as the native
// startup hook does, so post-game dates stay reproducible.
static void __attribute__((fastcall)) M_FormatDate(char *const date)
{
    memcpy(date, "00/01/01", 9);
}

// Samples the live menu before the chain can remove its callback owner.
static int __attribute__((fastcall)) M_MainMenuOnUpdate(void *const menu)
{
    const RETAIL_MAIN_MENU *const title = menu;
    m_TitleReadyAtCalc = title->loading_state == 0;
    const int result = ((M_CALLBACK_FN)RETAIL_MAIN_MENU_ON_UPDATE)(menu);
    m_TitleLoaded = title->loading_state == 0;
    m_MenuIdle = m_TitleLoaded
        && ((title->state == RETAIL_MAIN_MENU_TITLE
             && title->sub_state == RETAIL_MAIN_MENU_TITLE_READY)
            || title->state == RETAIL_MAIN_MENU_REPLAYS);
    return result;
}

// Returns the track of the piece with id in g_BgmInfos, or nullptr when
// there is none.
static const char *M_FindPiece(const int id, char track[AUDIO_TRACK_SIZE])
{
    for (int32_t i = 0; i < RETAIL_BGM_INFO_COUNT; i++) {
        if (RETAIL_BGM_INFOS_AT[i].id == id) {
            AudioEvents_TrackName(RETAIL_BGM_INFOS_AT[i].path, track);
            return track;
        }
    }
    return nullptr;
}

// Queues a resume: PlayBgm plays the stream on from where StopMusic
// stopped it. Each music hook queues its request at entry, before the
// original checks that music is on.
static int __attribute__((thiscall)) M_PlayBgm(void *const app)
{
    AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_RESUME, 0, nullptr);
    return ((M_APP_FN)RETAIL_PLAY_BGM)(app);
}

// Queues nothing for an id that g_BgmInfos lacks, which the original
// ignores.
static int __attribute__((thiscall)) M_PlayMusicById(
    void *const app, const int id, const int arg)
{
    char track[AUDIO_TRACK_SIZE];
    if (M_FindPiece(id, track) != nullptr) {
        AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_PLAY, 0, track);
    }
    return ((M_PLAY_MUSIC_BY_ID_FN)RETAIL_PLAY_MUSIC_BY_ID)(app, id, arg);
}

static int __attribute__((thiscall)) M_PlayMusic(
    void *const app, char *const path, const int heard)
{
    char track[AUDIO_TRACK_SIZE];
    AudioEvents_TrackName(path, track);
    AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_PLAY, 0, track);
    return ((M_PLAY_MUSIC_FN)RETAIL_PLAY_MUSIC)(app, path, heard);
}

static int __attribute__((thiscall)) M_StopMusic(void *const app)
{
    AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_STOP, 0, nullptr);
    return ((M_APP_FN)RETAIL_STOP_MUSIC)(app);
}

// Queues the fade's length in frames as the wave music counts it.
static int __attribute__((thiscall)) M_FadeOutMusic(
    void *const app, const float seconds)
{
    // The original stretches the fade while the game runs slow, passes
    // its seconds to the sound thread as an int, and fades 60 frames a
    // second.
    const float speed = RETAIL_APP_AT->game_speed;
    const float duration =
        speed == 0.0f || speed > 1.0f ? seconds : seconds / speed;
    const int32_t whole_seconds = (int32_t)duration;
    AudioQueue_Add(
        &m_Audio.queue, AUDIO_EVENT_MUSIC_FADE, whole_seconds * 60, nullptr);
    return ((M_FADE_OUT_MUSIC_FN)RETAIL_FADE_OUT_MUSIC)(app, seconds);
}

// Queues the pause and the resume, which the original asks for whether
// music is on or not.
static void __attribute__((thiscall)) M_QueueSoundCommand(
    void *const player, const int type, const int arg, char *const path)
{
    if (type == RETAIL_SOUND_COMMAND_PAUSE) {
        AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_PAUSE, 0, nullptr);
    } else if (type == RETAIL_SOUND_COMMAND_RESUME) {
        AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_RESUME, 0, nullptr);
    }
    ((M_QUEUE_SOUND_COMMAND_FN)RETAIL_QUEUE_SOUND_COMMAND)(
        player, type, arg, path);
}
#pragma GCC diagnostic pop

static RESULT M_HookMusic(void)
{
    // clang-format off
    const M_CALL_HOOK hooks[] = {
        { RETAIL_PLAY_BGM, (uintptr_t)M_PlayBgm, RETAIL_PLAY_BGM_CALLS },
        { RETAIL_PLAY_MUSIC_BY_ID, (uintptr_t)M_PlayMusicById, RETAIL_PLAY_MUSIC_BY_ID_CALLS },
        { RETAIL_PLAY_MUSIC, (uintptr_t)M_PlayMusic, RETAIL_PLAY_MUSIC_CALLS },
        { RETAIL_STOP_MUSIC, (uintptr_t)M_StopMusic, RETAIL_STOP_MUSIC_CALLS },
        { RETAIL_FADE_OUT_MUSIC, (uintptr_t)M_FadeOutMusic, RETAIL_FADE_OUT_MUSIC_CALLS },
        { RETAIL_QUEUE_SOUND_COMMAND, (uintptr_t)M_QueueSoundCommand, RETAIL_QUEUE_SOUND_COMMAND_CALLS },
    };
    // clang-format on
    for (size_t i = 0; i < ARRAY_SIZE(hooks); i++) {
        const M_CALL_HOOK *const hook = &hooks[i];
        MUST(Patch_CallsIn(
            RETAIL_TEXT, RETAIL_TEXT_SIZE, hook->target, hook->hook,
            hook->calls));
    }
    return OK;
}

static RESULT M_Hook(void *const context)
{
    MUST(M_HookMusic());
    MUST(Patch_Call(
        RETAIL_FORMAT_DATE_CALL, RETAIL_FORMAT_DATE, (uintptr_t)M_FormatDate));
    MUST(Patch_Call(
        RETAIL_RUN_CALC_CHAIN_CALL, RETAIL_RUN_CALC_CHAIN,
        (uintptr_t)M_RunCalcChain));
    MUST(Patch_Value32(
        RETAIL_PLAY_ON_UPDATE_2_SITE, RETAIL_PLAY_ON_UPDATE_2,
        (uint32_t)(uintptr_t)M_PlayOnUpdate2));
    MUST(Patch_Value32(
        RETAIL_MAIN_MENU_ON_UPDATE_SITE, RETAIL_MAIN_MENU_ON_UPDATE,
        (uint32_t)(uintptr_t)M_MainMenuOnUpdate));
    MUST(Patch_Call(
        RETAIL_FINISH_LOADING_SPRITES_CALL, RETAIL_FINISH_LOADING_SPRITES,
        (uintptr_t)M_FinishLoadingSprites));
    MUST(Patch_Call(
        RETAIL_PRELOAD_TITLE_CALL, RETAIL_PRELOAD_SURFACE,
        (uintptr_t)M_PreloadTitle));
    MUST(Patch_Call(
        RETAIL_READ_INPUTS_CALL, RETAIL_READ_INPUTS, (uintptr_t)M_ReadInputs));
    return Patch_Call(
        RETAIL_ADD_FPS_CALL, RETAIL_ADD_STRING, (uintptr_t)M_AddFps);
}

// Holds th09.cfg: Native's pad numbers, windowed, 32-bit color, no music
// or sound, no frame skip and the default volumes.
// The literal's terminating NUL is not part of the file.
static const char m_Config[] =
    // Each player's pad, keyboard and DirectInput buttons of shoot, bomb,
    // focus, menu, up, down, left, right and skip.
    "\x00\x00\x01\x00\x02\x00\x07\x00\xff\xff\xff\xff\xff\xff\xff\xff\x03\x00"
    "\x5a\x00\x58\x00\x10\x00\x1b\x00\x26\x00\x28\x00\x25\x00\x27\x00\x11\x00"
    "\x2c\x00\x2d\x00\x2a\x00\x01\x00\xc8\x00\xd0\x00\xcb\x00\xcd\x00\x1d\x00"
    "\x00\x00\x01\x00\x02\x00\x07\x00\xff\xff\xff\xff\xff\xff\xff\xff\x03\x00"
    "\x5a\x00\x58\x00\x10\x00\x1b\x00\x26\x00\x28\x00\x25\x00\x27\x00\x11\x00"
    "\x2c\x00\x2d\x00\x2a\x00\x01\x00\xc8\x00\xd0\x00\xcb\x00\xcd\x00\x1d\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00"
    // Version 0x90003.
    "\x03\x00\x09\x00"
    // Pad thresholds x and y.
    "\x58\x02\x58\x02"
    // The round bonus, color, music, sound, difficulty, windowed, frame
    // skip, the unknown byte at 0xb3, the key config's three switches,
    // each input's pad and the music and sound volumes.
    "\x00\x00\x00\x00\x01\x01\x00\x02"
    "\x00\x00\x00\x00\x01\x02\x64\x50"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    // Flags.
    "\x00\x00\x00\x00";
static_assert(sizeof(m_Config) - 1 == 0xcc);

static const STAGED_FILE m_Files[] = {
    { "th09.cfg", (const uint8_t *)m_Config, sizeof(m_Config) - 1 },
};

static const RETAIL_PORT m_Port = {
    .port = {
        .game = &g_Th09Harness,
        .sample = Th09Retail_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .request_full_repaint = M_RequestFullRepaint,
        .audio = M_Audio,
        .files = m_Files,
        .file_count = ARRAY_SIZE(m_Files),
    },
    .pacing = m_Pacing,
    .pacing_count = ARRAY_SIZE(m_Pacing),
    .private_paths = m_Private,
    .private_count = ARRAY_SIZE(m_Private),
    .hook = M_Hook,
};

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        Retail_Attach(&m_Port);
    } else if (reason == DLL_PROCESS_DETACH) {
        Retail_Detach();
    }
    return TRUE;
}
