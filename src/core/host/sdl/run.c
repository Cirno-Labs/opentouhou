#include "core/host/sdl/run.h"

#include "core/args.h"
#include "core/audio.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/gfx.h"
#include "core/host/sdl/clock.h"
#include "core/host/sdl/data.h"
#include "core/host/sdl/files.h"
#include "core/host/sdl/fonts.h"
#include "core/host/sdl/input.h"
#include "core/host/sdl/screenshot.h"
#include "core/host/sdl/settings.h"
#include "core/host/sdl/window.h"
#include "core/io/path.h"
#include "core/mods.h"
#include "core/os/fatal.h"
#include "core/os/folders.h"
#include "core/os/log_file.h"
#include "core/text/font_registry.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
    #include <windows.h>
#endif
#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
#endif

#include <stdio.h>
#include <stdlib.h>

static_assert((int)SDL_HOST_CONTINUE == (int)SDL_APP_CONTINUE);
static_assert((int)SDL_HOST_SUCCESS == (int)SDL_APP_SUCCESS);
static_assert((int)SDL_HOST_FAILURE == (int)SDL_APP_FAILURE);

typedef struct {
    FOLDERS_INPUT folders;
    int32_t tick_rate;
    bool version;
} M_ARGS;

static const GAME_DESC *m_Desc;
static bool m_GameInitCalled;
static bool m_ScreenshotPending;

static const ARG_OPTION m_Options[] = {
    ARG_STRING_OF(
        M_ARGS, "--data", folders.data_dir, "<dir>",
        "read the original game's data from <dir>, or from a zip of it"),
    ARG_STRING_OF(
        M_ARGS, "--user-dir", folders.user_dir, "<dir>",
        "keep settings, scores and replays in <dir>"),
    ARG_INT_OF(
        M_ARGS, "--tick-rate", tick_rate, "<n>",
        "run <n> game ticks per second, 1 to 60; below 60 the game plays "
        "slowly while the screen keeps its own rate",
        ARG_FALLBACK_INT(HOST_TICK_RATE)),
    ARG_FLAG_OF(
        M_ARGS, "--version", version, "print the version and quit",
        ARG_STANDALONE),
};

// Prepares stdout for printing. On Windows, a release build has no console
// of its own, so stdout goes to the console of the host that started it,
// unless stdout already goes to a pipe or a file.
static void M_OpenStdout(void)
{
#ifdef _WIN32
    const HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    const bool redirected = handle != nullptr && handle != INVALID_HANDLE_VALUE
        && GetFileType(handle) != FILE_TYPE_UNKNOWN;
    if (!redirected && AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
    }
#endif
}

// Prints the help, the mode and the folders to stdout.
static void M_PrintHelp(
    const ARG_SCHEMA *const schema, const FOLDERS *const folders)
{
    M_OpenStdout();
    Args_PrintHelp(schema, stdout);
    char *mods_dir = nullptr;
    Result_Ignore(Mods_GetDir(folders, &mods_dir));
    printf(
        "\n"
        "Mode:            %s\n"
        "Program folder:  %s\n"
        "Data folder:     %s\n"
        "User folder:     %s\n"
        "Mods folder:     %s\n",
        Folders_GetModeName(folders->mode),
        folders->program_dir != nullptr ? folders->program_dir : "unknown",
        folders->data_dir != nullptr ? folders->data_dir : "unknown",
        folders->user_dir != nullptr ? folders->user_dir : "none",
        mods_dir != nullptr ? mods_dir : "none");
    fflush(stdout);
    Mem_Free(mods_dir);
}

// Prints "<game id> <version>" to stdout.
static void M_PrintVersion(const GAME_DESC *const desc)
{
    M_OpenStdout();
    printf("%s %s\n", desc->id, desc->version);
    fflush(stdout);
}

