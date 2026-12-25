#include "th10/scenes/ending.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/frame_timer.h"
#include "th10/game_time.h"
#include "th10/progress.h"
#include "th10/scene.h"
#include "th10/screen_effect.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

#define M_CALC_PRIORITY 28
#define M_HEADER_SIZE 4
#define M_ENTRY_SIZE 8 // the offset and flags of a script
#define M_TEXT_KEY 0x77
#define M_TEXT_KEY_STEP 7
#define M_TEXT_KEY_STEP_STEP 0x10

#define M_LAYER 15
#define M_FIRST_SLOT 29 // of the four that the scripts load into
#define M_SLOT_COUNT 4
#define M_SPRITE_COUNT 16
#define M_LINE_COUNT 5
#define M_TEXT_SLOT 0 // text.anm
#define M_FIRST_LINE_SCRIPT 0x42 // of text.anm
#define M_SHOW_INTERRUPT 2
#define M_HIDE_INTERRUPT 3
#define M_LOADING_SCRIPT 6
#define M_FADE_PRIORITY 0x31
#define M_ENDLESS_WAIT 999
#define M_WAIT_SKIP_FRAMES 6 // a held skip button passes a wait this often
#define M_FAST_RUNS 12 // the staff roll's runs a frame with skip held
#define M_MUSIC_FADE_SECONDS 3.0f
#define M_ENDING_MUSIC "bgm/th10_13.wav"
#define M_ENDING_BGM 15
#define M_STAFF_BGM 16
#define M_DEFAULT_COLOR 0xffffff

typedef enum {
    M_STEP_WAIT,
    M_STEP_END,
} M_STEP;

typedef ARRAY(ENDING_INSTR) M_INSTRS;
typedef ARRAY(uint8_t) M_BYTES;

typedef struct {
    ENDING_SCRIPT script;
    int32_t pc;
    FRAME_TIMER timer; // the frame of the script
    FRAME_TIMER wait; // the frames left of a wait
    // The skip button runs to the next instruction; opcode 11 ends that.
    bool skippable;
    bool staff_roll;
    bool seen; // the ending was seen before this run
    bool any_cleared; // a good ending was seen before this run
    bool ended;
    int32_t line; // that opcode 3 writes next
    uint32_t color;
    int32_t frames; // the calcs run before the script ended
    ANM_ID lines[M_LINE_COUNT];
    ANM_ID sprites[M_SPRITE_COUNT];
} M_ENDING;

const char *const g_EndingPaths[ENDING_COUNT] = {
    "e00.msg", "e01.msg", "e02.msg", "e03.msg", "e04.msg", "e05.msg",
    "e06.msg", "e07.msg", "e08.msg", "e09.msg", "e10.msg", "e11.msg",
};

static M_ENDING m_Ending;

// Returns the bytes of arguments that opcode reads.
static size_t M_GetArgsSize(const ENDING_OP opcode)
{
    switch (opcode) {
    case ENDING_OP_WAIT:
    case ENDING_OP_WAIT_PAGE:
    case ENDING_OP_TEXT_COLOR:
    case ENDING_OP_FADE_IN:
    case ENDING_OP_FADE_OUT:
        return 4;
    case ENDING_OP_LOAD_ANM:
        return 5;
    case ENDING_OP_SPRITE:
    case ENDING_OP_SPRITE_NORMAL:
    case ENDING_OP_SPRITE_HARD:
    case ENDING_OP_SPRITE_LUNATIC:
        return 12;
    case ENDING_OP_TEXT:
    case ENDING_OP_MUSIC:
    case ENDING_OP_NEXT_SCRIPT:
        return 1;
    default:
        return 0;
    }
}

