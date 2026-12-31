#ifndef _WIN32
    // Declares setenv and tzset under -std=c23.
    #define _POSIX_C_SOURCE 200809L
#endif

#include "replay/harness/native.h"

#include "replay/harness/draw_dump.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/gfx/backend.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/host/sdl.h"
#include "core/host/sdl/data.h"
#include "core/host/sdl/files.h"
#include "core/host/sdl/fonts.h"
#include "core/ini.h"
#include "core/mods.h"
#include "core/text/font_registry.h"
#include "core/vfs.h"

#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define M_ARENA_SIZE (1024 * 1024)

typedef struct {
    uint32_t mask;
    size_t offset;
} M_BUTTON;

// Holds a native run; the host entries below read it.
typedef struct {
    const NATIVE_PORT *port;
    RUN run;
    ARENA arena;
    SDL_Window *window;
    SDL_GLContext gl;
    bool game_started;
    DRIVER *driver;
    M_BUTTON *buttons;
    size_t button_count;
    void *input;
    size_t input_size;
    uint32_t frame;
    // Tells whether the tick under way draws.
    bool drawing;
    // Holds the rate that the game was last shown, and whether the host
    // reports a rate to the game's next tick.
    FPS shown;
    bool rate_pending;
    // Holds the pad buttons of the last frame, and the press that the host
    // reports to the frame's first tick.
    uint32_t pad_held;
    bool pad_pending;
    INPUT_BINDING pad_press;
    // Holds the key of the last frame, and whether the host reports it as
    // a press to the frame's first tick.
    uint16_t key_held;
    bool key_pending;
    // Holds the last screen read back, whose pixels each shot reuses.
    IMAGE screen;
} M_NATIVE;

static M_NATIVE *m_Native;

// The null host with the clocks and the pad and key presses below.
static HOST m_Host;

static bool M_GetTickRate(float *const out)
{
    if (m_Native->rate_pending) {
        *out = m_Native->shown.rate;
    }
    return m_Native->rate_pending;
}

static bool M_GetPadPress(INPUT_BINDING *const out)
{
    if (m_Native->pad_pending) {
        *out = m_Native->pad_press;
    }
    return m_Native->pad_pending;
}

// Reports the lowest pad button that goes down in this frame as a press of
// the joystick's button, as the SDL host reports one.
static void M_UpdatePad(M_NATIVE *const native)
{
    const uint32_t held = Driver_PadButtons(native->driver, 0);
    const uint32_t pressed = held & ~native->pad_held;
    native->pad_held = held;
    native->pad_pending = pressed != 0;
    if (native->pad_pending) {
        int button = 0;
        while ((pressed & (1u << button)) == 0) {
            button++;
        }
        native->pad_press = (INPUT_BINDING) {
            .device = INPUT_DEVICE_JOYSTICK,
            .count = 1,
            .codes = { Input_JoyButton(button) },
        };
    }
}

// Reports the recorded pad buttons of the frame as player 1's joystick
// buttons. A case records the joystick pad, so a gamepad button always
// reads false.
static bool M_IsPadButtonHeld(const int32_t player, const INPUT_BINDING button)
{
    const uint16_t code = button.codes[0];
    return player == 0 && button.device == INPUT_DEVICE_JOYSTICK
        && button.count == 1 && (code & JOY_TAG_MASK) == JOY_TAG_BUTTON
        && code < 32 && (m_Native->pad_held >> code & 1u) != 0;
}

static bool M_GetKeyPress(INPUT_BINDING *const out)
{
    if (m_Native->key_pending) {
        *out = (INPUT_BINDING) {
            .device = INPUT_DEVICE_KEYBOARD,
            .count = 1,
            .codes = { m_Native->key_held },
        };
    }
    return m_Native->key_pending;
}

// Reports the frame's key as a press when it goes down in this frame, as
// the SDL host reports one.
static void M_UpdateKey(M_NATIVE *const native)
{
    const uint16_t key = Driver_Key(native->driver);
    native->key_pending = key != 0 && key != native->key_held;
    native->key_held = key;
}

