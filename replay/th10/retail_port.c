#include "replay/retail/patch.h"
#include "replay/retail/retail.h"
#include "replay/th10/addresses.h"
#include "replay/th10/harness.h"
#include "replay/th10/retail_state.h"
#include "th10/buttons.h"

#include "core/base/log.h"
#include "core/base/utils.h"

#include <windows.h>
#include <string.h>

// Hooks retail th10 1.00a for the retail backend, as th10retail.dll.

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
typedef int(__attribute__((stdcall)) * M_RUN_CALC_CHAIN_FN)(void *chain);
typedef uint16_t(__attribute__((fastcall)) * M_READ_INPUT_FN)(uint32_t set);
typedef int(__attribute__((stdcall)) * M_UPDATE_SOUND_FN)(
    RETAIL_SOUND_MANAGER *sound);
typedef int(__attribute__((stdcall)) * M_ANM_LOAD_PENDING_FN)(void *manager);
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

// The title whose update task the hook activated, until the game leaves
// the title's mode: a title that comes up again, such as after the
// ending, loads in its thread once more.
static const volatile RETAIL_TITLE *m_ActiveTitle;

// Set by the game's loading thread as its last step, in place of enabling
// the game's tasks, which the next calc does: how many calcs the thread
// takes depends on the machine.
static volatile LONG m_GameReady;

// Counts the calcs that the game's load held after the one that started
// it.
static int32_t m_HeldLoadCalcs;

// Holds the script word of this frame, whose digit keys the practice
// select reads from the keyboard.
static uint32_t m_Word;

static bool M_Idle(void *const context)
{
    return m_Loaded && *RETAIL_MODE_AT == RETAIL_MODE_TITLE;
}

// Seeds both RNGs from the case's [start], 0 by default, and clears their
// counts, as native_port.c does at the title's start.
static void M_Seed(void *const context)
{
    size_t count;
    const START_VALUE *const starts = Retail_Starts(&count);
    const TH10_START start = Th10_Start(starts, count);
    *RETAIL_RNG_AT = (RETAIL_RNG) { .seed = start.rng_seed };
    *RETAIL_EFFECT_RNG_AT = (RETAIL_RNG) { .seed = start.effect_rng_seed };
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
    volatile uint32_t *const flags = &m_HeldTask.flags;
    if ((*flags & RETAIL_TASK_ACTIVE) == 0) {
        return false;
    }
    *flags &= ~(uint32_t)RETAIL_TASK_ACTIVE;
    RETAIL_TITLE_PTR->update_task->flags |= RETAIL_TASK_ACTIVE;
    m_ActiveTitle = RETAIL_TITLE_PTR;
    return true;
}

// Enables the game's update and draw tasks when its loading thread
// finished, at the start of a calc, as the thread's last step does. A
// load holds an even number of calcs after the one that started it: an
// ANM script that lasts across the load draws from the effect RNG every
// second calc, and an odd count would shift that by one calc.
static void M_ActivateGame(void)
{
    if (m_HeldLoadCalcs % 2 != 0 || InterlockedExchange(&m_GameReady, 0) == 0) {
        return;
    }
    m_HeldLoadCalcs = 0;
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

// Gives each keyboard code that core/input names its DirectInput DIK_
// scan code.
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

// Fills destination as Input_UpdateKeyboardState does, holding the count
// DirectInput scan codes of keys, and returns its 1 for scan codes.
static int M_HoldKeys(
    uint8_t *const destination, const uint8_t *const keys, const size_t count)
{
    memset(destination, 0, 256);
    for (size_t i = 0; i < count; i++) {
        destination[keys[i]] = 0x80;
    }
    return 1;
}

// Gives the practice select the digit keys of the frame's word: DIK_1 is
// 2.
static int __attribute__((fastcall)) M_UpdateKeyboardState(
    void *, uint8_t *const destination)
{
    uint8_t keys[9];
    size_t count = 0;
#define M_DIGIT(field_, bit_, digit_)                                          \
    if ((m_Word & (bit_)) != 0) {                                              \
        keys[count++] = (uint8_t)(1 + (digit_));                               \
    }
    BUTTONS_DIGITS(M_DIGIT)
#undef M_DIGIT
    return M_HoldKeys(destination, keys, count);
}

// Gives the spell record the frame's key, or none for a code that
// m_ScanCodes lacks.
static int __attribute__((fastcall)) M_UpdateTypedKeys(
    void *, uint8_t *const destination)
{
    const uint16_t code = Retail_Key();
    const uint8_t key = code < ARRAY_SIZE(m_ScanCodes) ? m_ScanCodes[code] : 0;
    return M_HoldKeys(destination, &key, key != 0 ? 1 : 0);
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
        if (sound->direct_sound == nullptr) {
            M_DropSoundCommands(sound);
        }
        ((M_ANM_LOAD_PENDING_FN)RETAIL_ANM_LOAD_PENDING)(
            RETAIL_ANM_MANAGER_PTR);
        Sleep(0);
    }
}

