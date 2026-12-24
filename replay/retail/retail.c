#include "replay/retail/retail.h"

#include "replay/retail/direct3d8.h"
#include "replay/retail/direct3d9.h"
#include "replay/retail/iat.h"
#include "replay/retail/overlay.h"

#include "core/base/log.h"
#include "core/io/path.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

#define M_ARENA_SIZE (1024 * 1024)

// GAMEretail.dll lays work/ over game_dir, serves the staged files and
// the port's from memory above game_dir, puts the clock imports on the
// frame clock and hooks Direct3D 8 or 9: each Present after the first
// calc that no calc encloses and no skipped calc just precedes ends a
// frame, with the screenshot read back from the device's back buffer, and
// the devices drop the draws of each frame that Driver_WantsDraw rejects.
// A live capture also waits for real time at each frame. The process
// exits with the driver's status once Driver_Done.

// Holds the run; the hooked program calls in without context.
static struct {
    const RETAIL_PORT *port;
    ARENA arena;
    RUN run;
    DRIVER *driver;
    bool in_calc;
    // Tells whether the first calc started; the presentations before it
    // are the program's start-up and end no frame.
    bool started;
    // Tells whether the last calc was skipped: the next Present ends no
    // frame.
    bool skipped;
    // Takes the draws of the frame that the run dumps.
    FILE *dump;
} m_Retail;

// Reads the backend program's command line, which it writes to standard
// input as NUL-terminated arguments and then closes, into argv.
static RESULT M_ReadArgs(
    ARENA *const arena, int *const argc, char ***const argv)
{
    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    ARRAY(char) text;
    Array_Create(&text, Arena_Allocator(arena));
    char buffer[4096];
    DWORD read;
    while (ReadFile(in, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
        Array_AppendSlice(&text, buffer, (int32_t)read);
    }
    FAIL_IF(
        text.count == 0 || text.items[text.count - 1] != '\0',
        "standard input holds no command line");
    int count = 0;
    for (int32_t i = 0; i < text.count; i++) {
        count += text.items[i] == '\0';
    }
    char **const args =
        Arena_AllocArrZ(arena, (size_t)count + 1, sizeof(char *));
    char *arg = text.items;
    for (int i = 0; i < count; i++) {
        args[i] = arg;
        arg += strlen(arg) + 1;
    }
    *argc = count;
    *argv = args;
    return OK;
}

static RESULT M_FullPathW(const char *const path, wchar_t out[MAX_PATH])
{
    wchar_t wide[MAX_PATH];
    FAIL_IF(
        MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, MAX_PATH) == 0,
        "bad path %s", path);
    const DWORD length = GetFullPathNameW(wide, MAX_PATH, out, nullptr);
    FAIL_IF(length == 0 || length >= MAX_PATH, "bad path %s", path);
    return OK;
}

static void M_Exit(const int status)
{
    fflush(stdout);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), (UINT)status);
}

static void M_Check(const RESULT result)
{
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        M_Exit(2);
    }
}

// Closes the driver, which writes a capture's case only after a completed
// run and a replay's rows either way, and returns the run's exit status.
static int M_Close(const bool completed)
{
    DRIVER *const driver = m_Retail.driver;
    m_Retail.driver = nullptr;
    bool differs = false;
    if (!Result_Log(
            Driver_Close(driver, completed, &differs), LOG_LEVEL_ERROR)) {
        return 2;
    }
    if (!completed) {
        return 2;
    }
    return differs ? 1 : 0;
}

// Ends the dump of the draws so far, and starts one for the current frame
// when the run dumps it.
static void M_RestartDump(void)
{
    Direct3d8_DumpDraws(nullptr);
    Direct3d9_DumpDraws(nullptr);
    if (m_Retail.dump != nullptr) {
        const bool closed = fclose(m_Retail.dump) == 0;
        m_Retail.dump = nullptr;
        M_Check(closed ? OK : FAIL("Cannot write the draws"));
    }
    DRIVER *const driver = m_Retail.driver;
    const char *const path =
        driver != nullptr ? Driver_DrawDumpPath(driver) : nullptr;
    if (path == nullptr) {
        return;
    }
    m_Retail.dump = fopen(path, "w");
    M_Check(m_Retail.dump != nullptr ? OK : FAIL("Cannot write %s", path));
    Direct3d8_DumpDraws(m_Retail.dump);
    Direct3d9_DumpDraws(m_Retail.dump);
}

