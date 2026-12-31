#include "th11/scenes/ending.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/frame_timer.h"
#include "th11/game_time.h"
#include "th11/progress.h"
#include "th11/scene.h"
#include "th11/screen_effect.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/array.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

#define M_ARG_COUNT 3
#define M_ENDING_COUNT 12
#define M_CALC_PRIORITY 28
#define M_HEADER_SIZE 4
#define M_ENTRY_SIZE 8 // the offset and flags of a script
#define M_TEXT_KEY 0x77
#define M_TEXT_KEY_STEP 7
#define M_TEXT_KEY_STEP_STEP 0x10

#define M_LAYER 22
#define M_FIRST_SLOT 28 // of the four that the scripts load into
#define M_SLOT_COUNT 4
#define M_SPRITE_COUNT 16
#define M_LINE_COUNT 5
#define M_TEXT_SLOT 0 // text.anm
#define M_FIRST_LINE_SCRIPT 0x44 // of text.anm
#define M_SHOW_INTERRUPT 2
#define M_HIDE_INTERRUPT 3
#define M_LOADING_SCRIPT 16
#define M_FADE_PRIORITY 67
#define M_ENDLESS_WAIT 999
#define M_WAIT_SKIP_FRAMES 6 // a held skip button passes a wait this often
#define M_FAST_RUNS 12 // the staff roll's runs a frame with skip held
#define M_MUSIC_FADE_SECONDS 3.0f
#define M_ENDING_MUSIC "bgm/th11_18.wav"
#define M_ENDING_BGM 15
#define M_STAFF_BGM 16
#define M_DEFAULT_COLOR 0xffffff

typedef enum : uint8_t {
    M_OP_END = 0,
    M_OP_NOP_1 = 1,
    M_OP_NOP_2 = 2,
    // Writes text to the next of the five lines.
    M_OP_TEXT = 3,
    M_OP_CLEAR_TEXT = 4,
    // Waits for a button or args[0] frames, or 999 frames when args[0] is
    // negative.
    M_OP_WAIT = 5,
    // Waits as M_OP_WAIT does, without the 999 frames for a negative time,
    // then starts a new page.
    M_OP_WAIT_PAGE = 6,
    // Loads the ANM file of text into slot args[0] of the ending's four.
    M_OP_LOAD_ANM = 7,
    // Starts script args[2] of slot args[1] on sprite args[0].
    M_OP_SPRITE = 8,
    // Sets the text color, a COLORREF with red in the low byte.
    M_OP_TEXT_COLOR = 9,
    // Plays the music file of text.
    M_OP_MUSIC = 10,
    // Fades out the music. After it, holding the skip button no longer
    // jumps ahead to the next instruction.
    M_OP_FADE_OUT_MUSIC = 11,
    // Goes on with the script file of text, the staff roll.
    M_OP_NEXT_SCRIPT = 12,
    // Fades in over args[0] frames.
    M_OP_FADE_IN = 13,
    M_OP_FADE_OUT = 14,
    // Starts a sprite as M_OP_SPRITE does, on Normal only.
    M_OP_SPRITE_NORMAL = 15,
    M_OP_SPRITE_HARD = 16,
    M_OP_SPRITE_LUNATIC = 17,
    M_OP_COUNT = 18,
} M_OP;

typedef struct {
    int32_t time;
    M_OP opcode;
    int32_t args[M_ARG_COUNT];
    char *text;
} M_INSTR;

typedef struct {
    M_INSTR *instrs;
    int32_t count;
} M_SCRIPT;

typedef enum {
    M_STEP_WAIT,
    M_STEP_END,
} M_STEP;

typedef ARRAY(M_INSTR) M_INSTRS;
typedef ARRAY(uint8_t) M_BYTES;

typedef struct {
    M_SCRIPT script;
    int32_t pc;
    FRAME_TIMER elapsed;
    // Counts the frames of the script.
    FRAME_TIMER timer;
    // Counts the frames left of a wait.
    FRAME_TIMER wait;
    bool skippable;
    bool staff_roll;
    // Records whether the ending was seen before this run.
    bool seen;
    // Records whether a good ending was seen before this run.
    bool any_cleared;
    bool ended;
    bool loading;
    // Holds the line that M_OP_TEXT writes next.
    int32_t line;
    uint32_t color;
    // Counts the calcs run before the script ended.
    int32_t frames;
    ANM_ID lines[M_LINE_COUNT];
    ANM_ID sprites[M_SPRITE_COUNT];
} M_ENDING;