static uint64_t M_GetWallClock(void)
{
    const double frame_rate = m_Native->port->port.game->frame_rate;
    return (uint64_t)ceil((double)m_Native->frame * 1000.0 / frame_rate);
}

static int64_t M_GetDate(void)
{
    const double frame_rate = m_Native->port->port.game->frame_rate;
    return Game_GetDate(frame_rate, m_Native->frame)
        / GAME_DATE_UNITS_PER_SECOND;
}

// Makes localtime give UTC, as the retail backend's time zone, so that a
// date breaks down the same on every machine.
static void M_UseUtc(void)
{
#ifdef _WIN32
    _putenv("TZ=UTC0");
    _tzset();
#else
    setenv("TZ", "UTC0", 1);
    tzset();
#endif
}

static RESULT M_MapButtons(M_NATIVE *const native)
{
    const HARNESS_GAME *const game = native->port->port.game;
    const INPUT_SCHEMA *const schema = native->port->game->input_schema;
    native->buttons =
        Arena_AllocArrZ(&native->arena, game->binding_count, sizeof(M_BUTTON));
    native->button_count = game->binding_count;
    for (size_t i = 0; i < game->binding_count; i++) {
        const BINDING *const binding = &game->bindings[i];
        size_t found = schema->count;
        for (size_t j = 0; j < schema->count; j++) {
            if (schema->actions[j].type == INPUT_ACTION_BUTTON
                && strcmp(schema->actions[j].name, Game_GetAction(binding))
                    == 0) {
                found = j;
                break;
            }
        }
        FAIL_IF(
            found == schema->count, "%s has no button %s", game->id,
            Game_GetAction(binding));
        FAIL_IF(
            binding->player >= (uint32_t)schema->players, "%s has no player %u",
            game->id, binding->player);
        const size_t player_offset = schema->size * binding->player;
        native->buttons[i] = (M_BUTTON) {
            .mask = binding->mask,
            .offset = schema->actions[found].offset + player_offset,
        };
    }
    native->input_size = schema->size * (size_t)schema->players;
    native->input = Arena_AllocZ(&native->arena, native->input_size);
    NullHost_SetInputSchema(schema);
    return OK;
}

static void M_SetInput(M_NATIVE *const native, const uint32_t buttons)
{
    memset(native->input, 0, native->input_size);
    for (size_t i = 0; i < native->button_count; i++) {
        bool *const held =
            (bool *)((char *)native->input + native->buttons[i].offset);
        *held = (buttons & native->buttons[i].mask) != 0;
    }
}

// Measures one rate per half second of frames, which on the frame clock is
// the frame rate itself, and passes it through Driver_Fps.
static void M_UpdateRate(M_NATIVE *const native)
{
    const HARNESS_GAME *const game = native->port->port.game;
    const uint32_t period =
        game->frame_rate >= 2 ? (uint32_t)(game->frame_rate / 2) : 1;
    const bool measured = native->frame >= period;
    FPS fps = { .available = measured, .rate = (float)game->frame_rate };
    if (game->shows_fps) {
        fps = Driver_Fps(native->driver, fps);
    }
    native->rate_pending = fps.available
        && (native->frame % period == 0 || !native->shown.available
            || fps.rate != native->shown.rate);
    native->shown = fps;
}

static RESULT M_OpenVideo(M_NATIVE *const native)
{
#ifndef _WIN32
    // Prefers the offscreen driver on Linux/macOS, which needs no desktop,
    // and falls back to the platform's driver with a hidden window. Windows
    // uses WGL via the platform driver (offscreen requires EGL).
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        FAIL_IF(
            !SDL_Init(SDL_INIT_VIDEO), "Cannot initialize SDL: %s",
            SDL_GetError());
    }
#else
    FAIL_IF(
        !SDL_Init(SDL_INIT_VIDEO), "Cannot initialize SDL: %s", SDL_GetError());
#endif
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    const GAME_DESC *const desc = native->port->game;
    native->window = SDL_CreateWindow(
        desc->title, desc->logical_width, desc->logical_height,
        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    FAIL_IF(
        native->window == nullptr, "Cannot create the window: %s",
        SDL_GetError());
    native->gl = SDL_GL_CreateContext(native->window);
    FAIL_IF(
        native->gl == nullptr, "Cannot create an OpenGL 3.3 context: %s",
        SDL_GetError());
    return Gfx_Init(native->window, desc->logical_width, desc->logical_height);
}