// Draws or drops the draws of the devices of either Direct3D.
static void M_SetDrawing(const bool draw)
{
    Direct3d8_SetDrawing(draw);
    Direct3d9_SetDrawing(draw);
}

// Ends a frame at a Present of device, whose back buffer read takes the
// screenshot.
static void M_Present(
    RESULT (*const read)(void *device, IMAGE *out), void *const device)
{
    DRIVER *const driver = m_Retail.driver;
    if (m_Retail.in_calc || driver == nullptr) {
        return;
    }
    if (!m_Retail.started) {
        M_RestartDump();
        return;
    }
    if (m_Retail.skipped) {
        m_Retail.skipped = false;
        M_RestartDump();
        return;
    }
    IMAGE screen = {};
    bool owned = false;
    const bool shot = Driver_WantsShot(driver);
    if (shot) {
        M_Check(Driver_ReserveScreen(driver, &screen));
        owned = screen.pixels == nullptr;
        M_Check(read(device, &screen));
    }
    const RESULT result = Driver_EndFrame(driver, shot ? &screen : nullptr);
    if (owned) {
        Image_Free(&screen);
    }
    M_Check(result);
    M_RestartDump();
    Clock_Advance();
    if (Driver_Done(driver)) {
        M_Exit(M_Close(true));
    }
    M_SetDrawing(Driver_WantsDraw(driver));
}

static RESULT M_ReadDirect3d8(void *const device, IMAGE *const out)
{
    return Direct3d8_ReadBackBuffer(device, out);
}

static RESULT M_ReadDirect3d9(void *const device, IMAGE *const out)
{
    return Direct3d9_ReadBackBuffer(device, out);
}

static void M_PresentDirect3d8(IDirect3DDevice8 *const device)
{
    M_Present(M_ReadDirect3d8, device);
}

static void M_PresentDirect3d9(IDirect3DDevice9 *const device)
{
    M_Present(M_ReadDirect3d9, device);
}

// Matches Wine's disabled audio drivers for non-live runs: prevents
// DirectSound / MIDI / waveOut from stalling in headless Windows Session 0
// when a game toggles music or sound on.
static HRESULT WINAPI
M_NoDirectSound(const void *const guid, void **const out, void *const unk)
{
    if (out != nullptr) {
        *out = nullptr;
    }
    return (HRESULT)0x88780078; // DSERR_NODRIVER
}

static UINT WINAPI M_NoMidiOutOpen(
    void **const out, const UINT dev, const DWORD_PTR cb, const DWORD_PTR inst,
    const DWORD flags)
{
    if (out != nullptr) {
        *out = nullptr;
    }
    return 6; // MMSYSERR_NODRIVER
}

static UINT WINAPI M_NoWaveOutOpen(
    void **const out, const UINT dev, const void *const fmt, const DWORD_PTR cb,
    const DWORD_PTR inst, const DWORD flags)
{
    if (out != nullptr) {
        *out = nullptr;
    }
    return 6; // MMSYSERR_NODRIVER
}

static void M_DisableAudio(const HMODULE module)
{
    uintptr_t unused = 0;
    Iat_Patch(
        module, "dsound.dll", "DirectSoundCreate8", (uintptr_t)M_NoDirectSound,
        &unused);
    Iat_Patch(
        module, "dsound.dll", "DirectSoundCreate", (uintptr_t)M_NoDirectSound,
        &unused);
    Iat_PatchOrdinal(
        module, "dsound.dll", 11, (uintptr_t)M_NoDirectSound, &unused);
    Iat_PatchOrdinal(
        module, "dsound.dll", 1, (uintptr_t)M_NoDirectSound, &unused);
    Iat_Patch(
        module, "winmm.dll", "midiOutOpen", (uintptr_t)M_NoMidiOutOpen,
        &unused);
    Iat_Patch(
        module, "winmm.dll", "waveOutOpen", (uintptr_t)M_NoWaveOutOpen,
        &unused);
}

