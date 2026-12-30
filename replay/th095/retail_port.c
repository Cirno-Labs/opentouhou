#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th095/addresses.h"
#include "replay/th095/harness.h"
#include "replay/th095/retail_state.h"
#include "th095/buttons.h"

#include "core/base/utils.h"

#include <windows.h>
#include <string.h>

// Hooks retail th095 1.02a for the retail backend, as th095retail.dll.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
typedef int(__attribute__((thiscall)) * M_RUN_CALC_CHAIN_FN)(void *chain);
typedef uint16_t(__attribute__((fastcall)) * M_GET_INPUT_FN)(int32_t slot);
typedef void(__attribute__((fastcall)) * M_WORKER_FN)(void *argument);
typedef void(WINAPI *M_SLEEP_FN)(DWORD milliseconds);
typedef int(__attribute__((thiscall)) * M_LOAD_MUSIC_FN)(
    void *supervisor, int slot, const char *path);
typedef int(__attribute__((thiscall)) * M_PLAY_MUSIC_FN)(
    void *supervisor, int slot, int unused);
typedef int(__attribute__((thiscall)) * M_STOP_AUDIO_FN)(void *supervisor);
typedef int(__attribute__((thiscall)) * M_FADE_OUT_MUSIC_FN)(
    void *supervisor, float seconds);
#pragma GCC diagnostic pop

// Points the calls of a function of the original at a hook.
typedef struct {
    uintptr_t target;
    uintptr_t hook;
    // Counts the calls of target in RETAIL_TEXT.
    size_t calls;
} M_CALL_HOOK;

typedef struct {
    // Holds the track that LoadMusic loaded into each slot.
    char slots[RETAIL_MUSIC_SLOTS][AUDIO_TRACK_SIZE];
    // Counts the entries of the original's queue that M_Audio has taken.
    int32_t seen_effects;
    // Tells that M_EmptySoundQueue has run once.
    bool emptied;
    AUDIO_QUEUE queue;
} M_AUDIO;

static M_AUDIO m_Audio;

static const CLOCK_RANGE m_Pacing[] = {
    { RETAIL_GET_TIMESTAMP, RETAIL_GET_TIMESTAMP_SIZE },
};

static const char *const m_Private[] = {
    "scoreth095.dat",
    "replay",
    "bestshot",
};

// Takes the front end's load thread's last step, which clears the worker's
// active flag: the thread clears m_HeldActive, and the next calc hands that
// on to the flag that the front end's update waits on.
static volatile LONG m_HeldActive = 1;

// Tells whether the title came up, from the calc that ends its load.
static bool m_Loaded;

// Names where the stepped worker is, the scene select's preview worker or
// the scene's loader: it runs only between calcs, from the start of one
// until it parks, so that its loads land in the same calc on any machine.
typedef enum {
    M_WORKER_NONE,
    M_WORKER_RUNNING,
    M_WORKER_PARKED,
} M_WORKER;

static M_WORKER m_Worker;
static HANDLE m_WorkerParked;
static HANDLE m_WorkerGo;

// Holds the thread of the stepped loader, whose waits park it, as it runs:
// the scene's loader, or the front end's after its first load.
static volatile DWORD m_Loader;

// Holds the front end's load thread while M_LoadTitle runs it.
static M_WORKER_FN m_TitleLoad;

static size_t M_Audio(
    void *const context, AUDIO_EVENT *const out, const size_t max)
{
    // The music hooks queued the calc's music changes as they ran, so the
    // effects that the calc added to the original's queue come after them.
    // An entry with a request count below 0 stops its sound.
    const RETAIL_SOUND_PLAYER *const player = RETAIL_SOUND_PLAYER_AT;
    while (m_Audio.seen_effects < RETAIL_SOUND_QUEUE_SIZE
           && player->queue[m_Audio.seen_effects] >= 0) {
        const int32_t i = m_Audio.seen_effects;
        const AUDIO_EVENT_KIND kind = player->requests[i] < 0
            ? AUDIO_EVENT_EFFECT_STOP
            : AUDIO_EVENT_EFFECT;
        AudioQueue_Add(&m_Audio.queue, kind, player->queue[i], nullptr);
        m_Audio.seen_effects++;
    }
    return AudioQueue_Take(&m_Audio.queue, out, max);
}

