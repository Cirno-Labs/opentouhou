#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th10/addresses.h"
#include "replay/th10/harness.h"
#include "replay/th10/retail_state.h"
#include "th10/buttons.h"

#include "core/base/utils.h"

#include <windows.h>
#include <string.h>

// Hooks retail th10 1.00a for the retail backend, as th10retail.dll.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
typedef int(__attribute__((stdcall)) * M_RUN_CALC_CHAIN_FN)(void *chain);
typedef uint16_t(__attribute__((fastcall)) * M_READ_INPUT_FN)(uint32_t set);
#pragma GCC diagnostic pop

static const CLOCK_RANGE m_Pacing[] = {
    { RETAIL_GET_TIME, RETAIL_GET_TIME_SIZE },
};

static const char *const m_Private[] = { "scoreth10.dat", "replay", "hint" };

// Takes the title's loading thread's last step, which activates the
// title's update task: the thread reads g_Title through m_HeldTitlePtr and
// activates m_HeldTask, and the next calc hands that on to the title.
static RETAIL_TASK m_HeldTask;
static RETAIL_TITLE m_HeldTitle = { .update_task = &m_HeldTask };
static RETAIL_TITLE *m_HeldTitlePtr = &m_HeldTitle;

// Tells whether the title came up, from the calc that activates it.
static bool m_Loaded;

// Set by the game's loading thread as its last step, in place of enabling
// the game's tasks, which the next calc does: how many calcs the thread
// takes depends on the machine.
static volatile LONG m_GameReady;

// Holds the script word of this frame, whose digit keys the practice
// select reads from the keyboard.
static uint32_t m_Word;

static bool M_Idle(void *const context)
{
    return m_Loaded && *RETAIL_MODE_AT == RETAIL_MODE_TITLE;
}

static void M_Seed(void *const context)
{
    memset(RETAIL_REPLAY_RNG_AT, 0, sizeof(*RETAIL_REPLAY_RNG_AT));
    memset(RETAIL_EFFECT_RNG_AT, 0, sizeof(*RETAIL_EFFECT_RNG_AT));
}

// Activates the title's update task when its loading thread asked for it,
// at the start of a calc: how many calcs the thread takes depends on the
// machine. Returns whether it did.
static bool M_ActivateTitle(void)
{
    volatile uint32_t *const flags = &m_HeldTask.flags;
    if ((*flags & RETAIL_TASK_ACTIVE) == 0) {
        return false;
    }
    *flags &= ~(uint32_t)RETAIL_TASK_ACTIVE;
    RETAIL_TITLE_PTR->update_task->flags |= RETAIL_TASK_ACTIVE;
    return true;
}

// Enables the game's update and draw tasks when its loading thread
// finished, at the start of a calc, as the thread's last step does.
static void M_ActivateGame(void)
{
    if (InterlockedExchange(&m_GameReady, 0) == 0) {
        return;
    }
    RETAIL_GAME *const game = RETAIL_GAME_PTR;
    if (game->update_task != nullptr) {
        game->update_task->flags |= RETAIL_TASK_ACTIVE;
    }
    if (game->draw_task != nullptr) {
        game->draw_task->flags |= RETAIL_TASK_ACTIVE;
    }
}

// Tells whether the game loads, which the native port does at once: from
// the calc that starts its loading thread to the one before the calc that
// enables its tasks.
static bool M_IsLoadingGame(void)
{
    const volatile RETAIL_GAME *const game = RETAIL_GAME_PTR;
    return *RETAIL_MODE_AT == RETAIL_MODE_GAME && game != nullptr
        && ((game->flags & RETAIL_GAME_LOADING) != 0
            || InterlockedCompareExchange(&m_GameReady, 0, 0) != 0);
}

// Takes buttons into input as ReadInput does after its read.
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

