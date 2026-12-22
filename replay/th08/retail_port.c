#include "replay/retail/iat.h"
#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th08/addresses.h"
#include "replay/th08/harness.h"
#include "replay/th08/retail_state.h"

#include "core/base/log.h"
#include "core/base/utils.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Hooks retail th08 1.00d for the retail backend, as th08retail.dll.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
typedef int(__attribute__((thiscall)) * M_RUN_CALC_CHAIN_FN)(void *chain);
typedef void(__attribute__((thiscall)) * M_ADD_STRING_FN)(
    void *text, void *pos, const char *string);
typedef int(__attribute__((fastcall)) * M_CALLBACK_FN)(void *arg);
typedef uint16_t(__attribute__((fastcall)) * M_READ_BUTTONS_FN)(void);
typedef void(__attribute__((thiscall)) * M_FINISH_FN)(void *app);
typedef void(__attribute__((thiscall)) * M_START_SCRIPTS_FN)(void *text);
typedef int(__attribute__((thiscall)) * M_PRELOAD_SURFACE_FN)(
    void *engine, int index, const char *path);
typedef RETAIL_PAD_BUTTONS *(__attribute__((fastcall)) * M_GET_PAD_BUTTONS_FN)(
    void);
#pragma GCC diagnostic pop

static const CLOCK_RANGE m_Pacing[] = {
    { RETAIL_GET_TIME, RETAIL_GET_TIME_SIZE },
    { RETAIL_MEASURE_REFRESH_RATE, RETAIL_MEASURE_REFRESH_RATE_SIZE },
};

static const char *const m_Private[] = { "score.dat", "replay", "backup" };

// Holds the title's MainMenu while its calc runs in the current calc.
static const RETAIL_MAIN_MENU *m_Menu;

// Tells whether the start-up loading ended, from the first calc after it.
static bool m_Loaded;

// The calcs of start-up's loading, which step its sprites: as many as the
// machine's timing lets the original run, some 18,600 here. The harness
// holds the title's load until the original ran this many, one more than
// the native port's M_STARTUP_LOAD_CALCS (src/th08/game.c), which leaves
// the sprites where the port's are.
#define M_STARTUP_LOAD_CALCS 30001
static int32_t m_StartupCalcs;

// Holds the pad buttons that the key configuration reads.
static RETAIL_PAD_BUTTONS m_PadButtons;

static bool M_Idle(void *const context)
{
    if (RETAIL_APP_AT->cur_scene != RETAIL_SCENE_TITLE || m_Menu == nullptr) {
        return false;
    }
    return (m_Menu->state == RETAIL_MAIN_MENU_TITLE
            && m_Menu->sub_state == RETAIL_MAIN_MENU_TITLE_READY)
        || m_Menu->state == RETAIL_MAIN_MENU_REPLAYS;
}

static void M_Seed(void *const context)
{
    RETAIL_RNG_AT->seed = 0;
    RETAIL_RNG_AT->generated = 0;
    RETAIL_ASCII_FRAME_COUNTER = 0;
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
    const RETAIL_MAIN_MENU *const menu = RETAIL_MAIN_MENU_PTR;
    if (menu == nullptr) {
        return true;
    }
    MEMORY_BASIC_INFORMATION mbi = {};
    if (VirtualQuery(&menu->loading_state, &mbi, sizeof(mbi)) == 0
        || mbi.State != MEM_COMMIT
        || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
        return true;
    }
    return menu->loading_state == 0;
}

// The handshake with the stage's loading thread at its end.
// m_LoadEnding tells that the thread reached its end and waits for the
// next calc to let it finish. m_LoadHeld is set while it waits there for
// the press that the stage clear missed, and cleared once it finished
// after the press.
static volatile LONG m_LoadEnding;
static bool m_LoadHeld;

// Held by each calc, and by the stage's loading thread from the start of
// the interface's scripts to its end. Only the loading thread touches
// m_ScriptsHeld.
static SRWLOCK m_CalcLock = SRWLOCK_INIT;
static bool m_ScriptsHeld;

// How long M_StartScripts waits for the load's calcs, in milliseconds.
#define M_LOAD_CALCS_TIMEOUT 10000