static const char *const m_EndingPaths[M_ENDING_COUNT] = {
    "e00.msg", "e01.msg", "e02.msg", "e03.msg", "e04.msg", "e05.msg",
    "e06.msg", "e07.msg", "e08.msg", "e09.msg", "e10.msg", "e11.msg",
};

static M_ENDING m_Ending;

static size_t M_GetArgsSize(const M_OP opcode)
{
    switch (opcode) {
    case M_OP_WAIT:
    case M_OP_WAIT_PAGE:
    case M_OP_TEXT_COLOR:
    case M_OP_FADE_IN:
    case M_OP_FADE_OUT:
        return 4;
    case M_OP_LOAD_ANM:
        return 5;
    case M_OP_SPRITE:
    case M_OP_SPRITE_NORMAL:
    case M_OP_SPRITE_HARD:
    case M_OP_SPRITE_LUNATIC:
        return 12;
    case M_OP_TEXT:
    case M_OP_MUSIC:
    case M_OP_NEXT_SCRIPT:
        return 1;
    default:
        return 0;
    }
}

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

static bool M_InRange(const int32_t value, const int32_t count)
{
    return value >= 0 && value < count;
}

static RESULT M_CheckArgs(const M_INSTR *const instr)
{
    const int32_t first = instr->args[0];
    const int32_t second = instr->args[1];
    switch (instr->opcode) {
    case M_OP_LOAD_ANM:
        FAIL_IF(!M_InRange(first, M_SLOT_COUNT), "slot %d", first);
        return OK;
    case M_OP_SPRITE:
    case M_OP_SPRITE_NORMAL:
    case M_OP_SPRITE_HARD:
    case M_OP_SPRITE_LUNATIC:
        FAIL_IF(!M_InRange(first, M_SPRITE_COUNT), "sprite %d", first);
        FAIL_IF(!M_InRange(second, M_SLOT_COUNT), "slot %d", second);
        return OK;
    default:
        return OK;
    }
}

static RESULT M_ReadInstr(READER *const reader, M_INSTR *const instr)
{
    const size_t start = Reader_Tell(reader);
    instr->time = Reader_ReadU16(reader);
    const uint8_t opcode = Reader_ReadU8(reader);
    const size_t size = Reader_ReadU8(reader);
    FAIL_IF(
        Reader_Failed(reader) || size > Reader_Remaining(reader),
        "the instruction at 0x%zx runs past the file", start);
    instr->opcode = (M_OP)opcode;
    FAIL_IF(
        size < M_GetArgsSize(instr->opcode),
        "the instruction at 0x%zx has %zu bytes of arguments", start, size);
    uint8_t args[UINT8_MAX] = {};
    Reader_ReadBytes(reader, args, size);
    const size_t ints = MIN(size / sizeof(int32_t), (size_t)M_ARG_COUNT);
    for (size_t i = 0; i < ints; i++) {
        const uint8_t *const word = args + i * sizeof(int32_t);
        instr->args[i] =
            (int32_t)((uint32_t)word[0] | (uint32_t)word[1] << 8
                      | (uint32_t)word[2] << 16 | (uint32_t)word[3] << 24);
    }
    switch (instr->opcode) {
    case M_OP_TEXT:
        MUST(M_ReadText(args, size, true, &instr->text), "0x%zx", start);
        break;
    case M_OP_LOAD_ANM: {
        const uint8_t *const path = args + sizeof(int32_t);
        const size_t path_size = size - sizeof(int32_t);
        MUST(M_ReadText(path, path_size, false, &instr->text), "0x%zx", start);
        break;
    }
    case M_OP_MUSIC:
    case M_OP_NEXT_SCRIPT:
        MUST(M_ReadText(args, size, false, &instr->text), "0x%zx", start);
        break;
    default:
        break;
    }
    MUST(M_CheckArgs(instr), "the instruction at 0x%zx", start);
    return OK;
}

static RESULT M_Read(READER *const reader, M_SCRIPT *const out)
{
    const uint32_t count = Reader_ReadU32(reader);
    FAIL_IF(
        Reader_Failed(reader) || count == 0
            || (size_t)count > Reader_Remaining(reader) / M_ENTRY_SIZE,
        "invalid ending script table");
    const size_t header_size = M_HEADER_SIZE + (size_t)count * M_ENTRY_SIZE;
    uint32_t first = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t offset = Reader_ReadU32(reader);
        Reader_ReadU32(reader);
        FAIL_IF(
            (size_t)offset < header_size
                || (size_t)offset >= Reader_Size(reader),
            "ending script %u starts outside the instruction area", i);
        if (i == 0) {
            first = offset;
        }
    }
    MUST(Reader_Result(reader));
    Reader_Seek(reader, first);
    M_INSTRS instrs;
    Array_Create(&instrs, &g_HeapAllocator);
    RESULT result = OK;
    bool ended = false;
    while (!ended && IS_OK(result)) {
        M_INSTR instr = {};
        result = M_ReadInstr(reader, &instr);
        if (!IS_OK(result)) {
            Mem_Free(instr.text);
            result = Result_Prefix(result, "instruction %d", instrs.count);
            break;
        }
        Array_Append(&instrs, instr);
        ended = instr.opcode == M_OP_END;
    }
    *out = (M_SCRIPT) { .instrs = instrs.items, .count = instrs.count };
    return result;
}