// Tells whether the game's loading thread has yet to set m_GameReady.
static bool M_IsGameUnready(void)
{
    return InterlockedCompareExchange(&m_GameReady, 0, 0) == 0;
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

// Lets the ending's loading thread finish before a calc, as
// M_FinishGameLoad does the game's: the original shows its loading sprite
// for as many calcs as the load takes.
static void M_FinishEndingLoad(void)
{
    M_WaitForLoad(M_IsLoadingEnding);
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

// Lets the loading thread of a title that comes up again finish before a
// calc, as M_FinishGameLoad does the game's: the original's title waits
// for as many calcs as the load takes, such as before the score entry that
// follows the ending.
static void M_FinishTitleLoad(void)
{
    if (M_IsLoadingTitle()) {
        M_WaitForLoad(M_IsTitleHeld);
    }
}

#define M_STRINGIFY_VALUE(x) #x
#define M_STRINGIFY(x) M_STRINGIFY_VALUE(x)

typedef struct {
    // Holds the track that a load command put into each slot.
    char slots[RETAIL_MUSIC_SLOTS][AUDIO_TRACK_SIZE];
    // Counts the effects of the original's queue that M_Audio has taken.
    int32_t seen_effects;
    // Tells that M_EmptySoundQueue has run once.
    bool emptied;
    AUDIO_QUEUE queue;
} M_AUDIO;

static M_AUDIO m_Audio;

static size_t M_Audio(
    void *const context, AUDIO_EVENT *const out, const size_t max)
{
    // The music hook queued the calc's music changes as they ran, so the
    // effects that the calc added to the original's queue come after them.
    const int32_t *const effects = RETAIL_SOUND_AT->queue;
    while (m_Audio.seen_effects < RETAIL_SOUND_QUEUE_SIZE
           && effects[m_Audio.seen_effects] >= 0) {
        AudioQueue_Add(
            &m_Audio.queue, AUDIO_EVENT_EFFECT, effects[m_Audio.seen_effects],
            nullptr);
        m_Audio.seen_effects++;
    }
    return AudioQueue_Take(&m_Audio.queue, out, max);
}

// Empties the original's queue of sound effects, as SoundManager::Update
// does with a DirectSound device.
static void M_EmptySoundQueue(void)
{
    // Update runs after the frame's calcs. The original starts the queue
    // with zeros, which read as effect 0, so M_RunCalcChain empties it
    // once before the first calc.
    for (int32_t i = 0; i < RETAIL_SOUND_QUEUE_SIZE; i++) {
        RETAIL_SOUND_AT->queue[i] = -1;
    }
    m_Audio.seen_effects = 0;
    m_Audio.emptied = true;
}

// Queues the music request of a command as the game asks for it, before
// the original checks that music is on.
[[gnu::used]] static void M_SoundCommand(
    const char *path, int32_t kind, int32_t arg) __asm__("th10_sound_command");
static void M_SoundCommand(
    const char *const path, const int32_t kind, const int32_t arg)
{
    AUDIO_QUEUE *const queue = &m_Audio.queue;
    const bool slot = arg >= 0 && arg < RETAIL_MUSIC_SLOTS;
    char track[AUDIO_TRACK_SIZE];
    switch (kind) {
    case RETAIL_SOUND_COMMAND_LOAD:
        if (slot) {
            AudioEvents_TrackName(path, m_Audio.slots[arg]);
        }
        break;
    case RETAIL_SOUND_COMMAND_PLAY:
        if (arg == -1) {
            AudioEvents_TrackName(path, track);
            AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_PLAY, 0, track);
        } else {
            const char *const loaded = slot ? m_Audio.slots[arg] : nullptr;
            AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_PLAY, 0, loaded);
        }
        break;
    case RETAIL_SOUND_COMMAND_STOP:
        AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_STOP, 0, nullptr);
        break;
    case RETAIL_SOUND_COMMAND_FADE_OUT:
        // The wave music fades 60 frames a second.
        AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_FADE, arg * 60, nullptr);
        break;
    case RETAIL_SOUND_COMMAND_PAUSE:
        AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_PAUSE, 0, nullptr);
        break;
    case RETAIL_SOUND_COMMAND_RESUME:
        AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_RESUME, 0, nullptr);
        break;
    default:
        break;
    }
}