// Tells whether the game manager holds a stage's end for a press: a
// practice, a game clear or an Extra clear waits there with the loading
// state set and no thread running, and a stage clear with the next
// stage's loading thread held at its end.
static bool M_HoldsStageEnd(void)
{
    const RETAIL_GAME_MANAGER *const manager = RETAIL_GAME_MANAGER_AT;
    return manager->loading_thread_state == 1
        && (manager->state_flags & RETAIL_GAME_MANAGER_HOLD_LOADING) != 0
        && (RETAIL_APP_AT->sub_thread_running == 0 || m_LoadHeld);
}

// Tells whether the next calc leaves the game for the ending or the
// result screen, which load nothing: that calc runs the new scene's first
// calc and draws it.
static bool M_LeavesGame(void)
{
    const RETAIL_APP *const app = RETAIL_APP_AT;
    return app->cur_scene == RETAIL_SCENE_GAME
        && (app->scene == RETAIL_SCENE_ENDING
            || app->scene == RETAIL_SCENE_RESULT);
}

// Tells whether a load runs that the native port does at once: a stage's,
// or the title's as it comes back after a game. A game that ends sets the
// stage's loading state without a load, and it stays set in the calc that
// leaves the game and in the scenes that follow, which run no game
// manager.
static bool M_IsLoading(void)
{
    const int32_t scene = RETAIL_APP_AT->cur_scene;
    if (scene == RETAIL_SCENE_TITLE) {
        return !M_IsLoaded();
    }
    if (scene != RETAIL_SCENE_GAME) {
        return false;
    }
    return RETAIL_GAME_MANAGER_AT->loading_thread_state != 0
        && !M_HoldsStageEnd() && !M_LeavesGame();
}

// Tells whether a calc only ended the stage: the game manager marks the
// next load before a thread runs it, or lets a held load go with the
// press, in a calc that the native port has too.
static bool M_EndedStage(void)
{
    return RETAIL_APP_AT->cur_scene != RETAIL_SCENE_TITLE
        && RETAIL_GAME_MANAGER_AT->loading_thread_state == 1
        && (RETAIL_APP_AT->sub_thread_running == 0 || m_LoadHeld);
}

// Waits for a held load's thread to finish once a press let it go, so
// that the stage starts in the calc after the press.
static void M_FinishHeldLoad(void)
{
    const volatile RETAIL_GAME_MANAGER *const manager = RETAIL_GAME_MANAGER_AT;
    const volatile RETAIL_APP *const app = RETAIL_APP_AT;
    if (!m_LoadHeld
        || (manager->state_flags & RETAIL_GAME_MANAGER_HOLD_LOADING) != 0) {
        return;
    }
    while (app->sub_thread_running != 0) {
        Sleep(0);
    }
    m_LoadHeld = false;
}

// Lets the stage's loading thread finish before a calc when it reached
// its end, so that every calc sees it either running or done. It needs
// the calcs only while the game manager holds it: then it waits at its
// end for the press, and M_FinishHeldLoad lets it finish.
static void M_WaitForLoader(void)
{
    if (InterlockedCompareExchange(&m_LoadEnding, 0, 1) != 1) {
        return;
    }
    const volatile RETAIL_GAME_MANAGER *const manager = RETAIL_GAME_MANAGER_AT;
    while (manager->loading_thread_state == 1
           && (manager->state_flags & RETAIL_GAME_MANAGER_HOLD_LOADING) == 0) {
        Sleep(0);
    }
    m_LoadHeld = manager->loading_thread_state == 1;
}

// Tells whether the title's loading thread reached its fade in and waits
// for the next calc to let it finish.
static volatile LONG m_TitleLoadEnding;

// Holds the calcs once start-up ran its own until the title's loading
// thread reaches its fade in. A calc more steps the loading sprites past
// the native port's, as many as the thread's timing lets in.
static void M_AwaitTitleLoad(void)
{
    const volatile RETAIL_APP *const app = RETAIL_APP_AT;
    const DWORD start = GetTickCount();
    while (InterlockedCompareExchange(&m_TitleLoadEnding, 1, 1) == 0
           && app->cur_scene == RETAIL_SCENE_TITLE
           && app->loading_thread_state == 0 && app->sub_thread_running != 0
           && GetTickCount() - start < M_LOAD_CALCS_TIMEOUT) {
        Sleep(0);
    }
}

