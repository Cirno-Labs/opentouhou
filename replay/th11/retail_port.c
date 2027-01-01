#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th11/addresses.h"
#include "replay/th11/harness.h"
#include "replay/th11/retail_state.h"
#include "th11/buttons.h"

#include "core/base/log.h"
#include "core/base/utils.h"

#include <windows.h>
#include <string.h>

typedef RETAIL_PAD_BUTTONS *(*M_GET_PAD_BUTTONS_FN)(void);
typedef int(__attribute__((stdcall)) * M_REPLAY_LOAD_FN)(
    RETAIL_REPLAY_STATE *state, const char *name);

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

// Takes the title's loading thread's last step, which activates the
// title's update task: the thread reads g_TitleMenu through
// m_HeldTitlePtr and activates m_HeldTask, and the next calc hands that on
// to the title.
static RETAIL_TASK m_HeldTask;
static RETAIL_TITLE m_HeldTitle = { .update_task = &m_HeldTask };
static RETAIL_TITLE *m_HeldTitlePtr = &m_HeldTitle;

// Tells whether the title came up, from the calc that activates it.
static bool m_Loaded;

// The title whose update task the hook activated, until the game leaves
// the title's mode: a title that comes up again loads in its thread once
// more.
static const volatile RETAIL_TITLE *m_ActiveTitle;

// Set by the game's loading thread as its last step, in place of enabling
// the game's tasks, which the next calc does.
static volatile LONG m_GameReady;

// Holds the script word of this frame, whose digit keys the menus read
// from the keyboard.
static uint32_t m_CaseWord;
static RETAIL_PAD_BUTTONS m_PadButtons;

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

// Gives the key configuration the driver's pad buttons.
static RETAIL_PAD_BUTTONS *M_GetPadButtons(void)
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

// Activates the title's update task when its loading thread asked for it,
// at the start of a calc: how many calcs the thread takes depends on the
// machine. Forgets the title activated last once the game left the
// title's mode. Returns whether it activated one.
static bool M_ActivateTitle(void)
{
    if (*RETAIL_MODE_AT != RETAIL_MODE_TITLE) {
        m_ActiveTitle = nullptr;
    }
    if ((InterlockedExchange((volatile LONG *)&m_HeldTask.flags, 0)
         & RETAIL_TASK_ACTIVE)
        == 0) {
        return false;
    }
    RETAIL_TITLE_PTR->update_task->flags |= RETAIL_TASK_ACTIVE;
    m_ActiveTitle = RETAIL_TITLE_PTR;
    return true;
}