// Starts the program. Sets *done when the command line asks only for the
// usage or the version, which are then printed.
static RESULT M_Init(const int argc, char *const argv[], bool *const done)
{
    SdlHost_StartClock();
    M_ARGS args = {
        .folders = {
            .exe_dir = Path_GetExeDir(),
            .appimage = getenv("APPIMAGE"),
            .appdir = getenv("APPDIR"),
            .program = argc > 0 ? argv[0] : nullptr,
        },
    };
    char *const program = Str_Format("o%s", m_Desc->id);
    char *const summary =
        Str_Format("Runs %s, version %s.", m_Desc->title, m_Desc->version);
    const ARG_SCHEMA schema = ARG_SCHEMA_OF(
        program, summary, m_Options, .tables = m_Desc->options,
        .table_count = m_Desc->options != nullptr ? 1 : 0);
    bool help;
    const RESULT result = Args_Parse(&schema, argc, argv, &args, &help);
    if (IS_OK(result) && help) {
        Result_Log(
            SdlHost_FindFolders(&args.folders, m_Desc->id), LOG_LEVEL_ERROR);
        M_PrintHelp(&schema, SdlHost_GetFolders());
    }
    Mem_Free(summary);
    Mem_Free(program);
    MUST(result);
    *done = help || args.version;
    if (args.version && !help) {
        M_PrintVersion(m_Desc);
    }
    if (*done) {
        return OK;
    }
    FAIL_IF(
        args.tick_rate < 1 || args.tick_rate > HOST_TICK_RATE,
        "--tick-rate must be 1 to %d", HOST_TICK_RATE);
    if (args.tick_rate != HOST_TICK_RATE) {
        SdlHost_SetTickRate(args.tick_rate);
    }
    const RESULT found_folders = SdlHost_FindFolders(&args.folders, m_Desc->id);
    const bool found = Result_Log(found_folders, LOG_LEVEL_ERROR);
    const FOLDERS *const folders = SdlHost_GetFolders();
    if (found) {
        const RESULT opened = LogFile_Open(folders->user_dir, m_Desc->id);
        Result_Log(opened, LOG_LEVEL_WARNING);
    }
    FAIL_IF(
        folders->data_dir == nullptr, "Cannot find the executable's directory");
    LOG_INFO("%s %s", m_Desc->id, m_Desc->version);
    LOG_INFO("Folder mode: %s", Folders_GetModeName(folders->mode));
    MUST(SdlHost_OpenFiles(m_Desc));
    MUST(SdlHost_OpenWindow(
        m_Desc->title, m_Desc->logical_width, m_Desc->logical_height));

    const char *const user_dir = found ? folders->user_dir : nullptr;
    MUST(SdlHost_LoadSettings(m_Desc, user_dir));
    MUST(SdlHost_ResetFonts(true));
    SdlHost_MountMods(m_Desc, SdlHost_GetConfig());
    SdlHost_AddFontDir(SdlHost_GetFiles(), "opentouhou/fonts");
    if (SdlHost_GetSettings()->fullscreen) {
        SdlHost_SetFullscreen(true);
    }

    SdlHost_OpenInput(m_Desc->input_schema, SdlHost_GetConfig());
    MUST(SdlHost_RecordLoadedSettings());

    Result_Log(Audio_Init(), LOG_LEVEL_WARNING);

    m_GameInitCalled = true;
    MUST(m_Desc->init(), "%s failed to start", m_Desc->id);
    return OK;
}

static void M_ApplyRequests(void)
{
    SdlHost_ApplyInputRequests();
    SdlHost_ApplyFullscreenRequest();
    SdlHost_ApplySaveRequest();
}

SDL_HOST_STATUS SdlHost_Init(
    const GAME_DESC *const desc, int argc, char *argv[])
{
    m_Desc = desc;
    Fatal_Install(desc->id);
    bool done = false;
    const RESULT result = M_Init(argc, argv, &done);
    if (IS_OK(result)) {
        return done ? SDL_HOST_SUCCESS : SDL_HOST_CONTINUE;
    }
    char text[4096];
    const char *const missing = SdlHost_GetMissingDataFile();
    const FOLDERS *const folders = SdlHost_GetFolders();
    if (missing != nullptr) {
        Fatal_FormatMissingData(
            text, sizeof(text), missing, folders->data_dir,
            folders->program_name, LogFile_GetPath());
    } else {
        Fatal_FormatStartupError(
            text, sizeof(text), result.message, LogFile_GetPath());
    }
    Result_Log(result, LOG_LEVEL_ERROR);
    Fatal_ShowStartupError(text);
    return SDL_HOST_FAILURE;
}