// Empties the original's queue of sound effects, as ProcessQueues does
// with sound on.
static void M_EmptySoundQueue(void)
{
    // ProcessQueues runs after the frame's calcs. The original starts the
    // queue with zeros, which read as effect 0, so M_RunCalcChain empties
    // it once before the first calc.
    for (int32_t i = 0; i < RETAIL_SOUND_QUEUE_SIZE; i++) {
        RETAIL_SOUND_PLAYER_AT->queue[i] = -1;
    }
    m_Audio.seen_effects = 0;
    m_Audio.emptied = true;
}

static bool M_Idle(void *const context)
{
    const RETAIL_FRONT_END *const front_end = RETAIL_FRONT_END_PTR;
    return m_Loaded && *RETAIL_SCENE_AT == RETAIL_SCENE_FRONT_END
        && front_end != nullptr
        && front_end->requested_state == RETAIL_FRONT_END_MAIN_MENU;
}

// Sets both RNGs and the frame counter to 0, which start-up leaves to the
// clock and to how long the load took.
static void M_Seed(void *const context)
{
    memset(RETAIL_RNG_AT, 0, sizeof(*RETAIL_RNG_AT));
    memset(RETAIL_ANM_RNG_AT, 0, sizeof(*RETAIL_ANM_RNG_AT));
    *RETAIL_FRAME_AT = 0;
}

// Ends the front end's load when its thread asked for it, at the start of
// a calc: how many calcs the thread takes depends on the machine. Returns
// whether it did.
static bool M_EndTitleLoad(void)
{
    if (InterlockedCompareExchange(&m_HeldActive, 1, 0) != 0) {
        return false;
    }
    *RETAIL_WORKER_ACTIVE_AT = 0;
    return true;
}

// Waits until the stepped worker parks or ends.
static void M_WaitForWorker(void)
{
    while (WaitForSingleObject(m_WorkerParked, 1) == WAIT_TIMEOUT) {
        if (*RETAIL_WORKER_EXIT_AT != 0) {
            m_Worker = M_WORKER_NONE;
            return;
        }
    }
    m_Worker = M_WORKER_PARKED;
}

// Lets the stepped worker take what the last calc queued, as a calc
// starts, and waits until it is done.
static void M_StepWorker(void)
{
    if (m_Worker == M_WORKER_RUNNING) {
        M_WaitForWorker();
    }
    if (m_Worker == M_WORKER_PARKED) {
        m_Worker = M_WORKER_RUNNING;
        SetEvent(m_WorkerGo);
        M_WaitForWorker();
    }
}

// Parks the stepped worker in place of a wait of its own, until the next
// calc starts or the supervisor stops it.
static void WINAPI M_ParkWorker(const DWORD milliseconds)
{
    SetEvent(m_WorkerParked);
    while (WaitForSingleObject(m_WorkerGo, 1) == WAIT_TIMEOUT) {
        if (*RETAIL_WORKER_EXIT_AT != 0) {
            return;
        }
    }
}

// Holds M_ParkWorker where the worker's calls of Sleep read their target.
static const M_SLEEP_FN m_ParkWorkerTarget = M_ParkWorker;

// Parks the stepped loader in place of a wait of its own; other threads
// sleep.
static void WINAPI M_ParkLoader(const DWORD milliseconds)
{
    if (GetCurrentThreadId() == m_Loader) {
        M_ParkWorker(milliseconds);
    } else {
        Sleep(milliseconds);
    }
}

// Holds M_ParkLoader where the waits of the stepped loader read their
// target.
static const M_SLEEP_FN m_ParkLoaderTarget = M_ParkLoader;

// Takes buttons into input as GetInput does after its read.
static void M_Take(RETAIL_INPUT *const input, const uint16_t buttons)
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