// Takes the game's calls of QueueCommand: M_SoundCommand reads the path
// and the arguments, then the original runs with EAX, ECX and EDX as they
// came.
[[gnu::naked]] static void M_QueueSoundCommand(void)
{
    __asm__(
        "    pushl %eax\n"
        "    pushl %ecx\n"
        "    pushl %edx\n"
        "    pushl 20(%esp)\n"
        "    pushl 20(%esp)\n"
        "    pushl 8(%esp)\n"
        "    call th10_sound_command\n"
        "    addl $12, %esp\n"
        "    popl %edx\n"
        "    popl %ecx\n"
        "    popl %eax\n"
        "    pushl $" M_STRINGIFY(RETAIL_QUEUE_SOUND_COMMAND) "\n"
        "    ret\n");
}

// Brackets each calc from the one that activates the title, which also
// seeds the RNGs, and skips those of the game's loading. Returns 0 to quit.
static int __attribute__((stdcall)) M_RunCalcChain(void *const chain)
{
    if (!m_Audio.emptied) {
        M_EmptySoundQueue();
    }
    M_FinishTitleLoad();
    m_Loaded = M_ActivateTitle() || m_Loaded;
    if (!m_Loaded) {
        const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
        M_EmptySoundQueue();
        return result;
    }
    M_FinishGameLoad();
    M_FinishEndingLoad();
    M_ActivateGame();
    const bool loading = M_IsLoadingGame();
    const RETAIL_RNG effect_rng = *RETAIL_EFFECT_RNG_AT;
    Retail_StartCalc();
    const int result = ((M_RUN_CALC_CHAIN_FN)RETAIL_RUN_CALC_CHAIN)(chain);
    if (loading) {
        m_HeldLoadCalcs++;
        // What lasts across the load draws from the effect RNG, for as
        // many calcs as the load takes on the machine, and the native
        // port loads at once: undo the draws of each calc of the load
        // after the one that started it.
        *RETAIL_EFFECT_RNG_AT = effect_rng;
    }
    if (loading || M_IsLoadingGame()) {
        Retail_SkipCalc();
    } else {
        Retail_EndCalc();
    }
    M_EmptySoundQueue();
    return result;
}

