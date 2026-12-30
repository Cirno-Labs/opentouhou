#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th11/addresses.h"
#include "replay/th11/harness.h"
#include "replay/th11/retail_state.h"
#include "th11/buttons.h"

#include "core/base/utils.h"

#include <windows.h>
#include <string.h>

// Starts recorded rows at the original title-ready boundary.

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

// The original takes its manager in EBX, as all three frame callers do.
// This wrapper preserves the C callee-saved registers around that call.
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

// The result-six dispatch arrives with a live chain stack. Preserve all
// registers and flags, then continue at its original iteration boundary.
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

[[gnu::used]] static int M_HoldDigits(uint8_t *destination) __asm__(
    "th11_hold_digits");
static int M_HoldDigits(uint8_t *const destination)
{
    memset(destination, 0, 256);
#define M_DIGIT(field_, mask_, digit_)                                         \
    if ((m_CaseWord & (mask_)) != 0) {                                         \
        destination[(digit_) + 1] = 0x80;                                      \
    }
    BUTTONS_DIGITS(M_DIGIT)
#undef M_DIGIT
    return 1;
}

// The practice caller passes its keyboard destination in ESI.
[[gnu::naked]] static void M_PracticeKeyboard(void)
{
    __asm__(
        "pushl %ebp\n"
        "pushl %ebx\n"
        "pushl %esi\n"
        "pushl %edi\n"
        "pushl %esi\n"
        "call th11_hold_digits\n"
        "addl $4, %esp\n"
        "popl %edi\n"
        "popl %esi\n"
        "popl %ebx\n"
        "popl %ebp\n"
        "ret\n");
}

static RESULT M_Hook(void *const context)
{
    MUST(Patch_Call(
        RETAIL_PRACTICE_KEYBOARD_CALL, RETAIL_READ_MENU_KEYBOARD,
        (uintptr_t)M_PracticeKeyboard));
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

// LoadRuntimeConfiguration's 60-byte 0x110003 block: no startup dialog,
// windowed, no music/sound/frame skip/FPS, default thresholds and volumes.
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