// Reads what a person holds as the menus' input does, from the keyboard
// and the pads, and leaves that input as it was.
static uint32_t M_ReadHeld(void)
{
    RETAIL_INPUT *const input = RETAIL_MENU_INPUT_AT;
    const RETAIL_INPUT saved = *input;
    const uint16_t held = ((M_READ_INPUT_FN)RETAIL_READ_INPUT)(0);
    *input = saved;
    return held;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
// Gives the frame's buttons to the menus' input.
static uint16_t __attribute__((fastcall)) M_ReadInput(const uint32_t set)
{
    m_Word = Retail_Buttons(M_ReadHeld);
    const uint16_t buttons = (uint16_t)m_Word;
    M_Take(&RETAIL_MENU_INPUT_AT[set], buttons);
    return buttons;
}

// Gives the practice select the digit keys of the frame's word as
// DirectInput scan codes: DIK_1 is 2.
static int __attribute__((fastcall)) M_UpdateKeyboardState(
    void *, uint8_t *const destination)
{
    memset(destination, 0, 256);
#define M_DIGIT(field_, bit_, digit_)                                          \
    if ((m_Word & (bit_)) != 0) {                                              \
        destination[1 + (digit_)] = 0x80;                                      \
    }
    BUTTONS_DIGITS(M_DIGIT)
#undef M_DIGIT
    return 1;
}

// Brackets each calc from the one that activates the title, which also
// seeds the RNGs, and skips those of the game's loading. Returns 0 to quit.
static int __attribute__((stdcall)) M_RunCalcChain(void *const chain)
{
    m_Loaded = M_ActivateTitle() || m_Loaded;
    if (!m_Loaded) {
        return ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
    }
    M_ActivateGame();
    const bool loading = M_IsLoadingGame();
    Retail_StartCalc();
    const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
    if (loading || M_IsLoadingGame()) {
        Retail_SkipCalc();
    } else {
        Retail_EndCalc();
    }
    return result;
}

// Takes the place of the game's loading thread's last step for
// M_ActivateGame. The thread passes the game in EAX, which is not needed.
static void M_MarkGameReady(void)
{
    InterlockedExchange(&m_GameReady, 1);
}
#pragma GCC diagnostic pop

#define M_STRINGIFY_VALUE(x) #x
#define M_STRINGIFY(x) M_STRINGIFY_VALUE(x)

// Shows the driver's rate in place of the one that FPS::Draw measured, in
// the color that FPS::Draw gives it, or nothing while the driver has none.
// format and rate point at the arguments of AddFormattedMarked.
[[gnu::used]] static void M_ShowFps(const char **format, double *rate) __asm__(
    "th10_show_fps");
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
    memcpy(*RETAIL_ASCII_PTR_AT + RETAIL_ASCII_COLOR_OFFSET, &color, 4);
}

// Takes FPS::Draw's call of AddFormattedMarked: M_ShowFps changes its
// arguments on the stack, then the original runs with ESI and EBX as they
// came.
[[gnu::naked]] static void M_AddFps(void)
{
    __asm__(
        "    leal 8(%esp), %eax\n"
        "    pushl %eax\n"
        "    leal 8(%esp), %eax\n"
        "    pushl %eax\n"
        "    call th10_show_fps\n"
        "    addl $8, %esp\n"
        "    movl $" M_STRINGIFY(RETAIL_ADD_FORMATTED_MARKED) ", %eax\n"
        "    jmp *%eax\n");
}

static RESULT M_Hook(void *const context)
{
    MUST(Patch_Value32(
        RETAIL_TITLE_READY_SITE, RETAIL_TITLE_PTR_ADDRESS,
        (uint32_t)(uintptr_t)&m_HeldTitlePtr));
    MUST(Patch_Call(
        RETAIL_GAME_READY_CALL, RETAIL_RETIRE_CALLBACKS,
        (uintptr_t)M_MarkGameReady));
    MUST(Patch_Call(
        RETAIL_RUN_CALC_CHAIN_CALL, RETAIL_RUN_CALC_CHAIN,
        (uintptr_t)M_RunCalcChain));
    MUST(Patch_Call(
        RETAIL_ADD_FPS_CALL, RETAIL_ADD_FORMATTED_MARKED, (uintptr_t)M_AddFps));
    MUST(Patch_Call(
        RETAIL_PRACTICE_KEYBOARD_CALL, RETAIL_UPDATE_KEYBOARD_STATE,
        (uintptr_t)M_UpdateKeyboardState));
    return Patch_Call(
        RETAIL_READ_INPUT_CALL, RETAIL_READ_INPUT, (uintptr_t)M_ReadInput);
}

// Holds th10.cfg: windowed, 32-bit color, no music or sound, no frame skip
// and the default volumes, with no start-up dialog.
// The literal's terminating NUL is not part of the file.
static const char m_Config[] =
    // Version 0x100003.
    "\x03\x00\x10\x00"
    // The pad buttons of shoot, bomb, focus, menu, up, down, left, right
    // and skip.
    "\x00\x00\x01\x00\x02\x00\x03\x00\xff\xff\xff\xff\xff\xff\xff\xff\x04\x00"
    // Pad thresholds x and y.
    "\x58\x02\x58\x02"
    // Color, music, sound, windowed, frame skip, the unknown byte at 0x1f,
    // the music and sound volumes and the byte at 0x22.
    "\x00\x00\x00\x01\x00\x02\x64\x50\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    // Flags.
    "\x00\x00\x00\x00";
static_assert(sizeof(m_Config) - 1 == 0x34);

static const STAGED_FILE m_Files[] = {
    { "th10.cfg", (const uint8_t *)m_Config, sizeof(m_Config) - 1 },
};

static const RETAIL_PORT m_Port = {
    .port = {
        .game = &g_Th10Harness,
        .sample = Th10Retail_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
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
