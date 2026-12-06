#include "core/args.h"
#include "core/audio.h"
#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/config.h"
#include "core/gfx.h"
#include "core/ini.h"
#include "core/io/locale.h"
#include "core/io/path.h"
#include "core/patch.h"
#include "core/text/font_registry.h"
#include "core/vfs.h"
#include "shell/data.h"
#include "shell/fatal.h"
#include "shell/folders.h"
#include "shell/game.h"
#include "shell/game/clock.h"
#include "shell/game/entry.h"
#include "shell/game/files.h"
#include "shell/game/fonts.h"
#include "shell/game/input.h"
#include "shell/game/screenshot.h"
#include "shell/game/settings.h"
#include "shell/game/window.h"
#include "shell/log_file.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
    #include <windows.h>
#endif
#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert((int)SHELL_CONTINUE == (int)SDL_APP_CONTINUE);
static_assert((int)SHELL_SUCCESS == (int)SDL_APP_SUCCESS);
static_assert((int)SHELL_FAILURE == (int)SDL_APP_FAILURE);

typedef struct {
    FOLDERS_INPUT folders;
    bool version;
} M_ARGS;

typedef struct SHELL_CONTEXT SHELL_CONTEXT;

struct SHELL_CONTEXT {
    const GAME_DESC *desc;
    bool game_init_called;
    bool screenshot_pending;
};

static SHELL_CONTEXT m_Context;

static const ARG_OPTION m_Options[] = {
    ARG_STRING_OF(
        M_ARGS, "--data", folders.data_dir, "<dir>",
        "read the original game's data from <dir>, or from a zip of it"),
    ARG_STRING_OF(
        M_ARGS, "--user-dir", folders.user_dir, "<dir>",
        "keep settings, scores and replays in <dir>"),
    ARG_FLAG_OF(M_ARGS, "--version", version, "print the version and quit"),
};

// Prepares stdout for printing. On Windows, a release build has no console
// of its own, so stdout goes to the console of the shell that started it,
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
    char *patches_dir = nullptr;
    Result_Ignore(Folders_GetPatchesDir(folders, &patches_dir));
    printf(
        "\n"
        "Mode:            %s\n"
        "Program folder:  %s\n"
        "Data folder:     %s\n"
        "User folder:     %s\n"
        "Patches folder:  %s\n",
        Folders_GetModeName(folders->mode),
        folders->program_dir != nullptr ? folders->program_dir : "unknown",
        folders->data_dir != nullptr ? folders->data_dir : "unknown",
        folders->user_dir != nullptr ? folders->user_dir : "none",
        patches_dir != nullptr ? patches_dir : "none");
    fflush(stdout);
    Mem_Free(patches_dir);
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
static RESULT M_Init(
    SHELL_CONTEXT *const ctx, const int argc, char *const argv[],
    bool *const done)
{
    Shell_StartClock();
    M_ARGS args = {
        .folders = {
            .exe_dir = Path_GetExeDir(),
            .appimage = getenv("APPIMAGE"),
            .appdir = getenv("APPDIR"),
            .program = argc > 0 ? argv[0] : nullptr,
        },
    };
    char *const program = Str_Format("o%s", ctx->desc->id);
    char *const summary = Str_Format(
        "Runs %s, version %s.", ctx->desc->title, ctx->desc->version);
    const ARG_SCHEMA schema = ARG_SCHEMA_OF(program, summary, m_Options);
    bool help;
    const RESULT result = Args_Parse(&schema, argc, argv, &args, &help);
    if (IS_OK(result) && help) {
        Result_Log(
            Shell_FindFolders(&args.folders, ctx->desc->id), LOG_LEVEL_ERROR);
        M_PrintHelp(&schema, Shell_GetFolders());
    }
    Mem_Free(summary);
    Mem_Free(program);
    MUST(result);
    *done = help || args.version;
    if (args.version && !help) {
        M_PrintVersion(ctx->desc);
    }
    if (*done) {
        return OK;
    }
    const RESULT found_folders =
        Shell_FindFolders(&args.folders, ctx->desc->id);
    const bool found = Result_Log(found_folders, LOG_LEVEL_ERROR);
    const FOLDERS *const folders = Shell_GetFolders();
    if (found) {
        const RESULT opened = LogFile_Open(folders->user_dir, ctx->desc->id);
        Result_Log(opened, LOG_LEVEL_WARNING);
    }
    FAIL_IF(
        folders->data_dir == nullptr, "Cannot find the executable's directory");
    LOG_INFO("%s %s", ctx->desc->id, ctx->desc->version);
    LOG_INFO("Folder mode: %s", Folders_GetModeName(folders->mode));
    MUST(Shell_OpenFiles(ctx->desc));
    MUST(Shell_OpenWindow(
        ctx->desc->title, ctx->desc->logical_width, ctx->desc->logical_height));

    const char *const user_dir = found ? folders->user_dir : nullptr;
    MUST(Shell_LoadSettings(ctx->desc, user_dir));
    MUST(Shell_ResetFonts(true));
    Shell_AddFontDir(Shell_GetFiles(), "opentouhou/fonts");
    Shell_OpenPatches(ctx->desc, Shell_GetConfig());
    if (Shell_GetSettings()->fullscreen) {
        Shell_SetFullscreen(true);
    }

    Shell_OpenInput(ctx->desc->input_schema, Shell_GetConfig());
    MUST(Shell_RecordLoadedSettings());

    Result_Log(Audio_Init(), LOG_LEVEL_WARNING);

    ctx->game_init_called = true;
    MUST(ctx->desc->init(), "%s failed to start", ctx->desc->id);
    return OK;
}