// Drops the sound manager's queued commands while it has no DirectSound
// device, as runs play no sound and it takes none then, so that the
// game's loading thread does not wait for them forever.
static int __attribute__((stdcall)) M_UpdateSound(
    RETAIL_SOUND_MANAGER *const sound)
{
    if (sound->direct_sound != nullptr) {
        return ((M_UPDATE_SOUND_FN)RETAIL_SOUND_UPDATE)(sound);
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
#pragma GCC diagnostic pop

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

// Holds the replay manager that reads the case's stage_states replay, and
// whether it has read it, or failed to.
static RETAIL_REPLAY_MANAGER m_StageStates;
static bool m_StageStatesRead;

// Reads the case's stage_states replay with the original's Replay::Load,
// once; returns whether the manager holds it.
static bool M_ReadStageStates(const TH10_START *const start)
{
    if (m_StageStatesRead) {
        return m_StageStates.mode == RETAIL_REPLAY_PLAYBACK;
    }
    m_StageStatesRead = true;
    static char name[32];
    if (!Result_Log(
            Th10_StageStatesName(start, name, sizeof(name)), LOG_LEVEL_ERROR)) {
        return false;
    }
    int32_t result;
    __asm__ volatile(
        "pushl %1\n"
        "movl $" M_STRINGIFY(RETAIL_REPLAY_LOAD) ", %%eax\n"
        "call *%%eax\n"
        "movl %%eax, %0\n"
        : "=m"(result)
        : "r"(name), "S"(&m_StageStates)
        : "eax", "ecx", "edx", "edi", "memory");
    if (result != 0) {
        LOG_ERROR("cannot read replay/%s for stage_states", name);
        return false;
    }
    m_StageStates.mode = RETAIL_REPLAY_PLAYBACK;
    return true;
}

// Puts the stage record of the case's stage_states replay into the game,
// as the original's playback does, while the run stays live: the stage's
// state through the playback branch of Replay::BeginStage, then the player
// through that of Replay::StartStage, both on m_StageStates. Does nothing
// without the start field or the stage.
[[gnu::used]] static void M_PutStage(void) __asm__("th10_put_stage");
static void M_PutStage(void)
{
    size_t count;
    const START_VALUE *const starts = Retail_Starts(&count);
    const TH10_START start = Th10_Start(starts, count);
    if (start.stage_states == 0 || !M_ReadStageStates(&start)) {
        return;
    }
    const int32_t number = RETAIL_GLOBALS_AT->stage;
    if (number < 0 || number >= (int32_t)ARRAY_SIZE(m_StageStates.stages)
        || m_StageStates.stages[number].record == nullptr) {
        return;
    }
    __asm__ volatile(
        "movl $" M_STRINGIFY(RETAIL_REPLAY_BEGIN_STAGE) ", %%eax\n"
        "call *%%eax\n"
        "movl $" M_STRINGIFY(RETAIL_REPLAY_START_STAGE) ", %%eax\n"
        "call *%%eax\n"
        :
        : "b"(&m_StageStates)
        : "eax", "ecx", "edx", "esi", "edi", "memory");
}

// Takes the game's calls of Replay::StartStage: puts the stage_states
// replay's stage into the game, then the original runs with EBX as it
// came, so that recording keeps the state put.
[[gnu::naked]] static void M_StartStage(void)
{
    __asm__(
        "    pushl %ebx\n"
        "    call th10_put_stage\n"
        "    popl %ebx\n"
        "    movl $" M_STRINGIFY(RETAIL_REPLAY_START_STAGE) ", %eax\n"
        "    jmp *%eax\n");
}

static RESULT M_Hook(void *const context)
{
    MUST(Patch_CallsIn(
        RETAIL_TEXT, RETAIL_TEXT_SIZE, RETAIL_QUEUE_SOUND_COMMAND,
        (uintptr_t)M_QueueSoundCommand, RETAIL_QUEUE_SOUND_COMMAND_CALLS));
    MUST(Patch_Call(
        RETAIL_SWITCH_START_STAGE_CALL, RETAIL_REPLAY_START_STAGE,
        (uintptr_t)M_StartStage));
    MUST(Patch_Call(
        RETAIL_START_STAGE_CALL, RETAIL_REPLAY_START_STAGE,
        (uintptr_t)M_StartStage));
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
        RETAIL_SOUND_UPDATE_CALL, RETAIL_SOUND_UPDATE,
        (uintptr_t)M_UpdateSound));
    MUST(Patch_Call(
        RETAIL_ADD_FPS_CALL, RETAIL_ADD_FORMATTED_MARKED, (uintptr_t)M_AddFps));
    MUST(Patch_Call(
        RETAIL_PRACTICE_KEYBOARD_CALL, RETAIL_UPDATE_KEYBOARD_STATE,
        (uintptr_t)M_UpdateKeyboardState));
    MUST(Patch_Call(
        RETAIL_SPELL_RECORD_KEYBOARD_CALL, RETAIL_UPDATE_KEYBOARD_STATE,
        (uintptr_t)M_UpdateTypedKeys));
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