// Tells whether the game loads, which the native port does at once: from
// the calc that starts its loading thread to the one before the calc that
// enables its tasks.
static bool M_IsLoadingGame(void)
{
    return *RETAIL_MODE_AT == RETAIL_MODE_GAME && RETAIL_GAME_PTR != nullptr
        && (*RETAIL_WORKER_PENDING_AT != 0
            || InterlockedCompareExchange(&m_GameReady, 0, 0) != 0);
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

// Drops the sound manager's queued commands. The loading thread polls the
// queue for its command to be taken, so the writes must reach memory
// rather than stay in a register.
static void M_DropSoundCommands(RETAIL_SOUND_MANAGER *const sound)
{
    for (int32_t i = 0; i < RETAIL_SOUND_COMMANDS; i++) {
        ((volatile RETAIL_SOUND_COMMAND *)&sound->commands[i])->kind = 0;
    }
}

// Runs a loading thread's calcs in place until loading says it finished:
// the thread needs the calcs for the textures of each ANM file it loads
// and for its sound commands, which this takes instead. The native port
// loads at once.
static void M_WaitForLoad(bool (*const loading)(void))
{
    RETAIL_SOUND_MANAGER *const sound = RETAIL_SOUND_AT;
    while (loading()) {
        if (sound->enabled == 0) {
            M_DropSoundCommands(sound);
        }
        ((int (*)(void))RETAIL_ANM_LOAD_PENDING)();
        Sleep(0);
    }
}

// Tells whether the game's loading thread has yet to set m_GameReady or
// fail. It clears the pending flag a few steps before it sets
// m_GameReady, so a wait on that flag lets a calc tick the loading sprite
// before the game's tasks are enabled. The game pointer is set, as the
// caller checked M_IsLoadingGame.
static bool M_IsGameUnready(void)
{
    return InterlockedCompareExchange(&m_GameReady, 0, 0) == 0
        && (RETAIL_GAME_PTR->flags & RETAIL_GAME_FAILED) == 0;
}

// Lets the game's loading thread finish before a calc once it runs, so
// that its load holds no calcs past the one that started it.
static void M_FinishGameLoad(void)
{
    if (M_IsLoadingGame()) {
        M_WaitForLoad(M_IsGameUnready);
    }
}

// Tells whether the ending's opcode 7 loads an ANM file in its thread.
static bool M_IsLoadingEnding(void)
{
    if (*RETAIL_MODE_AT != RETAIL_MODE_ENDING) {
        return false;
    }
    const volatile RETAIL_ENDING *const ending = RETAIL_ENDING_PTR;
    if (ending == nullptr || ending->script == nullptr) {
        return false;
    }
    const volatile RETAIL_ENDING_SCRIPT *const script = ending->script;
    return (script->flags & RETAIL_ENDING_LOADING) != 0;
}

// Tells whether a title that came up after the first one loads in its
// thread: the hook has not activated it yet.
static bool M_IsLoadingTitle(void)
{
    if (*RETAIL_MODE_AT != RETAIL_MODE_TITLE) {
        return false;
    }
    const volatile RETAIL_TITLE *const title = RETAIL_TITLE_PTR;
    return m_Loaded && title != nullptr && title != m_ActiveTitle;
}

// Tells whether the title's loading thread has yet to ask for its update
// task.
static bool M_IsTitleHeld(void)
{
    const volatile uint32_t *const flags = &m_HeldTask.flags;
    return (*flags & RETAIL_TASK_ACTIVE) == 0;
}

// Brackets each calc from the one that activates the title, which also
// seeds the RNGs, and skips the one that starts the game's loading.
//
// Retail's loading threads finish before a calc: the title's when it comes
// up again, the game's and those of the ending's ANM files.
[[gnu::used]] static int M_RunCalc(void *const chain) __asm__("th11_run_calc");
static int M_RunCalc(void *const chain)
{
    if (M_IsLoadingTitle()) {
        M_WaitForLoad(M_IsTitleHeld);
    }
    if (M_ActivateTitle() && !m_Loaded) {
        M_Seed(nullptr);
        m_Loaded = true;
    }
    if (m_Loaded) {
        M_FinishGameLoad();
        M_WaitForLoad(M_IsLoadingEnding);
        M_ActivateGame();
        Retail_StartCalc();
    }
    // Retail's chain runner takes its manager in EBX, as all three frame
    // callers pass it, and changes no C callee-saved register.
    int result;
    __asm__ volatile("call *%2"
                     : "=a"(result)
                     : "b"(chain), "r"((uintptr_t)RETAIL_RUN_CALC_CHAIN)
                     : "ecx", "edx", "memory", "cc");
    if (!m_Loaded) {
        return result;
    }
    if (M_IsLoadingGame()) {
        Retail_SkipCalc();
    } else {
        Retail_EndCalc();
    }
    return result;
}

// Takes the frame callers' call of the chain runner and passes M_RunCalc
// the chain that they leave in EBX.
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

// Takes the place of the game's loading thread's last step for
// M_ActivateGame. The thread passes the game in EAX, which is not needed.
static void M_MarkGameReady(void)
{
    InterlockedExchange(&m_GameReady, 1);
}

// Shows the driver's rate in place of the one that DrawRuntimeFrameRate
// measured, in the color that it gives it, or nothing while the driver has
// none. format and rate point at the arguments of AsciiManagerPrintSmall.
[[gnu::used]] static void M_ShowFps(const char **format, double *rate) __asm__(
    "th11_show_fps");
static void M_ShowFps(const char **const format, double *const rate)
{
    // The argument is the rate plus the bias, so the driver takes it off and
    // the port adds it back when printing.
    const FPS measured = {
        .available = true,
        .rate = (float)(*rate - RETAIL_FPS_BIAS),
    };
    const FPS shown = Retail_Fps(measured);
    if (!shown.available) {
        *format = "";
        return;
    }
    *rate = shown.rate + RETAIL_FPS_BIAS;
    uint32_t color = 0xffffffff;
    if (shown.rate < RETAIL_FPS_LOW) {
        color = 0xff5050ff;
    } else if (shown.rate < RETAIL_FPS_FAIR) {
        color = 0xffa0a0ff;
    }
    memcpy(*RETAIL_ASCII_PTR_AT + RETAIL_ASCII_COLOR_OFFSET, &color, 4);
}

// Takes DrawRuntimeFrameRate's call of AsciiManagerPrintSmall: M_ShowFps
// changes its arguments on the stack, then AsciiManagerPrintSmall runs
// with ECX and EBX as they came.
[[gnu::naked]] static void M_AddFps(void)
{
    __asm__(
        "    pushl %ecx\n"
        "    leal 12(%esp), %eax\n"
        "    pushl %eax\n"
        "    leal 12(%esp), %eax\n"
        "    pushl %eax\n"
        "    call th11_show_fps\n"
        "    addl $8, %esp\n"
        "    popl %ecx\n"
        "    movl $" M_STRINGIFY(RETAIL_PRINT_SMALL) ", %eax\n"
        "    jmp *%eax\n");
}

// Holds the replay state that reads the case's stage_states replay, and
// whether it has read it, or failed to.
static RETAIL_REPLAY_STATE m_StageStates;
static bool m_StageStatesRead;

static int32_t M_RecordI32(const uint8_t *const record, const size_t at)
{
    int32_t value;
    memcpy(&value, record + at, sizeof(value));
    return value;
}

static int16_t M_RecordI16(const uint8_t *const record, const size_t at)
{
    int16_t value;
    memcpy(&value, record + at, sizeof(value));
    return value;
}

// Reads the case's stage_states replay with the original's
// LoadReplayStageData, once; returns whether the state holds it.
static bool M_ReadStageStates(const TH11_START *const start)
{
    if (m_StageStatesRead) {
        return m_StageStates.mode == RETAIL_REPLAY_PLAYBACK;
    }
    m_StageStatesRead = true;
    char name[32];
    if (!Result_Log(
            Th11_StageStatesName(start, name, sizeof(name)), LOG_LEVEL_ERROR)) {
        return false;
    }
    const M_REPLAY_LOAD_FN load = (M_REPLAY_LOAD_FN)RETAIL_REPLAY_LOAD;
    if (load(&m_StageStates, name) != 0) {
        LOG_ERROR("cannot read replay/%s for stage_states", name);
        return false;
    }
    m_StageStates.mode = RETAIL_REPLAY_PLAYBACK;
    return true;
}

// Puts the stage record of the case's stage_states replay into the game,
// as the original's playback does, while the run stays live: the values
// that playback sets as the stage's scene starts, then the player through
// the playback branch of UpdateSecondaryReplayStage on m_StageStates.
// Does nothing without the stage.
static void M_PutStageStates(void)
{
    RETAIL_GLOBALS *const globals = RETAIL_MUTABLE_GLOBALS_AT;
    const int32_t number = globals->stage;
    if (number < 0 || number >= (int32_t)ARRAY_SIZE(m_StageStates.stages)) {
        return;
    }
    const uint8_t *const record = m_StageStates.stages[number].record;
    if (record == nullptr) {
        return;
    }
    globals->score = M_RecordI32(record, RETAIL_STAGE_SCORE);
    globals->power = M_RecordI16(record, RETAIL_STAGE_POWER);
    if (globals->power > globals->power_max) {
        globals->power = globals->power_max;
    }
    const uint32_t point = (uint32_t)M_RecordI32(record, RETAIL_STAGE_POINT);
    globals->point = (int32_t)(point * 100u);
    globals->lives = M_RecordI16(record, RETAIL_STAGE_LIVES);
    globals->rank = M_RecordI32(record, RETAIL_STAGE_RANK);
    globals->continues = M_RecordI32(record, RETAIL_STAGE_CONTINUES);
    globals->extends = M_RecordI32(record, RETAIL_STAGE_EXTENDS);
    uint16_t seed;
    memcpy(&seed, record + RETAIL_STAGE_RNG_SEED, sizeof(seed));
    RETAIL_RNG_AT->seed = seed;
    RETAIL_RNG_AT->generated = 0;
    void *const live = RETAIL_REPLAY_STATE_PTR;
    RETAIL_REPLAY_STATE_PTR = &m_StageStates;
    ((void (*)(void))RETAIL_REPLAY_START_STAGE)();
    RETAIL_REPLAY_STATE_PTR = live;
}

// Takes the game's calls of UpdateSecondaryReplayStage: puts the
// stage_states replay's stage and the case's continues into the game,
// then the original runs, so that recording keeps the state put.
static void M_StartStage(void)
{
    size_t count;
    const START_VALUE *const starts = Retail_Starts(&count);
    const TH11_START start = Th11_Start(starts, count);
    if (start.stage_states != 0 && M_ReadStageStates(&start)) {
        M_PutStageStates();
    }
    if (start.continues != 0) {
        RETAIL_MUTABLE_GLOBALS_AT->continues = (int32_t)start.continues;
    }
    ((void (*)(void))RETAIL_REPLAY_START_STAGE)();
}

static RESULT M_Hook(void *const context)
{
    MUST(Patch_Call(
        RETAIL_START_STAGE_CALL, RETAIL_REPLAY_START_STAGE,
        (uintptr_t)M_StartStage));
    MUST(Patch_Call(
        RETAIL_SWITCH_START_STAGE_CALL, RETAIL_REPLAY_START_STAGE,
        (uintptr_t)M_StartStage));
    MUST(Patch_Call(
        RETAIL_GAME_READY_CALL, RETAIL_ENABLE_GAME_TASKS,
        (uintptr_t)M_MarkGameReady));
    MUST(Patch_Call(
        RETAIL_SOUND_UPDATE_CALL, RETAIL_SOUND_UPDATE,
        (uintptr_t)M_UpdateSound));
    MUST(Patch_Call(
        RETAIL_ADD_FPS_CALL, RETAIL_PRINT_SMALL, (uintptr_t)M_AddFps));
    MUST(Patch_Call(
        RETAIL_SCORES_KEYBOARD_CALL, RETAIL_READ_MENU_KEYBOARD,
        (uintptr_t)M_MenuKeyboard));
    MUST(Patch_Call(
        RETAIL_GET_PAD_BUTTONS_CALL, RETAIL_GET_PAD_BUTTONS,
        (uintptr_t)M_GetPadButtons));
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

// Holds th11.cfg: windowed, 32-bit color, no music or sound, no frame skip
// and the default volumes, with no start-up dialog.
// The literal's terminating NUL is not part of the file.
static const char m_Config[] =
    // Version 0x110003.
    "\x03\x00\x11\x00"
    // The pad buttons of shoot, bomb, focus, menu, up, down, left, right
    // and skip, 16 bits each and 0xffff for none. They are the game's
    // default buttons.
    "\x00\x00\x01\x00\x02\x00\x03\x00\xff\xff\xff\xff\xff\xff\xff\xff\x04\x00"
    // Pad thresholds x and y, 600 each.
    "\x58\x02\x58\x02"
    // Color, music, sound, windowed and frame skip.
    "\x00\x00\x00\x01\x00"
    // The unknown byte at 0x1f.
    "\x02"
    // The music and sound volumes, 100 and 80.
    "\x64\x50"
    // The bytes at 0x22 and 0x23.
    "\x00\x02"
    "\x00\x00\x00\x00"
    // The unknown words at 0x28 and 0x2c.
    "\x00\x00\x00\x80\x00\x00\x00\x80"
    "\x00\x00\x00\x00\x00\x00\x00\x00"
    // Flags.
    "\x00\x00\x00\x00";
static_assert(sizeof(m_Config) - 1 == 0x3c);

static const STAGED_FILE m_Files[] = {
    { "th11.cfg", (const uint8_t *)m_Config, sizeof(m_Config) - 1 },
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