static void M_FreeScript(M_SCRIPT *const script)
{
    for (int32_t i = 0; i < script->count; i++) {
        Mem_Free(script->instrs[i].text);
    }
    Mem_Free(script->instrs);
    memset(script, 0, sizeof(*script));
}

static RESULT M_LoadFile(const char *const path, M_SCRIPT *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = M_Read(&reader, out);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        M_FreeScript(out);
    }
    MUST(result, "%s", path);
    return OK;
}

static void M_SetLine(
    const int32_t line, const uint32_t color, const char *const text)
{
    ANM_VM *const vm = Anm_Find(m_Ending.lines[line]);
    if (vm == nullptr) {
        m_Ending.lines[line] = 0;
        return;
    }
    Result_Log(
        Anm_RenderText(
            vm, ANM_TEXT_LEFT, 0, color, 0, ANM_TEXT_GOTHIC, 0, text),
        LOG_LEVEL_WARNING);
}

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

static bool M_Wait(const M_INSTR *const instr)
{
    M_ENDING *const ending = &m_Ending;
    if (ending->wait.current <= 0) {
        FrameTimer_Set(&ending->wait, instr->args[0]);
    }
    FrameTimer_Advance(&ending->wait, -1.0f, GameTime_GetSpeed());
    if (instr->opcode == M_OP_WAIT && instr->args[0] < 0) {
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

static void M_ShowSprite(const M_INSTR *const instr)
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

static RESULT M_StartStaffRoll(const char *const path)
{
    M_ENDING *const ending = &m_Ending;
    for (int32_t i = 0; i < M_LINE_COUNT; i++) {
        Anm_Remove(&ending->lines[i]);
    }
    M_SCRIPT script;
    MUST(M_LoadFile(path, &script));
    M_FreeScript(&ending->script);
    ending->script = script;
    ending->pc = 0;
    FrameTimer_Reset(&ending->elapsed);
    FrameTimer_Reset(&ending->timer);
    FrameTimer_Reset(&ending->wait);
    ending->color = M_DEFAULT_COLOR;
    ending->line = 0;
    ending->skippable = false;
    ending->staff_roll = true;
    memset(ending->sprites, 0, sizeof(ending->sprites));
    return OK;
}

static M_STEP M_Run(void)
{
    M_ENDING *const ending = &m_Ending;
    ending->loading = false;
    const bool skip = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
    if (ending->seen && !ending->staff_roll && ending->skippable && skip) {
        const int32_t time = ending->script.instrs[ending->pc].time;
        FrameTimer_Set(&ending->timer, time);
    }
    while (ending->timer.current >= ending->script.instrs[ending->pc].time) {
        const M_INSTR *const instr = &ending->script.instrs[ending->pc];
        const int32_t difficulty = g_Session->run.difficulty;
        switch (instr->opcode) {
        case M_OP_END:
            return M_STEP_END;
        case M_OP_TEXT:
            M_AddLine(instr->text);
            break;
        case M_OP_CLEAR_TEXT:
            for (int32_t i = 0; i < M_LINE_COUNT; i++) {
                Anm_Interrupt(ending->lines[i], M_HIDE_INTERRUPT);
            }
            break;
        case M_OP_WAIT:
            if (M_Wait(instr)) {
                return M_STEP_WAIT;
            }
            break;
        case M_OP_WAIT_PAGE:
            if (M_Wait(instr)) {
                return M_STEP_WAIT;
            }
            ending->line = 0;
            ScreenEffect_Freeze(false);
            break;
        case M_OP_LOAD_ANM: {
            const int32_t slot = M_FIRST_SLOT + instr->args[0];
            Ascii_StartLoadingSprite(
                M_LOADING_SCRIPT, (VEC3) { 480.0f, 392.0f, 0.0f });
            Anm_Free(slot);
            const RESULT loaded = Anm_LoadCached(slot, instr->text);
            if (!Result_Log(loaded, LOG_LEVEL_ERROR)) {
                return M_STEP_END;
            }
            Ascii_StopLoadingSprite();
            ending->pc++;
            ending->loading = true;
            return M_STEP_WAIT;
        }
        case M_OP_SPRITE:
            M_ShowSprite(instr);
            break;
        case M_OP_SPRITE_NORMAL:
        case M_OP_SPRITE_HARD:
        case M_OP_SPRITE_LUNATIC: {
            const int32_t on =
                DIFFICULTY_NORMAL + (instr->opcode - M_OP_SPRITE_NORMAL);
            if (difficulty == on) {
                M_ShowSprite(instr);
            }
            break;
        }
        case M_OP_TEXT_COLOR:
            ending->color = (uint32_t)instr->args[0];
            break;
        case M_OP_MUSIC:
            M_PlayMusic(instr->text);
            break;
        case M_OP_FADE_OUT_MUSIC:
            Sound_FadeOutMusic(M_MUSIC_FADE_SECONDS);
            ending->skippable = false;
            break;
        case M_OP_NEXT_SCRIPT:
            if (!Result_Log(M_StartStaffRoll(instr->text), LOG_LEVEL_ERROR)) {
                return M_STEP_END;
            }
            continue;
        case M_OP_FADE_IN:
            ScreenEffect_FadeIn(M_FADE_PRIORITY, instr->args[0], 0);
            break;
        case M_OP_FADE_OUT:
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
    FrameTimer_Tick(&ending->elapsed, GameTime_GetSpeed());
    ending->frames++;
    const bool skip = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
    if (!ending->loading && ending->staff_roll && ending->any_cleared && skip
        && ending->frames % M_FAST_RUNS != 0) {
        return CHAIN_RESTART;
    }
    return CHAIN_CONTINUE;
}

static int32_t M_Choose(M_ENDING *const ending)
{
    const int32_t character = g_Session->run.character;
    const int32_t partner = g_Session->run.partner;
    const bool good = g_Session->player.continues == 0;
    ending->any_cleared = Progress_HasSeenGoodEnding();
    ending->seen = Progress_MarkEnding(
        character, partner, g_Session->run.difficulty, good);
    const int32_t shot = character * PARTNER_COUNT + partner;
    return good ? shot + CHARACTER_COUNT * PARTNER_COUNT : shot;
}

static RESULT M_Begin(const SCENE from)
{
    M_ENDING *const ending = &m_Ending;
    memset(ending, 0, sizeof(*ending));
    ending->skippable = true;
    ending->color = M_DEFAULT_COLOR;
    FrameTimer_Reset(&ending->elapsed);
    FrameTimer_Reset(&ending->timer);
    FrameTimer_Reset(&ending->wait);
    Ascii_HideFrameRate(true);
    Ascii_StartLoadingSprite(M_LOADING_SCRIPT, (VEC3) { 480.0f, 392.0f, 0.0f });
    const int32_t number = M_Choose(ending);
    const RESULT result = M_LoadFile(m_EndingPaths[number], &ending->script);
    if (!IS_OK(result)) {
        ending->ended = true;
        Ascii_StopLoadingSprite();
        Ascii_HideFrameRate(false);
        return result;
    }
    const ANM_FILE *const text = Anm_GetFile(M_TEXT_SLOT);
    if (text == nullptr
        || text->script_count < M_FIRST_LINE_SCRIPT + M_LINE_COUNT) {
        M_FreeScript(&ending->script);
        ending->ended = true;
        Ascii_StopLoadingSprite();
        Ascii_HideFrameRate(false);
        return FAIL("ending text animations are unavailable");
    }
    for (int32_t i = 0; i < M_LINE_COUNT; i++) {
        const int32_t script = M_FIRST_LINE_SCRIPT + i;
        ending->lines[i] =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, script, M_LAYER);
        ANM_VM *const vm = Anm_Find(ending->lines[i]);
        if (vm == nullptr) {
            for (int32_t line = 0; line < M_LINE_COUNT; line++) {
                Anm_Remove(&ending->lines[line]);
            }
            M_FreeScript(&ending->script);
            ending->ended = true;
            Ascii_StopLoadingSprite();
            Ascii_HideFrameRate(false);
            return FAIL("ending text animation %d is unavailable", script);
        }
        vm->font_width = 16;
        vm->font_height = 16;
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
    M_FreeScript(&ending->script);
    ScreenEffect_Freeze(false);
    Ascii_StopLoadingSprite();
    Ascii_HideFrameRate(false);
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