// Reads what a person holds as the first input slot does, from the
// keyboard and the pads, and leaves that slot as it was.
static uint32_t M_ReadHeld(void)
{
    RETAIL_INPUT *const input = RETAIL_INPUT_AT;
    const RETAIL_INPUT saved = *input;
    const uint16_t held = ((M_GET_INPUT_FN)RETAIL_GET_INPUT)(0);
    *input = saved;
    return held;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
// Gives the frame's buttons to the input slot. focus holds aim too, as
// the keyboard read sets both bits for the focus key.
static uint16_t __attribute__((fastcall)) M_GetInput(const int32_t slot)
{
    uint16_t buttons = (uint16_t)Retail_Buttons(M_ReadHeld);
    if ((buttons & BUTTONS_MASK_focus) != 0) {
        buttons |= BUTTONS_MASK_aim;
    }
    M_Take(&RETAIL_INPUT_AT[slot], buttons);
    return buttons;
}

// Brackets each calc from the one that ends the title's load. Returns 0 to
// quit.
static int __attribute__((thiscall)) M_RunCalcChain(void *const chain)
{
    if (!m_Audio.emptied) {
        M_EmptySoundQueue();
    }
    m_Loaded = M_EndTitleLoad() || m_Loaded;
    if (!m_Loaded) {
        const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
        M_EmptySoundQueue();
        return result;
    }
    M_StepWorker();
    Retail_StartCalc();
    const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
    Retail_EndCalc();
    M_EmptySoundQueue();
    return result;
}

// Loads a help page on the calling thread, in the calc that asks for it:
// how many calcs the worker's thread takes depends on the machine.
static int32_t __attribute__((thiscall)) M_LoadHelp(
    void *const supervisor, const M_WORKER_FN callback, void *const argument)
{
    callback(argument);
    return 0;
}

// Starts the scene select's preview worker, which runs until it parks.
static int32_t __attribute__((thiscall)) M_StartSelectWorker(
    void *const supervisor, const M_WORKER_FN callback, void *const argument)
{
    typedef int32_t(__attribute__((thiscall)) * START_FN)(
        void *, M_WORKER_FN, void *);
    ResetEvent(m_WorkerParked);
    ResetEvent(m_WorkerGo);
    const int32_t result =
        ((START_FN)RETAIL_START_WORKER)(supervisor, callback, argument);
    m_Worker = M_WORKER_RUNNING;
    return result;
}

// Runs the scene's loader on the worker's thread, which it names first.
static void __attribute__((fastcall)) M_LoadScene(void *const argument)
{
    m_Loader = GetCurrentThreadId();
    ((M_WORKER_FN)RETAIL_LOAD_SCENE)(argument);
}

// Runs the front end's load thread on the worker's thread, which it names
// first.
static void __attribute__((fastcall)) M_LoadTitle(void *const argument)
{
    m_Loader = GetCurrentThreadId();
    m_TitleLoad(argument);
}

// Starts loader on the worker's thread, stepped as the preview worker is,
// and runs it until it first parks, within the calc that starts it.
static int32_t M_StartLoader(
    void *const supervisor, const M_WORKER_FN loader, void *const argument)
{
    typedef int32_t(__attribute__((thiscall)) * START_FN)(
        void *, M_WORKER_FN, void *);
    ResetEvent(m_WorkerParked);
    ResetEvent(m_WorkerGo);
    const int32_t result =
        ((START_FN)RETAIL_START_WORKER)(supervisor, loader, argument);
    m_Worker = M_WORKER_RUNNING;
    M_WaitForWorker();
    return result;
}

// Starts the scene's loader, stepped.
static int32_t __attribute__((thiscall)) M_StartSceneLoader(
    void *const supervisor, const M_WORKER_FN callback, void *const argument)
{
    return M_StartLoader(supervisor, M_LoadScene, argument);
}

// Starts the front end's load thread, stepped after the first load, as a
// scene returns to the title: how many calcs its thread takes depends on
// the machine. The first load runs free; the title's idle seeds the run.
static int32_t __attribute__((thiscall)) M_StartTitleLoader(
    void *const supervisor, const M_WORKER_FN callback, void *const argument)
{
    if (!m_Loaded) {
        typedef int32_t(__attribute__((thiscall)) * START_FN)(
            void *, M_WORKER_FN, void *);
        return ((START_FN)RETAIL_START_WORKER)(supervisor, callback, argument);
    }
    m_TitleLoad = callback;
    return M_StartLoader(supervisor, M_LoadTitle, argument);
}

// Keeps the track of the slot for M_PlayMusic. Each music hook queues its
// request at entry, before the original checks that music is on.
static int __attribute__((thiscall)) M_LoadMusic(
    void *const supervisor, const int slot, const char *const path)
{
    if (slot >= 0 && slot < RETAIL_MUSIC_SLOTS) {
        AudioEvents_TrackName(path, m_Audio.slots[slot]);
    }
    return ((M_LOAD_MUSIC_FN)RETAIL_LOAD_MUSIC)(supervisor, slot, path);
}

static int __attribute__((thiscall)) M_PlayMusic(
    void *const supervisor, const int slot, const int unused)
{
    const bool known = slot >= 0 && slot < RETAIL_MUSIC_SLOTS;
    const char *const track = known ? m_Audio.slots[slot] : nullptr;
    AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_PLAY, 0, track);
    return ((M_PLAY_MUSIC_FN)RETAIL_PLAY_MUSIC)(supervisor, slot, unused);
}