// Decodes the size bytes of args up to their NUL into *out: a line is
// stored as the dialogue's are, each byte xor a key that starts at 0x77
// and grows by a step, which starts at 7 and grows by 0x10 a byte; a path
// is stored plain.
static RESULT M_ReadText(
    const uint8_t *const args, const size_t size, const bool line,
    char **const out)
{
    M_BYTES text;
    Array_Create(&text, &g_HeapAllocator);
    uint8_t key = M_TEXT_KEY;
    uint8_t step = M_TEXT_KEY_STEP;
    bool ended = false;
    for (size_t i = 0; i < size && !ended; i++) {
        const uint8_t byte = line ? args[i] ^ key : args[i];
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + M_TEXT_KEY_STEP_STEP);
        ended = byte == '\0';
        Array_Append(&text, byte);
    }
    RESULT result = OK;
    if (ended) {
        const size_t length = (size_t)text.count - 1;
        result = Cp932_DecodeText((const char *)text.items, length, out);
    }
    Array_Free(&text);
    FAIL_IF(!ended, "the text runs past its instruction");
    return result;
}

// Returns whether value is from 0 below count.
static bool M_InRange(const int32_t value, const int32_t count)
{
    return value >= 0 && value < count;
}

// Fails when the instruction names a sprite or a slot past the ending's.
static RESULT M_CheckArgs(const ENDING_INSTR *const instr)
{
    const int32_t first = instr->args[0];
    const int32_t second = instr->args[1];
    switch (instr->opcode) {
    case ENDING_OP_LOAD_ANM:
        FAIL_IF(!M_InRange(first, M_SLOT_COUNT), "slot %d", first);
        return OK;
    case ENDING_OP_SPRITE:
    case ENDING_OP_SPRITE_NORMAL:
    case ENDING_OP_SPRITE_HARD:
    case ENDING_OP_SPRITE_LUNATIC:
        FAIL_IF(!M_InRange(first, M_SPRITE_COUNT), "sprite %d", first);
        FAIL_IF(!M_InRange(second, M_SLOT_COUNT), "slot %d", second);
        return OK;
    default:
        return OK;
    }
}

// Reads the instruction at the position into instr, and moves to the next
// one. On failure, instr->text may hold a text to release.
static RESULT M_ReadInstr(READER *const reader, ENDING_INSTR *const instr)
{
    const size_t start = Reader_Tell(reader);
    instr->time = Reader_ReadU16(reader);
    const uint8_t opcode = Reader_ReadU8(reader);
    const size_t size = Reader_ReadU8(reader);
    FAIL_IF(
        Reader_Failed(reader) || size > Reader_Remaining(reader),
        "the instruction at 0x%zx runs past the file", start);
    FAIL_IF(
        opcode >= ENDING_OP_COUNT, "the instruction at 0x%zx has opcode %d",
        start, opcode);
    instr->opcode = (ENDING_OP)opcode;
    FAIL_IF(
        size < M_GetArgsSize(instr->opcode),
        "the instruction at 0x%zx has %zu bytes of arguments", start, size);
    uint8_t args[UINT8_MAX] = {};
    Reader_ReadBytes(reader, args, size);
    const size_t ints = MIN(size / sizeof(int32_t), (size_t)ENDING_ARG_COUNT);
    memcpy(instr->args, args, ints * sizeof(int32_t));
    switch (instr->opcode) {
    case ENDING_OP_TEXT:
        MUST(M_ReadText(args, size, true, &instr->text), "0x%zx", start);
        break;
    case ENDING_OP_LOAD_ANM: {
        const uint8_t *const path = args + sizeof(int32_t);
        const size_t path_size = size - sizeof(int32_t);
        MUST(M_ReadText(path, path_size, false, &instr->text), "0x%zx", start);
        break;
    }
    case ENDING_OP_MUSIC:
    case ENDING_OP_NEXT_SCRIPT:
        MUST(M_ReadText(args, size, false, &instr->text), "0x%zx", start);
        break;
    default:
        break;
    }
    MUST(M_CheckArgs(instr), "the instruction at 0x%zx", start);
    return OK;
}