// Lets the title's loading thread start the fade in and finish before a
// calc when it reached its end, so that the fade first steps in the first
// calc that sees the title loaded, as the native port's does.
static void M_FinishTitleLoad(void)
{
    if (!m_Loaded && m_StartupCalcs < M_STARTUP_LOAD_CALCS) {
        return;
    }
    if (!m_Loaded) {
        M_AwaitTitleLoad();
    }
    if (InterlockedCompareExchange(&m_TitleLoadEnding, 0, 1) != 1) {
        return;
    }
    if (!m_Loaded && m_StartupCalcs > M_STARTUP_LOAD_CALCS) {
        LOG_WARNING("start-up loaded after %d calcs", m_StartupCalcs);
    }
    const volatile RETAIL_APP *const app = RETAIL_APP_AT;
    const volatile RETAIL_MAIN_MENU *const menu = RETAIL_MAIN_MENU_PTR;
    while (app->sub_thread_running != 0 && menu->loading_state != 2) {
        Sleep(0);
    }
}

static uint32_t M_ReadHeld(void)
{
    return ((M_READ_BUTTONS_FN)RETAIL_READ_BUTTONS)();
}

static uint32_t M_ReadPad(void)
{
    const RETAIL_PAD_BUTTONS *const pad =
        ((M_GET_PAD_BUTTONS_FN)RETAIL_GET_PAD_BUTTONS)();
    uint32_t held = 0;
    for (uint32_t i = 0; i < RETAIL_PAD_ASSIGNABLE; i++) {
        if ((pad->buttons[i] & RETAIL_PAD_BUTTON_DOWN) != 0) {
            held |= 1u << i;
        }
    }
    return held;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
static uint16_t __attribute__((fastcall)) M_ReadButtons(void)
{
    return (uint16_t)Retail_Buttons(M_ReadHeld);
}

// Gives the key configuration the driver's pad buttons.
static RETAIL_PAD_BUTTONS *__attribute__((fastcall)) M_GetPadButtons(void)
{
    const uint32_t held = Retail_PadButtons(M_ReadPad);
    memset(&m_PadButtons, 0, sizeof(m_PadButtons));
    for (uint32_t i = 0; i < RETAIL_PAD_ASSIGNABLE; i++) {
        if ((held & (1u << i)) != 0) {
            m_PadButtons.buttons[i] = RETAIL_PAD_BUTTON_DOWN;
        }
    }
    return &m_PadButtons;
}

// Brackets each calc from the first one after start-up's loading, which
// also seeds the RNG, and skips those that a later load holds: the native
// port loads at once. Returns 0 to quit.
static int __attribute__((thiscall)) M_RunCalcChain(void *const chain)
{
    m_Menu = nullptr;
    M_FinishTitleLoad();
    m_Loaded = m_Loaded || M_IsLoaded();
    if (!m_Loaded) {
        m_StartupCalcs++;
        return ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
    }
    AcquireSRWLockExclusive(&m_CalcLock);
    M_FinishHeldLoad();
    M_WaitForLoader();
    const bool loading = M_IsLoading();
    Retail_StartCalc();
    const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
    ReleaseSRWLockExclusive(&m_CalcLock);
    if (loading || (M_IsLoading() && !M_EndedStage())) {
        Retail_SkipCalc();
    } else {
        Retail_EndCalc();
    }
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

// Starts the interface's scripts once the load ran the calcs that it
// waits for, between two calcs, and holds the calcs until the load ends.
// A load that fails or stalls starts them without holding the calcs.
//
// The native port starts them as the load ends; the original's calcs step
// them in between as often as the machine's timing lets them.
static void __attribute__((thiscall)) M_StartScripts(void *const text)
{
    const volatile RETAIL_GAME_MANAGER *const manager = RETAIL_GAME_MANAGER_AT;
    const bool replay =
        (manager->state_flags & RETAIL_GAME_MANAGER_REPLAY) != 0;
    const int32_t calcs = replay ? RETAIL_LOAD_CALCS_REPLAY : RETAIL_LOAD_CALCS;
    const DWORD start = GetTickCount();
    bool ran = true;
    while (ran && manager->loading_frames < calcs) {
        ran = manager->loading_thread_state != 2
            && GetTickCount() - start < M_LOAD_CALCS_TIMEOUT;
        Sleep(0);
    }
    if (ran) {
        AcquireSRWLockExclusive(&m_CalcLock);
        m_ScriptsHeld = true;
    }
    ((M_START_SCRIPTS_FN)RETAIL_START_ASCII_SCRIPTS)(text);
}

// Holds the stage's loading thread at its end until a calc starts, for
// M_WaitForLoader.
static void __attribute__((thiscall)) M_FinishLoadingSprites(void *const app)
{
    ((M_FINISH_FN)RETAIL_FINISH_LOADING_SPRITES)(app);
    InterlockedExchange(&m_LoadEnding, 1);
    if (m_ScriptsHeld) {
        m_ScriptsHeld = false;
        ReleaseSRWLockExclusive(&m_CalcLock);
    }
    while (InterlockedCompareExchange(&m_LoadEnding, 1, 1) != 0) {
        Sleep(0);
    }
}

// Holds the title's loading thread before its fade in until a calc starts,
// for M_FinishTitleLoad.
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

// Keeps the MainMenu that the title's calc runs, for M_Idle.
static int __attribute__((fastcall)) M_MainMenuOnUpdate(void *const menu)
{
    m_Menu = menu;
    return ((M_CALLBACK_FN)RETAIL_MAIN_MENU_ON_UPDATE)(menu);
}
#pragma GCC diagnostic pop

static RESULT M_Hook(void *const context)
{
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
        RETAIL_START_ASCII_SCRIPTS_CALL, RETAIL_START_ASCII_SCRIPTS,
        (uintptr_t)M_StartScripts));
    MUST(Patch_Call(
        RETAIL_PRELOAD_TITLE_CALL, RETAIL_PRELOAD_SURFACE,
        (uintptr_t)M_PreloadTitle));
    MUST(Patch_Call(
        RETAIL_GET_PAD_BUTTONS_CALL, RETAIL_GET_PAD_BUTTONS,
        (uintptr_t)M_GetPadButtons));
    MUST(Patch_CallsIn(
        RETAIL_APP_ON_UPDATE, RETAIL_APP_ON_UPDATE_SIZE, RETAIL_READ_BUTTONS,
        (uintptr_t)M_ReadButtons, 2));
    return Patch_Call(
        RETAIL_ADD_FPS_CALL, RETAIL_ADD_STRING, (uintptr_t)M_AddFps);
}