// Mounts the run's mods above the game's data, where the SDL host mounts
// the chosen patches.
static RESULT M_MountMods(M_NATIVE *const native)
{
    const char *const mods = Driver_Mods(native->driver);
    if (mods[0] == '\0') {
        return OK;
    }
    VFS_SOURCE *source = nullptr;
    MUST(Mods_OpenStack(
        native->port->game->id, native->run.patches_dir, mods, Host_GetFiles(),
        &source));
    Vfs_MountSource(Host_GetFiles(), "", source, SDLHOST_MODS_PRIORITY);
    return OK;
}

static RESULT M_Start(M_NATIVE *const native)
{
    const NATIVE_PORT *const port = native->port;
    const RUN *const run = &native->run;
    FAIL_IF(run->live, "a native run cannot be live");
    MUST(M_MapButtons(native));
    MUST(Driver_Open(&port->port, run, "native", &native->driver));
    m_Host = g_NullHost;
    m_Host.get_tick_rate = M_GetTickRate;
    m_Host.get_wall_clock = M_GetWallClock;
    m_Host.get_date = M_GetDate;
    m_Host.get_pad_press = M_GetPadPress;
    m_Host.is_pad_button_held = M_IsPadButtonHeld;
    m_Host.get_key_press = M_GetKeyPress;
    Host_Use(&m_Host);
    M_UseUtc();
    MUST(NullHost_OpenFiles(nullptr, nullptr));
    MUST(SdlHost_MountData(
        Host_GetFiles(), run->game_dir,
        port->game->data_file_count > 0 ? port->game->data_files[0] : nullptr));
    for (size_t i = 0; i < port->private_count; i++) {
        Vfs_Hide(
            Host_GetFiles(), port->private_paths[i], SDLHOST_DATA_PRIORITY);
    }
    MUST(SdlHost_MountBuiltinFiles(Host_GetFiles()));
    MUST(M_MountMods(native));
    MUST(SdlHost_ResetFonts(run->system_fonts));
    // Registers the patches' font files, as the SDL host does.
    SdlHost_AddFontDir(Host_GetFiles(), "opentouhou/fonts");
    Driver_MountStaged(native->driver, Host_GetFiles());
    Driver_MountStaged(native->driver, Host_GetUserFiles());
    MUST(Driver_MountWork(native->driver, Host_GetUserFiles()));
    if (!run->headless) {
        MUST(M_OpenVideo(native));
    }
    if (port->game->load_settings != nullptr) {
        // Loads from an empty INI, which puts every default in place.
        INI *defaults;
        MUST(Ini_Parse("", 0, &g_HeapAllocator, &defaults));
        port->game->load_settings(defaults);
        Ini_Free(defaults);
    }
    if (port->configure != nullptr) {
        port->configure(port->port.context);
    }
    native->game_started = true;
    MUST(port->game->init(), "%s failed to start", port->game->id);
    if (port->port.seed != nullptr) {
        port->port.seed(port->port.context);
    }
    return OK;
}