// Reads the first script of the file up to its opcode 0.
static RESULT M_Read(READER *const reader, ENDING_SCRIPT *const out)
{
    const int32_t count = Reader_ReadI32(reader);
    const int32_t offset = Reader_ReadI32(reader);
    FAIL_IF(
        Reader_Failed(reader) || count < 1
            || (size_t)count > Reader_Remaining(reader) / M_ENTRY_SIZE + 1,
        "bad header");
    FAIL_IF(offset < M_HEADER_SIZE, "the script starts at %d", offset);
    Reader_Seek(reader, (size_t)offset);
    M_INSTRS instrs;
    Array_Create(&instrs, &g_HeapAllocator);
    RESULT result = OK;
    bool ended = false;
    while (!ended && IS_OK(result)) {
        ENDING_INSTR instr = {};
        result = M_ReadInstr(reader, &instr);
        if (!IS_OK(result)) {
            Mem_Free(instr.text);
            result = Result_Prefix(result, "instruction %d", instrs.count);
            break;
        }
        Array_Append(&instrs, instr);
        ended = instr.opcode == ENDING_OP_END;
    }
    *out = (ENDING_SCRIPT) { .instrs = instrs.items, .count = instrs.count };
    return result;
}

RESULT Ending_LoadScript(
    const void *const data, const size_t size, ENDING_SCRIPT *const out)
{
    *out = (ENDING_SCRIPT) {};
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const RESULT result = M_Read(&reader, out);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        Ending_FreeScript(out);
    }
    return result;
}

void Ending_FreeScript(ENDING_SCRIPT *const script)
{
    for (int32_t i = 0; i < script->count; i++) {
        Mem_Free(script->instrs[i].text);
    }
    Mem_Free(script->instrs);
    *script = (ENDING_SCRIPT) {};
}

// Reads the ending file at path into out.
static RESULT M_LoadFile(const char *const path, ENDING_SCRIPT *const out)
{
    *out = (ENDING_SCRIPT) {};
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const size_t size = Reader_Remaining(&reader);
    const uint8_t *const data = Reader_Borrow(&reader, size);
    const RESULT result = Ending_LoadScript(data, size, out);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    return OK;
}

// Writes text on line in color.
static void M_SetLine(
    const int32_t line, const uint32_t color, const char *const text)
{
    ANM_VM *const vm = Anm_Find(m_Ending.lines[line]);
    if (vm == nullptr) {
        m_Ending.lines[line] = 0;
        return;
    }
    Result_Log(Anm_RenderText(vm, color, "%s", text), LOG_LEVEL_WARNING);
}

// Writes text on the next line and shows it. The first line of a page
// writes a space on all five and hides them first, as the original does.
static void M_AddLine(const char *const text)
{
    M_ENDING *const ending = &m_Ending;
    if (ending->line == 0) {
        for (int32_t i = 0; i < M_LINE_COUNT; i++) {
            M_SetLine(i, M_DEFAULT_COLOR, " ");
            Anm_Interrupt(ending->lines[i], M_HIDE_INTERRUPT);
        }
    }
    M_SetLine(ending->line, ending->color, text);
    Anm_Interrupt(ending->lines[ending->line], M_SHOW_INTERRUPT);
    ending->line = (ending->line + 1) % M_LINE_COUNT;
}

// Returns whether the wait at instr holds the script: until the shoot or
// confirm button or its frames pass, or every 6 frames with the skip
// button held once the ending was seen before.
static bool M_Wait(const ENDING_INSTR *const instr)
{
    M_ENDING *const ending = &m_Ending;
    if (ending->wait.current <= 0) {
        FrameTimer_Set(&ending->wait, instr->args[0]);
    }
    FrameTimer_Advance(&ending->wait, -1.0f, GameTime_GetSpeed());
    if (instr->args[0] < 0) {
        FrameTimer_Set(&ending->wait, M_ENDLESS_WAIT);
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok) && ending->wait.current > 0) {
        const bool skip = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
        if (!ending->seen || !skip
            || ending->wait.current % M_WAIT_SKIP_FRAMES != 0) {
            return true;
        }
    } else {
        Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
    }
    FrameTimer_Set(&ending->wait, 0);
    return false;
}