static RESULT M_Attach(const RETAIL_PORT *const port)
{
    m_Retail.port = port;
    Arena_Create(&m_Retail.arena, "retail run", M_ARENA_SIZE);
    int argc;
    char **argv;
    MUST(M_ReadArgs(&m_Retail.arena, &argc, &argv));
    bool help;
    MUST(Run_Parse(argv[0], argc, argv, &m_Retail.arena, &m_Retail.run, &help));
    FAIL_IF(help, "the game takes no --help");
    const RUN *const run = &m_Retail.run;

    // The overlay sends every write to work/, so work/ must not lie in
    // game_dir, where the writes would land in the game's files.
    wchar_t game_dir[MAX_PATH];
    wchar_t work_dir[MAX_PATH];
    MUST(M_FullPathW(run->game_dir, game_dir));
    MUST(M_FullPathW(
        Path_Join(Arena_Allocator(&m_Retail.arena), run->out_dir, "work"),
        work_dir));
    const size_t length = wcslen(game_dir);
    FAIL_IF(
        _wcsnicmp(game_dir, work_dir, length) == 0
            && (work_dir[length] == L'\\' || work_dir[length] == L'\0'),
        "out_dir lies in game_dir");
    MUST(Driver_Open(&port->port, run, "retail", &m_Retail.driver));
    const char *const mods = Driver_Mods(m_Retail.driver);
    FAIL_IF(
        mods[0] != '\0' && run->thcrap_config == nullptr,
        "the mods %s need --thcrap and --thcrap-config", mods);
    FAIL_IF(
        mods[0] == '\0' && run->thcrap_config != nullptr,
        "--thcrap: the run has no mods");
    size_t count;
    const STAGED_FILE *const staged = Driver_Staged(m_Retail.driver, &count);
    MUST(Overlay_Install(
        game_dir, work_dir, port->private_paths, port->private_count, staged,
        count));
    const HMODULE module = GetModuleHandleW(nullptr);
    FAIL_IF(
        !Clock_Install(
            module, port->port.game->frame_rate, port->pacing,
            port->pacing_count, run->live),
        "the program imports no clock");
    // thcrap fades its translator notes in by the clock.
    const HMODULE thcrap = GetModuleHandleW(L"thcrap.dll");
    if (thcrap != nullptr) {
        Clock_Share(thcrap);
    }
    FAIL_IF(
        !Direct3d8_Install(module, M_PresentDirect3d8)
            && !Direct3d9_Install(module, M_PresentDirect3d9),
        "the program imports neither Direct3DCreate8 nor Direct3DCreate9");
    M_SetDrawing(Driver_WantsDraw(m_Retail.driver));
    Direct3d8_SetPresenting(run->live);
    Direct3d9_SetPresenting(run->live);
    M_RestartDump();
    if (!run->live) {
        M_DisableAudio(module);
    }
    return port->hook(port->port.context);
}

void Retail_Attach(const RETAIL_PORT *const port)
{
    M_Check(M_Attach(port));
}

void Retail_Detach(void)
{
    DRIVER *const driver = m_Retail.driver;
    if (driver == nullptr) {
        return;
    }
    const bool cut_short = !m_Retail.run.live && !Driver_Done(driver);
    if (cut_short) {
        LOG_ERROR("the game quit before the run ended");
    }
    M_Exit(M_Close(!cut_short));
}

uint32_t Retail_Buttons(uint32_t (*const read)(void))
{
    return Driver_Buttons(m_Retail.driver, m_Retail.run.live ? read() : 0);
}

uint32_t Retail_PadButtons(uint32_t (*const read)(void))
{
    return Driver_PadButtons(m_Retail.driver, m_Retail.run.live ? read() : 0);
}

uint16_t Retail_Key(void)
{
    return Driver_Key(m_Retail.driver);
}

const START_VALUE *Retail_Starts(size_t *const count)
{
    return Driver_Starts(m_Retail.driver, count);
}

void Retail_StartCalc(void)
{
    m_Retail.in_calc = true;
    if (!m_Retail.started) {
        m_Retail.started = true;
        const PORT *const port = &m_Retail.port->port;
        port->seed(port->context);
    }
}

void Retail_EndCalc(void)
{
    Driver_EndCalc(m_Retail.driver);
    m_Retail.in_calc = false;
}

void Retail_RestartCalc(void)
{
    Driver_EndCalc(m_Retail.driver);
}

void Retail_SkipCalc(void)
{
    Driver_SkipCalc(m_Retail.driver);
    m_Retail.in_calc = false;
    m_Retail.skipped = true;
}

FPS Retail_Fps(const FPS measured)
{
    return Driver_Fps(m_Retail.driver, measured);
}
