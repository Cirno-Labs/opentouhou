#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th11/addresses.h"
#include "replay/th11/harness.h"
#include "replay/th11/retail_state.h"
#include "th11/buttons.h"

#include "core/base/utils.h"

#include <windows.h>
#include <string.h>

// Starts recording rows once the title is ready.

static const CLOCK_RANGE m_Pacing[] = {
    { RETAIL_GET_TIME, RETAIL_GET_TIME_SIZE },
};

static const uintptr_t m_CalcCalls[] = {
    RETAIL_RUN_FRAME_CALL,
    RETAIL_RUN_ADAPTIVE_CALL,
    RETAIL_RUN_FIXED_CALL,
};

static const char *const m_Private[] = { "scoreth11.dat", "replay", "hint" };

static RETAIL_TASK m_HeldTask;
static RETAIL_TITLE m_HeldTitle = { .update_task = &m_HeldTask };

static RETAIL_TITLE *m_HeldTitlePtr = &m_HeldTitle;
static bool m_Loaded;
static uint32_t m_CaseWord;

static const uint8_t m_ScanCodes[] = {
    [0x04] = 0x1e, [0x05] = 0x30, [0x06] = 0x2e, [0x07] = 0x20, [0x08] = 0x12,
    [0x09] = 0x21, [0x0a] = 0x22, [0x0b] = 0x23, [0x0c] = 0x17, [0x0d] = 0x24,
    [0x0e] = 0x25, [0x0f] = 0x26, [0x10] = 0x32, [0x11] = 0x31, [0x12] = 0x18,
    [0x13] = 0x19, [0x14] = 0x10, [0x15] = 0x13, [0x16] = 0x1f, [0x17] = 0x14,
    [0x18] = 0x16, [0x19] = 0x2f, [0x1a] = 0x11, [0x1b] = 0x2d, [0x1c] = 0x15,
    [0x1d] = 0x2c, [0x1e] = 0x02, [0x1f] = 0x03, [0x20] = 0x04, [0x21] = 0x05,
    [0x22] = 0x06, [0x23] = 0x07, [0x24] = 0x08, [0x25] = 0x09, [0x26] = 0x0a,
    [0x27] = 0x0b, [0x28] = 0x1c, [0x29] = 0x01, [0x2a] = 0x0e, [0x2b] = 0x0f,
    [0x2c] = 0x39, [0x2d] = 0x0c, [0x2e] = 0x0d, [0x2f] = 0x1a, [0x30] = 0x1b,
    [0x31] = 0x2b, [0x33] = 0x27, [0x34] = 0x28, [0x35] = 0x29, [0x36] = 0x33,
    [0x37] = 0x34, [0x38] = 0x35, [0x55] = 0x37, [0xe0] = 0x1d, [0xe1] = 0x2a,
    [0xe2] = 0x38, [0xe4] = 0x9d, [0xe5] = 0x36, [0xe6] = 0xb8,
};

static bool M_Idle(void *const context)
{
    return m_Loaded && *RETAIL_MODE_AT == RETAIL_MODE_TITLE;
}

static void M_Seed(void *const context)
{
    size_t count;
    const START_VALUE *const starts = Retail_Starts(&count);
    const TH11_START start = Th11_Start(starts, count);
    RETAIL_RNG_AT->seed = start.rng_seed;
    RETAIL_RNG_AT->generated = 0;
    RETAIL_EFFECT_RNG_AT->seed = start.effect_rng_seed;
    RETAIL_EFFECT_RNG_AT->generated = 0;
}

static uint32_t M_ReadHeld(void)
{
    const RETAIL_INPUT saved = *RETAIL_INPUT_AT;
    const uint32_t word = ((uint32_t (*)(void))RETAIL_READ_INPUT)();
    *RETAIL_INPUT_AT = saved;
    return word;
}