static void M_ApplyRequests(SHELL_CONTEXT *const ctx)
{
    Shell_ApplyInputRequests();
    Shell_ApplyFullscreenRequest();
    Shell_ApplySaveRequest();
}

SHELL_STATUS Shell_Init(const GAME_DESC *const desc, int argc, char *argv[])
{
    m_Context.desc = desc;
    Fatal_Install(desc->id);
    bool done = false;
    const RESULT result = M_Init(&m_Context, argc, argv, &done);
    if (IS_OK(result)) {
        return done ? SHELL_SUCCESS : SHELL_CONTINUE;
    }
    char text[4096];
    const char *const missing = Shell_GetMissingDataFile();
    const FOLDERS *const folders = Shell_GetFolders();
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
    return SHELL_FAILURE;
}

#ifdef __EMSCRIPTEN__
// Quits the game as closing its window does; the web page's Exit button
// calls it.
EMSCRIPTEN_KEEPALIVE void Shell_RequestQuit(void)
{
    SDL_Event event = { .type = SDL_EVENT_QUIT };
    SDL_PushEvent(&event);
}
#endif

SHELL_STATUS Shell_Event(const SDL_Event *const event)
{
    if (event->type == SDL_EVENT_QUIT) {
        return SHELL_SUCCESS;
    }
    Shell_HandleWindowEvent(event);
    return SHELL_CONTINUE;
}

SHELL_STATUS Shell_Iterate(void)
{
    SHELL_CONTEXT *const ctx = &m_Context;

    const int ticks = Shell_AdvanceClock();
    const SHELL_HOTKEYS hotkeys = Shell_SampleInput();
    if (hotkeys.fullscreen) {
        Shell_SetFullscreen(!Shell_IsFullscreen());
    }
    if (hotkeys.screenshot) {
        ctx->screenshot_pending = true;
    }
    for (int i = 0; i < ticks; i++) {
        Gfx_BeginTick((GFX_COLOR) { 0, 0, 0, 255 });
        const bool running = ctx->desc->tick(Shell_GetTickInput());
        Gfx_EndTick();
        Shell_ClearTickRate();
        M_ApplyRequests(ctx);
        if (!running) {
            return SHELL_SUCCESS;
        }
    }

    const RESULT presented =
        Shell_DrawFrame(Shell_GetSettings(), Shell_GetTickProgress());
    if (!Result_Log(presented, LOG_LEVEL_ERROR)) {
        return SHELL_FAILURE;
    }
    if (ctx->screenshot_pending) {
        const RESULT saved = Shell_SaveScreenshot(
            Shell_GetFolders()->user_dir, ctx->desc->id, Shell_GetSettings());
        Result_Log(saved, LOG_LEVEL_WARNING);
        ctx->screenshot_pending = false;
    }
    Shell_SwapWindow();

#ifndef __EMSCRIPTEN__
    // The browser calls SDL_AppIterate once per animation frame itself.
    if (!Shell_HasVsync()) {
        SDL_DelayNS(Shell_GetNsUntilNextTick());
    }
#endif
    return SHELL_CONTINUE;
}

void Shell_Quit(void)
{
    SHELL_CONTEXT *const ctx = &m_Context;
    if (ctx->game_init_called) {
        ctx->desc->shutdown();
    }
    Shell_CloseFiles();
    FontRegistry_Reset(false);
    Audio_Shutdown();
    Shell_CloseSettings();
    Shell_CloseInput();
    Shell_CloseWindow();
    LogFile_Close();
#ifdef __EMSCRIPTEN__
    // Lets the web page take over once the game is over.
    emscripten_run_script("globalThis.opentouhouQuit?.()");
#endif
}