static int __attribute__((thiscall)) M_StopAudio(void *const supervisor)
{
    AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_STOP, 0, nullptr);
    return ((M_STOP_AUDIO_FN)RETAIL_STOP_AUDIO)(supervisor);
}

// Queues the fade's length in frames as the wave music counts it.
static int __attribute__((thiscall)) M_FadeOutMusic(
    void *const supervisor, const float seconds)
{
    // The original stretches the fade while the game runs slow, passes
    // its seconds to the sound thread as an int, and fades 60 frames a
    // second.
    const float speed = *RETAIL_GAME_SPEED_AT;
    const float duration =
        speed == 0.0f || speed > 1.0f ? seconds : seconds / speed;
    const int32_t whole_seconds = (int32_t)duration;
    AudioQueue_Add(
        &m_Audio.queue, AUDIO_EVENT_MUSIC_FADE, whole_seconds * 60, nullptr);
    return ((M_FADE_OUT_MUSIC_FN)RETAIL_FADE_OUT_MUSIC)(supervisor, seconds);
}
#pragma GCC diagnostic pop

static RESULT M_HookMusic(void)
{
    // clang-format off
    const M_CALL_HOOK hooks[] = {
        { RETAIL_LOAD_MUSIC, (uintptr_t)M_LoadMusic, RETAIL_LOAD_MUSIC_CALLS },
        { RETAIL_PLAY_MUSIC, (uintptr_t)M_PlayMusic, RETAIL_PLAY_MUSIC_CALLS },
        { RETAIL_STOP_AUDIO, (uintptr_t)M_StopAudio, RETAIL_STOP_AUDIO_CALLS },
        { RETAIL_FADE_OUT_MUSIC, (uintptr_t)M_FadeOutMusic, RETAIL_FADE_OUT_MUSIC_CALLS },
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

#define M_STRINGIFY_VALUE(x) #x
#define M_STRINGIFY(x) M_STRINGIFY_VALUE(x)

// Shows the driver's rate in place of the one that DrawFpsCounter
// measured, in the color that it gives it, or nothing while the driver has
// none. format and rate point at the arguments of AddFormatText.
[[gnu::used]] static void M_ShowFps(const char **format, double *rate) __asm__(
    "th095_show_fps");
static void M_ShowFps(const char **const format, double *const rate)
{
    const FPS measured = { .available = true, .rate = (float)*rate };
    const FPS shown = Retail_Fps(measured);
    if (!shown.available) {
        *format = "";
        return;
    }
    *rate = shown.rate;
    uint32_t color = 0xffffffff;
    if (shown.rate < RETAIL_FPS_LOW) {
        color = 0xff5050ff;
    } else if (shown.rate < RETAIL_FPS_FAIR) {
        color = 0xffa0a0ff;
    }
    *RETAIL_ASCII_COLOR_AT = color;
}

// Takes DrawFpsCounter's call of AddFormatText: M_ShowFps changes the
// format and the rate on the stack, then the original runs.
[[gnu::naked]] static void M_AddFps(void)
{
    __asm__(
        "    leal 16(%esp), %eax\n"
        "    pushl %eax\n"
        "    leal 16(%esp), %eax\n"
        "    pushl %eax\n"
        "    call th095_show_fps\n"
        "    addl $8, %esp\n"
        "    movl $" M_STRINGIFY(RETAIL_ADD_FORMAT_TEXT) ", %eax\n"
        "    jmp *%eax\n");
}

static RESULT M_Hook(void *const context)
{
    MUST(M_HookMusic());
    MUST(Patch_Value32(
        RETAIL_TITLE_READY_SITE, RETAIL_WORKER_ACTIVE_ADDRESS,
        (uint32_t)(uintptr_t)&m_HeldActive));
    MUST(Patch_Call(
        RETAIL_RUN_CALC_CHAIN_CALL, RETAIL_RUN_CALC_CHAIN,
        (uintptr_t)M_RunCalcChain));
    MUST(Patch_Call(
        RETAIL_GET_INPUT_CALL, RETAIL_GET_INPUT, (uintptr_t)M_GetInput));
    MUST(Patch_Call(
        RETAIL_LOAD_HELP_CALL, RETAIL_START_WORKER, (uintptr_t)M_LoadHelp));
    m_WorkerParked = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    m_WorkerGo = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    FAIL_IF(
        m_WorkerParked == nullptr || m_WorkerGo == nullptr,
        "cannot create the worker's events");
    MUST(Patch_Call(
        RETAIL_SELECT_WORKER_CALL, RETAIL_START_WORKER,
        (uintptr_t)M_StartSelectWorker));
    static const uintptr_t sleeps[] = {
        RETAIL_SELECT_IDLE_SITE,
        RETAIL_SELECT_SCENE_WAIT_SITE,
        RETAIL_SELECT_EMPTY_WAIT_SITE,
    };
    for (size_t i = 0; i < ARRAY_SIZE(sleeps); i++) {
        MUST(Patch_Value32(
            sleeps[i] + 2, RETAIL_SLEEP_IMPORT,
            (uint32_t)(uintptr_t)&m_ParkWorkerTarget));
    }
    MUST(Patch_Call(
        RETAIL_LOAD_SCENE_CALL, RETAIL_START_WORKER,
        (uintptr_t)M_StartSceneLoader));
    MUST(Patch_Call(
        RETAIL_LOAD_TITLE_CALL, RETAIL_START_WORKER,
        (uintptr_t)M_StartTitleLoader));
    static const uintptr_t loader_sleeps[] = {
        RETAIL_LOAD_TITLE_CAPTURE_WAIT_SITE,
        RETAIL_LOAD_SCENE_CAPTURE_WAIT_SITE,
        RETAIL_LOAD_SCENE_SOUND_WAIT_SITE,
        RETAIL_ANM_RELEASE_WAIT_SITE,
        RETAIL_ANM_PRELOAD_WAIT_SITE,
    };
    for (size_t i = 0; i < ARRAY_SIZE(loader_sleeps); i++) {
        MUST(Patch_Value32(
            loader_sleeps[i] + 2, RETAIL_SLEEP_IMPORT,
            (uint32_t)(uintptr_t)&m_ParkLoaderTarget));
    }
    return Patch_Call(
        RETAIL_ADD_FPS_CALL, RETAIL_ADD_FORMAT_TEXT, (uintptr_t)M_AddFps);
}

// Holds th095.cfg: windowed, 32-bit color, no music or sound, no frame
// skip, the default effects, pads and volumes.
// The literal's terminating NUL is not part of the file.
static const char m_Config[] =
    // Each input's pad, keyboard and DirectInput buttons of aim, photo,
    // focus, menu, up, down, left, right and skip.
    "\x01\x00\x00\x00\x09\x00\x02\x00\xff\xff\xff\xff\xff\xff\xff\xff\x01\x00"
    "\x5a\x00\x58\x00\x10\x00\x1b\x00\x26\x00\x28\x00\x25\x00\x27\x00\x11\x00"
    "\x2c\x00\x2d\x00\x2a\x00\x01\x00\xc8\x00\xd0\x00\xcb\x00\xcd\x00\x1d\x00"
    "\x01\x00\x00\x00\x09\x00\x02\x00\xff\xff\xff\xff\xff\xff\xff\xff\x01\x00"
    "\x5a\x00\x58\x00\x10\x00\x1b\x00\x26\x00\x28\x00\x25\x00\x27\x00\x11\x00"
    "\x2c\x00\x2d\x00\x2a\x00\x01\x00\xc8\x00\xd0\x00\xcb\x00\xcd\x00\x1d\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    // Version 0x95001.
    "\x01\x50\x09\x00"
    // Pad thresholds x and y.
    "\x58\x02\x58\x02"
    // Color, music, sound, windowed, frame skip, effects, each input's
    // pad and the music and sound volumes.
    "\x00\x00\x00\x01\x00\x02\x00\x01\x02\x64\x50"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    // Flags.
    "\x00\x00\x00\x00";
static_assert(sizeof(m_Config) - 1 == 0xc8);

static const STAGED_FILE m_Files[] = {
    { "th095.cfg", (const uint8_t *)m_Config, sizeof(m_Config) - 1 },
};

static const RETAIL_PORT m_Port = {
    .port = {
        .game = &g_Th095Harness,
        .sample = Th095Retail_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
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