static void M_ShowSprite(const ENDING_INSTR *const instr)
{
    ANM_ID *const sprite = &m_Ending.sprites[instr->args[0]];
    Anm_Remove(sprite);
    const int32_t slot = M_FIRST_SLOT + instr->args[1];
    *sprite = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, slot, instr->args[2], M_LAYER);
}

static void M_PlayMusic(const char *const path)
{
    Sound_PlayMusic(path);
    const bool ending = strcmp(path, M_ENDING_MUSIC) == 0;
    Progress_MarkBgmHeard(ending ? M_ENDING_BGM : M_STAFF_BGM);
}

// Starts the staff roll of path, as the original's opcode 12 clears the
// state: the sprites shown stay until their slot is freed.
static RESULT M_StartStaffRoll(const char *const path)
{
    M_ENDING *const ending = &m_Ending;
    for (int32_t i = 0; i < M_LINE_COUNT; i++) {
        Anm_Remove(&ending->lines[i]);
    }
    ENDING_SCRIPT script;
    MUST(M_LoadFile(path, &script));
    Ending_FreeScript(&ending->script);
    ending->script = script;
    ending->pc = 0;
    FrameTimer_Set(&ending->timer, 0);
    FrameTimer_Set(&ending->wait, 0);
    ending->color = M_DEFAULT_COLOR;
    ending->line = 0;
    ending->skippable = false;
    ending->staff_roll = true;
    memset(ending->sprites, 0, sizeof(ending->sprites));
    return OK;
}

// Runs the instructions whose frame the timer reached, then ticks it, as
// the original's ending script does.
static M_STEP M_Run(void)
{
    M_ENDING *const ending = &m_Ending;
    const bool skip = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
    if (ending->seen && !ending->staff_roll && ending->skippable && skip) {
        const int32_t time = ending->script.instrs[ending->pc].time;
        FrameTimer_Set(&ending->timer, time);
    }
    while (ending->timer.current >= ending->script.instrs[ending->pc].time) {
        const ENDING_INSTR *const instr = &ending->script.instrs[ending->pc];
        const int32_t difficulty = g_Session->run.difficulty;
        switch (instr->opcode) {
        case ENDING_OP_END:
            return M_STEP_END;
        case ENDING_OP_TEXT:
            M_AddLine(instr->text);
            break;
        case ENDING_OP_CLEAR_TEXT:
            for (int32_t i = 0; i < M_LINE_COUNT; i++) {
                Anm_Interrupt(ending->lines[i], M_HIDE_INTERRUPT);
            }
            break;
        case ENDING_OP_WAIT:
            if (M_Wait(instr)) {
                return M_STEP_WAIT;
            }
            break;
        case ENDING_OP_WAIT_PAGE:
            if (M_Wait(instr)) {
                return M_STEP_WAIT;
            }
            ending->line = 0;
            ScreenEffect_Freeze(false);
            break;
        case ENDING_OP_LOAD_ANM: {
            const int32_t slot = M_FIRST_SLOT + instr->args[0];
            Anm_Free(slot);
            const RESULT loaded = Anm_LoadCached(slot, instr->text);
            if (!Result_Log(loaded, LOG_LEVEL_ERROR)) {
                return M_STEP_END;
            }
            Ascii_StopLoadingSprite();
            ending->pc++;
            return M_STEP_WAIT;
        }
        case ENDING_OP_SPRITE:
            M_ShowSprite(instr);
            break;
        case ENDING_OP_SPRITE_NORMAL:
        case ENDING_OP_SPRITE_HARD:
        case ENDING_OP_SPRITE_LUNATIC: {
            const int32_t on =
                DIFFICULTY_NORMAL + (instr->opcode - ENDING_OP_SPRITE_NORMAL);
            if (difficulty == on) {
                M_ShowSprite(instr);
            }
            break;
        }
        case ENDING_OP_TEXT_COLOR:
            ending->color = (uint32_t)instr->args[0];
            break;
        case ENDING_OP_MUSIC:
            M_PlayMusic(instr->text);
            break;
        case ENDING_OP_FADE_OUT_MUSIC:
            Sound_FadeOutMusic(M_MUSIC_FADE_SECONDS);
            ending->skippable = false;
            break;
        case ENDING_OP_NEXT_SCRIPT:
            if (!Result_Log(M_StartStaffRoll(instr->text), LOG_LEVEL_ERROR)) {
                return M_STEP_END;
            }
            continue;
        case ENDING_OP_FADE_IN:
            ScreenEffect_FadeIn(M_FADE_PRIORITY, instr->args[0], 0);
            break;
        case ENDING_OP_FADE_OUT:
            ScreenEffect_FadeOut(M_FADE_PRIORITY, instr->args[0], 0);
            break;
        default:
            break;
        }
        ending->pc++;
    }
    FrameTimer_Tick(&ending->timer, GameTime_GetSpeed());
    return M_STEP_WAIT;
}