// Holds th08.cfg: the shipped pad mapping, windowed, 32-bit color, no
// music or sound, no frame skip, full effects, shoot focusing, the
// default volumes and color-add emulation.
// The literal's terminating NUL is not part of the file.
static const char m_Config[] =
    // Pad buttons of shoot, bomb, focus, menu, up, down, left, right, skip.
    "\x00\x00\x01\x00\x02\x00\x04\x00\xff\xff"
    "\xff\xff\xff\xff\xff\xff\x03\x00\x00\x00"
    // Version 0x80001.
    "\x01\x00\x08\x00"
    // Pad thresholds x and y.
    "\x58\x02\x58\x02"
    // Lives, bombs, color, music, sound, difficulty, windowed, frame skip,
    // effects quality, the options cursor, shoot focusing and the music
    // and sound volumes.
    "\x02\x03\x00\x00\x00\x01\x01\x00\x02\x00\x01\x64\x50"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    // Flags.
    "\x01\x00\x00\x00";
static_assert(sizeof(m_Config) - 1 == 0x3c);

static const STAGED_FILE m_Files[] = {
    { "th08.cfg", (const uint8_t *)m_Config, sizeof(m_Config) - 1 },
};

static const RETAIL_PORT m_Port = {
    .port = {
        .game = &g_Th08Harness,
        .sample = Th08Retail_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .request_full_repaint = M_RequestFullRepaint,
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