static uint32_t M_CaseButtons(void)
{
    m_CaseWord = Retail_Buttons(M_ReadHeld);
    uint32_t word = m_CaseWord;
#define M_DIGIT(field_, mask_, digit_) word &= ~(mask_);
    BUTTONS_DIGITS(M_DIGIT)
#undef M_DIGIT
    return word;
}

static uint32_t M_ReadInput(void)
{
    RETAIL_INPUT *const input = RETAIL_INPUT_AT;
    const uint32_t word = Th11_ReadButtons(m_Loaded, M_CaseButtons);
    input->previous = input->word;
    input->word = word;
    input->repeated = 0;
    input->held = 0;
    for (size_t i = 0; i < ARRAY_SIZE(input->held_frames); i++) {
        uint32_t *const held = &input->held_frames[i];
        const uint32_t bit = 1u << i;
        if ((word & bit) == 0) {
            *held = 0;
            continue;
        }
        (*held)++;
        if (*held >= 8) {
            input->held |= bit;
        }
        if (*held >= 26) {
            input->repeated |= bit;
            *held -= 8;
        }
    }
    const uint32_t changed = input->previous ^ word;
    input->pressed = changed & word;
    input->released = changed & ~word;
    return word;
}

// Retail's chain runner takes its manager in EBX, as all three frame
// callers pass it. The wrapper keeps the C callee-saved registers around
// the call.
[[gnu::used]] static int M_RunCalc(void *const chain) __asm__("th11_run_calc");
static int M_RunCalc(void *const chain)
{
    if (InterlockedExchange((volatile LONG *)&m_HeldTask.flags, 0)
        & RETAIL_TASK_ACTIVE) {
        RETAIL_TITLE_PTR->update_task->flags |= RETAIL_TASK_ACTIVE;
        if (!m_Loaded) {
            M_Seed(nullptr);
            m_Loaded = true;
        }
    }
    if (m_Loaded) {
        Retail_StartCalc();
    }
    int result;
    __asm__ volatile("call *%2"
                     : "=a"(result)
                     : "b"(chain), "r"((uintptr_t)RETAIL_RUN_CALC_CHAIN)
                     : "ecx", "edx", "memory", "cc");
    if (m_Loaded) {
        Retail_EndCalc();
    }
    return result;
}

[[gnu::naked]] static void M_RunCalcChain(void)
{
    __asm__(
        "pushl %ebx\n"
        "call th11_run_calc\n"
        "addl $4, %esp\n"
        "ret\n");
}

// A restart ends one calculation without leaving the frame or dispatcher.
[[gnu::used]] static void M_RestartCalc(void) __asm__("th11_restart_calc");
static void M_RestartCalc(void)
{
    if (m_Loaded) {
        Retail_RestartCalc();
    }
}

#define M_STRINGIFY_INNER(value) #value
#define M_STRINGIFY(value) M_STRINGIFY_INNER(value)

// The chain's restart result arrives here with the chain's stack still in
// use. Keeps every register and the flags, then goes back to where the
// chain restarts its iteration.
[[gnu::naked]] static void M_RestartCalcChain(void)
{
    __asm__(
        "pushfl\n"
        "pushal\n"
        "call th11_restart_calc\n"
        "popal\n"
        "popfl\n"
        "pushl $" M_STRINGIFY(RETAIL_RESTART_CALC) "\n"
        "ret\n");
}

[[gnu::used]] static int M_ReadKeyboard(uint8_t *destination) __asm__(
    "th11_read_keyboard");
static int M_ReadKeyboard(uint8_t *const destination)
{
    memset(destination, 0, 256);
#define M_DIGIT(field_, mask_, digit_)                                         \
    if ((m_CaseWord & (mask_)) != 0) {                                         \
        destination[(digit_) + 1] = 0x80;                                      \
    }
    BUTTONS_DIGITS(M_DIGIT)
#undef M_DIGIT
    const uint16_t code = Retail_Key();
    if (code < ARRAY_SIZE(m_ScanCodes) && m_ScanCodes[code] != 0) {
        destination[m_ScanCodes[code]] = 0x80;
    }
    return 1;
}