static CHAIN_STATUS M_Update(void)
{
    M_ENDING *const ending = &m_Ending;
    if (ending->ended) {
        return CHAIN_CONTINUE;
    }
    if (M_Run() == M_STEP_END) {
        ending->ended = true;
        const bool replay = g_Session->run.in_replay;
        Scene_Notify(replay ? SCENE_EVENT_DONE : SCENE_EVENT_ENTER_NAME);
        Ascii_HideFrameRate(false);
        return CHAIN_CONTINUE;
    }
    ending->frames++;
    const bool skip = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
    if (ending->staff_roll && ending->any_cleared && skip
        && ending->frames % M_FAST_RUNS != 0) {
        return CHAIN_RESTART;
    }
    return CHAIN_CONTINUE;
}

// Returns the ending of the run: the shot's good one after a clear without
// continues above Easy, else its bad one; marks it seen.
static int32_t M_Choose(M_ENDING *const ending)
{
    const int32_t character = g_Session->run.character;
    const int32_t shot_type = g_Session->run.shot_type;
    const bool good = g_Session->player.continues == 0
        && g_Session->run.difficulty >= DIFFICULTY_NORMAL;
    ending->any_cleared = Progress_HasSeenGoodEnding();
    ending->seen = Progress_MarkEnding(character, shot_type, good);
    const int32_t shot = character * SHOT_TYPE_COUNT + shot_type;
    return good ? shot + CHARACTER_COUNT * SHOT_TYPE_COUNT : shot;
}

static RESULT M_Begin(const SCENE from)
{
    M_ENDING *const ending = &m_Ending;
    Ending_FreeScript(&ending->script);
    *ending = (M_ENDING) {
        .skippable = true,
        .color = M_DEFAULT_COLOR,
    };
    FrameTimer_Reset(&ending->timer);
    FrameTimer_Reset(&ending->wait);
    Ascii_StartLoadingSprite(M_LOADING_SCRIPT, (VEC3) { 480.0f, 392.0f, 0.0f });
    const int32_t number = M_Choose(ending);
    MUST(M_LoadFile(g_EndingPaths[number], &ending->script));
    for (int32_t i = 0; i < M_LINE_COUNT; i++) {
        const int32_t script = M_FIRST_LINE_SCRIPT + i;
        ending->lines[i] =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, script, M_LAYER);
        ANM_VM *const vm = Anm_Find(ending->lines[i]);
        vm->plain_text = true;
    }
    return OK;
}

static void M_End(const SCENE to)
{
    M_ENDING *const ending = &m_Ending;
    for (int32_t i = 0; i < M_LINE_COUNT; i++) {
        Anm_Remove(&ending->lines[i]);
    }
    for (int32_t i = 0; i < M_SLOT_COUNT; i++) {
        Anm_Free(M_FIRST_SLOT + i);
    }
    memset(ending->sprites, 0, sizeof(ending->sprites));
    Ending_FreeScript(&ending->script);
    ScreenEffect_Freeze(false);
    Ascii_HideFrameRate(false);
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