// Writes each quad of the tick drawn last to path.
static RESULT M_DumpDraws(const char *const path)
{
    FILE *const file = fopen(path, "w");
    FAIL_IF(file == nullptr, "Cannot write %s", path);
    for (int32_t i = 0; i < Gfx_GetQuadCount(); i++) {
        const GFX_QUAD_DRAW draw = Gfx_GetQuadDraw(i);
        DrawDump_Draw(
            file, i, draw.view.pretransformed,
            draw.has_world ? &draw.world.m[0][0] : nullptr,
            &draw.view.view.m[0][0], &draw.view.projection.m[0][0]);
        for (int32_t k = 0; k < 4; k++) {
            const GFX_VERTEX *const vertex = &draw.vertices[k];
            const GFX_COLOR c = vertex->color;
            const uint32_t color = (uint32_t)c.alpha << 24
                | (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue;
            DrawDump_Vertex(
                file, vertex->position.x, vertex->position.y,
                vertex->position.z, vertex->uv.x, vertex->uv.y, color);
        }
    }
    FAIL_IF(fclose(file) != 0, "Cannot write %s", path);
    return OK;
}

static RESULT M_Frame(M_NATIVE *const native)
{
    MUST(Driver_StartFrame(native->driver), "frame %u", native->frame);
    M_SetInput(native, Driver_Buttons(native->driver, 0));
    if (native->port->prepare_input != nullptr) {
        native->port->prepare_input(
            native->port->port.context, native->driver, native->input);
    }
    M_UpdateRate(native);
    M_UpdatePad(native);
    M_UpdateKey(native);
    native->port->hook(native->port->port.context, native->driver);
    native->drawing = Driver_WantsDraw(native->driver);
    if (native->drawing) {
        Gfx_BeginTick((GFX_COLOR) { 0, 0, 0, 255 });
    }
    const bool running = native->port->game->tick(native->input);
    NullHost_EndTick();
    native->pad_pending = false;
    native->key_pending = false;
    if (native->drawing) {
        Gfx_EndTick();
    }
    FAIL_IF(!running, "the game quit at frame %u", native->frame);
    while (native->port->in_frame_loop != nullptr
           && native->port->in_frame_loop(native->port->port.context)) {
        M_SetInput(native, 0);
        if (native->drawing) {
            Gfx_BeginTick((GFX_COLOR) { 0, 0, 0, 255 });
        }
        const bool looping = native->port->game->tick(native->input);
        if (native->drawing) {
            Gfx_EndTick();
        }
        FAIL_IF(!looping, "the game quit at frame %u", native->frame);
    }
    const char *const dump = Driver_DrawDumpPath(native->driver);
    if (dump != nullptr && native->drawing) {
        MUST(M_DumpDraws(dump));
    }
    const bool shot = Driver_WantsShot(native->driver);
    if (shot) {
        MUST(Gfx_ReadScreenInto(&g_HeapAllocator, &native->screen));
    }
    const RESULT result =
        Driver_EndFrame(native->driver, shot ? &native->screen : nullptr);
    native->frame++;
    return result;
}

void Native_DrawFrame(void)
{
    M_NATIVE *const native = m_Native;
    if (native == nullptr || native->drawing || native->run.headless) {
        return;
    }
    native->drawing = true;
    Gfx_BeginTick((GFX_COLOR) { 0, 0, 0, 255 });
}

static void M_Stop(M_NATIVE *const native)
{
    if (native->game_started) {
        native->port->game->shutdown();
    }
    NullHost_CloseFiles();
    NullHost_SetInputSchema(nullptr);
    FontRegistry_Reset(false);
    Gfx_Shutdown();
    if (native->gl != nullptr) {
        SDL_GL_DestroyContext(native->gl);
    }
    if (native->window != nullptr) {
        SDL_DestroyWindow(native->window);
    }
    SDL_Quit();
}

int Native_Main(
    const NATIVE_PORT *const port, const int argc, char **const argv)
{
    M_NATIVE native = { .port = port };
    Arena_Create(&native.arena, "native run", M_ARENA_SIZE);
    m_Native = &native;
    SDL_SetMainReady();
    bool help = false;
    char program[32];
    snprintf(program, sizeof(program), "%snative", port->port.game->id);
    RESULT result =
        Run_Parse(program, argc, argv, &native.arena, &native.run, &help);
    if (IS_OK(result) && !help) {
        result = M_Start(&native);
    }
    while (IS_OK(result) && !help && !Driver_Done(native.driver)) {
        result = M_Frame(&native);
    }
    if (native.driver != nullptr && Gfx_IsStarted()) {
        Driver_SetPairStats(native.driver, Gfx_GetPairStats());
    }
    M_Stop(&native);
    bool differs = false;
    if (native.driver != nullptr) {
        const RESULT closed =
            Driver_Close(native.driver, IS_OK(result) && !help, &differs);
        if (IS_OK(result)) {
            result = closed;
        } else {
            Result_Ignore(closed);
        }
    }
    Image_Free(&native.screen);
    m_Native = nullptr;
    Arena_Free(&native.arena);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        return 2;
    }
    return differs ? 1 : 0;
}