#ifdef __EMSCRIPTEN__
// Quits the game as closing its window does; the web page's Exit button
// calls it.
EMSCRIPTEN_KEEPALIVE void SdlHost_RequestQuit(void)
{
    SDL_Event event = { .type = SDL_EVENT_QUIT };
    SDL_PushEvent(&event);
}
#endif

SDL_HOST_STATUS SdlHost_Event(const SDL_Event *const event)
{
    if (event->type == SDL_EVENT_QUIT) {
        return SDL_HOST_SUCCESS;
    }
    SdlHost_HandleWindowEvent(event);
    return SDL_HOST_CONTINUE;
}

SDL_HOST_STATUS SdlHost_Iterate(void)
{
    const int ticks = SdlHost_AdvanceClock();
    const SDL_HOST_HOTKEYS hotkeys = SdlHost_SampleInput();
    if (hotkeys.fullscreen) {
        SdlHost_SetFullscreen(!SdlHost_IsFullscreen());
    }
    if (hotkeys.screenshot) {
        m_ScreenshotPending = true;
    }
    if (hotkeys.scaling) {
        SdlHost_CycleScaling();
    }
    if (hotkeys.interpolation) {
        SdlHost_ToggleInterpolation();
    }
    for (int i = 0; i < ticks; i++) {
        Gfx_BeginTick((GFX_COLOR) { 0, 0, 0, 255 });
        const bool running = m_Desc->tick(SdlHost_GetTickInput());
        Gfx_EndTick();
        SdlHost_ClearTickRate();
        M_ApplyRequests();
        if (!running) {
            return SDL_HOST_SUCCESS;
        }
    }

    const RESULT presented =
        SdlHost_DrawFrame(SdlHost_GetSettings(), SdlHost_GetTickProgress());
    if (!Result_Log(presented, LOG_LEVEL_ERROR)) {
        return SDL_HOST_FAILURE;
    }
    if (m_ScreenshotPending) {
        const RESULT saved = SdlHost_SaveScreenshot(
            SdlHost_GetFolders()->user_dir, m_Desc->id, SdlHost_GetSettings());
        Result_Log(saved, LOG_LEVEL_WARNING);
        m_ScreenshotPending = false;
    }
    SdlHost_SwapWindow();

#ifndef __EMSCRIPTEN__
    // The browser calls SDL_AppIterate once per animation frame itself.
    if (!SdlHost_HasVsync()) {
        SDL_DelayNS(SdlHost_GetNsUntilNextTick());
    }
#endif
    return SDL_HOST_CONTINUE;
}

void SdlHost_Quit(void)
{
    if (m_GameInitCalled) {
        m_Desc->shutdown();
    }
    SdlHost_CloseFiles();
    FontRegistry_Reset(false);
    Audio_Shutdown();
    SdlHost_FreeSettings();
    SdlHost_CloseInput();
    SdlHost_CloseWindow();
    LogFile_Close();
#ifdef __EMSCRIPTEN__
    // Lets the web page take over once the game is over.
    emscripten_run_script("globalThis.opentouhouQuit?.()");
#endif
}

const HOST g_SdlHost = {
    .get_files = SdlHost_GetFiles,
    .get_user_files = SdlHost_GetUserFiles,
    .get_wall_clock = SdlHost_GetWallClock,
    .get_date = SdlHost_GetDate,
    .get_tick_rate = SdlHost_GetTickRate,
    .get_device_input = SdlHost_GetDeviceInput,
    .get_bindings = SdlHost_GetBindings,
    .get_key_press = SdlHost_GetKeyPress,
    .get_pad_press = SdlHost_GetPadPress,
    .is_fullscreen = SdlHost_IsFullscreen,
    .request_bind = SdlHost_RequestBind,
    .request_unbind = SdlHost_RequestUnbind,
    .request_reset_pad_bindings = SdlHost_RequestResetPadBindings,
    .request_fullscreen = SdlHost_RequestFullscreen,
    .request_save_settings = SdlHost_RequestSaveSettings,
};