// Both menu callers pass the keyboard destination in ESI.
[[gnu::naked]] static void M_MenuKeyboard(void)
{
    __asm__(
        "pushl %ebp\n"
        "pushl %ebx\n"
        "pushl %esi\n"
        "pushl %edi\n"
        "pushl %esi\n"
        "call th11_read_keyboard\n"
        "addl $4, %esp\n"
        "popl %edi\n"
        "popl %esi\n"
        "popl %ebx\n"
        "popl %ebp\n"
        "ret\n");
}

// Drops the sound manager's queued commands. The loading thread polls the
// queue for its command to be taken, so the writes must reach memory
// rather than stay in a register.
static void M_DropSoundCommands(RETAIL_SOUND_MANAGER *const sound)
{
    for (int32_t i = 0; i < RETAIL_SOUND_COMMANDS; i++) {
        ((volatile RETAIL_SOUND_COMMAND *)&sound->commands[i])->kind = 0;
    }
}

// Drops the sound manager's queued commands while it is disabled, as runs
// play no sound and it takes none then, so that the game's loading thread
// does not wait for them forever.
static int M_UpdateSound(void)
{
    RETAIL_SOUND_MANAGER *const sound = RETAIL_SOUND_AT;
    if (sound->enabled != 0) {
        return ((int (*)(void))RETAIL_SOUND_UPDATE)();
    }
    M_DropSoundCommands(sound);
    return 0;
}

static RESULT M_Hook(void *const context)
{
    MUST(Patch_Call(
        RETAIL_SOUND_UPDATE_CALL, RETAIL_SOUND_UPDATE,
        (uintptr_t)M_UpdateSound));
    MUST(Patch_Call(
        RETAIL_SCORES_KEYBOARD_CALL, RETAIL_READ_MENU_KEYBOARD,
        (uintptr_t)M_MenuKeyboard));
    MUST(Patch_Call(
        RETAIL_PRACTICE_KEYBOARD_CALL, RETAIL_READ_MENU_KEYBOARD,
        (uintptr_t)M_MenuKeyboard));
    MUST(Patch_Value32(
        RETAIL_RESTART_CALC_SITE, RETAIL_RESTART_CALC,
        (uint32_t)(uintptr_t)M_RestartCalcChain));
    MUST(Patch_Value32(
        RETAIL_TITLE_READY_SITE, RETAIL_TITLE_PTR_ADDRESS,
        (uint32_t)(uintptr_t)&m_HeldTitlePtr));
    for (size_t i = 0; i < ARRAY_SIZE(m_CalcCalls); i++) {
        MUST(Patch_Call(
            m_CalcCalls[i], RETAIL_RUN_CALC_CHAIN, (uintptr_t)M_RunCalcChain));
    }
    return Patch_Call(
        RETAIL_READ_INPUT_CALL, RETAIL_READ_INPUT, (uintptr_t)M_ReadInput);
}

// The configuration that retail loads, version 0x110003: no start-up
// dialog, windowed and without frame skip. Music, sound and the frame rate
// are off; thresholds and volumes keep their defaults.
static const uint8_t m_Config[0x3c] = {
    [0x00] = 0x03, [0x02] = 0x11, [0x16] = 0x58, [0x17] = 0x02, [0x18] = 0x58,
    [0x19] = 0x02, [0x1d] = 0x01, [0x1f] = 0x02, [0x20] = 100,  [0x21] = 80,
    [0x23] = 0x02, [0x2b] = 0x80, [0x2f] = 0x80,
};

static const STAGED_FILE m_Files[] = {
    { "th11.cfg", m_Config, sizeof(m_Config) },
};

static const RETAIL_PORT m_Port = {
    .port = {
        .game = &g_Th11Harness,
        .sample = Th11Retail_Sample,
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
