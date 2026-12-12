#include "th08/scenes/ending.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/data.h"
#include "th08/progress.h"
#include "th08/scene.h"
#include "th08/session.h"
#include "th08/sound.h"

#include "core/base/arena.h"
#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/json.h"
#include "core/vfs.h"
#include "stg/chain.h"
#include "stg/script_diff.h"
#include "stg/timer.h"

#include <string.h>

#define M_DIFF_ARENA_CAPACITY (16 * 1024 * 1024)

#define M_CALC_PRIORITY 5
#define M_DRAW_PRIORITY 4
#define M_STAFF_SLOT 0x18
#define M_FIRST_STAFF 0x900
#define M_FIRST_TEXT_SCRIPT 0x712
#define M_SPRITE_COUNT 0x10
#define M_SHOWN_SPRITES 0xf
#define M_EXTRA_RUNS 8
#define M_PATH_SIZE 0x100

typedef enum {
    M_FADE_NONE = 0,
    M_FADE_IN_BLACK = 1,
    M_FADE_OUT_BLACK = 2,
    M_FADE_IN_WHITE = 3,
    M_FADE_OUT_WHITE = 4,
} M_FADE;

typedef enum {
    M_STEP_WAIT,
    M_STEP_END,
} M_STEP;

typedef struct {
    float scroll_x;
    float scroll_y;
    float scroll_speed;
    ANM_VM sprites[M_SPRITE_COUNT];
    ENDING_SCRIPT script;
    bool can_skip;
    // What can_skip becomes when "@F" loads the next script.
    bool next_can_skip;
    TIMER timer;
    TIMER line_timer;
    TIMER wait_timer;
    int32_t wait_min_frames;
    int32_t line_min_frames;
    int32_t line_delay;
    int32_t line_delay_fast;
    int32_t line;
    uint32_t text_color;
    uint32_t fade_color;
    int32_t fade_timer;
    int32_t fade_duration;
    M_FADE fade_type;
    size_t cursor;
} M_ENDING;

const char *const g_EndingBadPaths[SHOT_TYPE_COUNT] = {
    "end00a.end", "end01a.end", "end02a.end", "end03a.end",
    "end00a.end", "end00a.end", "end01a.end", "end01a.end",
    "end02a.end", "end02a.end", "end03a.end", "end03a.end",
};

const char *const g_EndingFinalAPaths[SHOT_TYPE_COUNT] = {
    "end00b.end", "end01b.end", "end02b.end", "end03b.end",
    "end00b.end", "end00b.end", "end01b.end", "end01b.end",
    "end02b.end", "end02b.end", "end03b.end", "end03b.end",
};

const char *const g_EndingFinalBPaths[SHOT_TYPE_COUNT] = {
    "end00c.end", "end01c.end", "end02c.end", "end03c.end",
    "end00c.end", "end00c.end", "end01c.end", "end01c.end",
    "end02c.end", "end02c.end", "end03c.end", "end03c.end",
};

static M_ENDING m_Ending;

// Returns the number of bytes before the first NUL, at most size.
static size_t M_Length(const uint8_t *const bytes, const size_t size)
{
    size_t length = 0;
    while (length < size && bytes[length] != 0) {
        length++;
    }
    return length;
}

static char *M_Decode(const uint8_t *const bytes, const size_t size)
{
    char *utf8 = nullptr;
    const char *const text = (const char *)bytes;
    if (Result_Ignore(Cp932_DecodeText(text, M_Length(bytes, size), &utf8))) {
        return utf8;
    }
    LOG_WARNING("Dropped an ending text that does not convert");
    return Mem_AllocZ(1);
}

static bool M_IsBreak(const uint8_t c)
{
    return c == '\n' || c == '\r';
}

static bool M_StartsLine(const ENDING_SCRIPT *const script, const size_t at)
{
    return at == 0 || script->data[at - 1] == '\0'
        || M_IsBreak(script->data[at - 1]);
}

static void M_ConvertLines(ENDING_SCRIPT *const script)
{
    script->lines = Mem_AllocArrZ(script->size + 1, sizeof(char *));
    for (size_t start = 0; start < script->size; start++) {
        const uint8_t c = script->data[start];
        if (!M_StartsLine(script, start) || c == '@' || c == '\0'
            || M_IsBreak(c)) {
            continue;
        }
        size_t end = start;
        while (end < script->size && script->data[end] != '\0'
               && !M_IsBreak(script->data[end])) {
            end++;
        }
        script->lines[start] = M_Decode(&script->data[start], end - start);
    }
}

static RESULT M_LoadScript(const char *const path, ENDING_SCRIPT *const out)
{
    *out = (ENDING_SCRIPT) {};
    READER reader;
    MUST(
        Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader),
        "the ending cannot be read");
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    if (IS_OK(result)) {
        ARENA arena;
        Arena_Create(&arena, "ending jdiff", M_DIFF_ARENA_CAPACITY);
        const JSON_VALUE *const diff =
            Data_LoadDiff(path, Arena_Allocator(&arena));
        if (diff != nullptr) {
            size_t patched_size = 0;
            uint8_t *const patched =
                ScriptDiff_ApplyEnd(data, size, diff, &patched_size);
            Ending_LoadScript(patched, patched_size, out);
            Mem_Free(patched);
        } else {
            Ending_LoadScript(data, size, out);
        }
        Arena_Free(&arena);
    }
    if (data != nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    MUST(result, "%s", path);
    return OK;
}

static uint8_t M_ByteAt(const M_ENDING *const ending, const size_t offset)
{
    return offset < ending->script.size ? ending->script.data[offset] : 0;
}

static uint8_t M_Current(const M_ENDING *const ending)
{
    return M_ByteAt(ending, ending->cursor);
}

static RESULT M_Load(M_ENDING *const ending, const char *const path)
{
    ENDING_SCRIPT script;
    MUST(M_LoadScript(path, &script));
    Ending_FreeScript(&ending->script);
    ending->script = script;
    ending->cursor = 0;
    ending->line_delay = 8;
    Timer_Set(&ending->line_timer, 0);
    Timer_Set(&ending->timer, 0);
    return OK;
}

// Reads a number as atoi does, then moves past it and the NULs after it.
static int32_t M_ReadInt(M_ENDING *const ending)
{
    size_t at = ending->cursor;
    while (M_ByteAt(ending, at) == ' '
           || (M_ByteAt(ending, at) >= '\t' && M_ByteAt(ending, at) <= '\r')) {
        at++;
    }
    bool negative = false;
    if (M_ByteAt(ending, at) == '-' || M_ByteAt(ending, at) == '+') {
        negative = M_ByteAt(ending, at) == '-';
        at++;
    }
    int64_t value = 0;
    while (M_ByteAt(ending, at) >= '0' && M_ByteAt(ending, at) <= '9'
           && value < INT32_MAX) {
        value = value * 10 + (M_ByteAt(ending, at) - '0');
        at++;
    }
    while (ending->cursor < ending->script.size && M_Current(ending) != '\0') {
        ending->cursor++;
    }
    while (ending->cursor < ending->script.size && M_Current(ending) == '\0') {
        ending->cursor++;
    }
    return (int32_t)(negative ? -value : value);
}

// Copies the NUL-ended path at offset into out.
static void M_ReadPath(
    const M_ENDING *const ending, const size_t offset, char out[M_PATH_SIZE])
{
    size_t length = 0;
    while (length < M_PATH_SIZE - 1 && M_ByteAt(ending, offset + length) != 0) {
        out[length] = (char)M_ByteAt(ending, offset + length);
        length++;
    }
    out[length] = '\0';
}

static void M_SkipLine(M_ENDING *const ending)
{
    while (ending->cursor < ending->script.size
           && !M_IsBreak(M_Current(ending))) {
        ending->cursor++;
    }
    while (ending->cursor < ending->script.size
           && M_IsBreak(M_Current(ending))) {
        ending->cursor++;
    }
}

static bool M_SkipPressed(const M_ENDING *const ending)
{
    return Buttons_IsPressed(BUTTONS_MASK_ok)
        || (ending->can_skip && (g_Buttons->word & BUTTONS_MASK_skip) != 0);
}

// Zeroes the script numbers, as the original's "@R" does; the scripts run
// on.
static void M_ClearScripts(M_ENDING *const ending)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        ending->sprites[i].script_index = 0;
    }
}

static void M_StartFade(M_ENDING *const ending, const M_FADE type)
{
    ending->cursor++;
    ending->fade_type = type;
    ending->fade_timer = 0;
    ending->fade_duration = M_ReadInt(ending);
}

// Shows the whole text line at start on sprites[ending->line], as the
// original's RenderText + SetPendingInterrupt(1) pair does.
static void M_ShowLine(M_ENDING *const ending, const size_t start)
{
    if (ending->line < 0 || ending->line >= M_SPRITE_COUNT) {
        return;
    }
    ANM_VM *const vm = &ending->sprites[ending->line];
    const char *const line = Ending_GetScriptLine(&ending->script, start);
    const char *const text = line != nullptr ? line : "";
    const RESULT rendered =
        Anm_RenderText(vm, ending->text_color, COLOR_WHITE, "%s", text);
    Result_Log(rendered, LOG_LEVEL_WARNING);
    vm->pending_interrupt = 1;
}

// Runs the command after an '@'. Returns false when the script ends, and
// sets *wait when the script waits.
static bool M_RunCommand(M_ENDING *const ending, bool *const wait)
{
    char path[M_PATH_SIZE];
    ending->cursor++;
    switch (M_Current(ending)) {
    case 'b':
        M_ReadPath(ending, ending->cursor + 1, path);
        if (!Result_Log(Anm_LoadSurface(0, path), LOG_LEVEL_ERROR)) {
            return false;
        }
        break;
    case 'a': {
        ending->cursor++;
        const int32_t index = M_ReadInt(ending);
        const int32_t script = M_ReadInt(ending);
        const int32_t sprite = M_ReadInt(ending);
        if (index >= 0 && index < M_SPRITE_COUNT) {
            ANM_VM *const vm = &ending->sprites[index];
            Anm_StartScriptAtOrigin(vm, script + M_FIRST_STAFF);
            Anm_SetSprite(vm, sprite + M_FIRST_STAFF);
        }
        break;
    }
    case 'V': {
        ending->cursor++;
        const int32_t pixels = M_ReadInt(ending);
        const int32_t frames = M_ReadInt(ending);
        ending->scroll_speed = (float)pixels / (float)frames;
        break;
    }
    case 'v':
        ending->cursor++;
        ending->scroll_y = (float)M_ReadInt(ending);
        break;
    case 'F':
        M_ReadPath(ending, ending->cursor + 1, path);
        if (!Result_Log(M_Load(ending, path), LOG_LEVEL_ERROR)) {
            return false;
        }
        ending->can_skip = ending->next_can_skip;
        M_ClearScripts(ending);
        break;
    case 'R':
        M_ClearScripts(ending);
        break;
    case 'm':
        M_ReadPath(ending, ending->cursor + 1, path);
        Sound_PlayMusic(path);
        break;
    case 'M':
        ending->cursor++;
        Sound_FadeOutMusic((float)M_ReadInt(ending));
        break;
    case 's':
        ending->cursor++;
        ending->line_delay = M_ReadInt(ending);
        ending->line_delay_fast = M_ReadInt(ending);
        break;
    case 'c':
        ending->cursor++;
        ending->text_color = (uint32_t)M_ReadInt(ending);
        break;
    case 'r':
        ending->cursor++;
        Timer_Set(&ending->wait_timer, M_ReadInt(ending));
        ending->wait_min_frames = M_ReadInt(ending);
        Timer_Set(&ending->line_timer, 0);
        ending->line_min_frames = 0;
        M_SkipLine(ending);
        *wait = true;
        return true;
    case 'w':
        ending->cursor++;
        Timer_Set(&ending->line_timer, M_ReadInt(ending));
        ending->line_min_frames = M_ReadInt(ending);
        M_SkipLine(ending);
        *wait = true;
        return true;
    case '0':
        M_StartFade(ending, M_FADE_IN_BLACK);
        break;
    case '1':
        M_StartFade(ending, M_FADE_OUT_BLACK);
        break;
    case '2':
        M_StartFade(ending, M_FADE_IN_WHITE);
        break;
    case '3':
        M_StartFade(ending, M_FADE_OUT_WHITE);
        break;
    case 'z':
        return false;
    default:
        break;
    }
    M_SkipLine(ending);
    return true;
}

// Ends the text line: shows it, then starts the wait after it. Without the
// OK button held, the minimum of the wait is the fast delay, where th07's
// is the delay.
static void M_EndLine(
    M_ENDING *const ending, const size_t start, const bool had_text)
{
    if (had_text) {
        M_ShowLine(ending, start);
    }
    while (ending->cursor < ending->script.size
           && (M_Current(ending) == '\n' || M_Current(ending) == '\0'
               || M_Current(ending) == '\r')) {
        ending->cursor++;
    }
    const bool fast = (g_Buttons->word & BUTTONS_MASK_ok) != 0;
    const int32_t delay = fast ? ending->line_delay_fast : ending->line_delay;
    Timer_Set(&ending->line_timer, delay);
    ending->line_min_frames = ending->line_delay_fast;
    ending->line++;
}

// Runs the script until it waits, as the original's RunScript does.
static M_STEP M_RunScript(M_ENDING *const ending)
{
    if (ending->wait_timer.current > 0) {
        ending->wait_timer.current -= 1;
        if (ending->wait_min_frames != 0) {
            ending->wait_min_frames--;
        } else if (M_SkipPressed(ending)) {
            Timer_Set(&ending->wait_timer, 0);
        }
        if (ending->wait_timer.current > 0) {
            goto done;
        }
        for (int32_t i = 0; i < M_SHOWN_SPRITES; i++) {
            ending->sprites[i].pending_interrupt = 2;
        }
        ending->line = 0;
    }
    if (ending->line_timer.current > 0) {
        ending->line_timer.current -= 1;
        if (ending->line_min_frames != 0) {
            ending->line_min_frames--;
        } else if (M_SkipPressed(ending)) {
            Timer_Set(&ending->line_timer, 0);
        }
        goto done;
    }
    {
        size_t start = ending->cursor;
        bool had_text = false;
        while (true) {
            if (ending->cursor >= ending->script.size) {
                return M_STEP_END;
            }
            const uint8_t c = M_Current(ending);
            if (c == '@') {
                bool wait = false;
                if (!M_RunCommand(ending, &wait)) {
                    return M_STEP_END;
                }
                if (wait) {
                    goto done;
                }
                start = ending->cursor;
                had_text = false;
                continue;
            }
            if (c == '\0' || M_IsBreak(c)) {
                M_EndLine(ending, start, had_text);
                goto done;
            }
            had_text = true;
            ending->cursor += 2;
        }
    }
done:
    Timer_Tick(&ending->timer);
    ending->scroll_y -= ending->scroll_speed;
    if (ending->scroll_y <= 0.0f) {
        ending->scroll_y = 0.0f;
        ending->scroll_speed = 0.0f;
    }
    return M_STEP_WAIT;
}

static CHAIN_STATUS M_Update(void)
{
    M_ENDING *const ending = &m_Ending;
    for (int32_t run = 0;; run++) {
        if (M_RunScript(ending) == M_STEP_END) {
            return CHAIN_REMOVE;
        }
        for (int32_t i = 0; i < M_SHOWN_SPRITES; i++) {
            Anm_Step(&ending->sprites[i]);
        }
        const bool skip = (g_Buttons->word & BUTTONS_MASK_skip) != 0;
        if (!ending->can_skip || !skip || run >= M_EXTRA_RUNS) {
            return CHAIN_CONTINUE;
        }
    }
}

// Steps the fade and returns its color. Fades in clear themselves when
// they end; fades out keep their last color.
static uint32_t M_StepFade(M_ENDING *const ending)
{
    const bool done = ending->fade_timer >= ending->fade_duration;
    int32_t alpha = 0;
    if (!done && ending->fade_type != M_FADE_NONE) {
        alpha = ending->fade_timer * 0xff / ending->fade_duration;
    }
    const bool white = ending->fade_type == M_FADE_IN_WHITE
        || ending->fade_type == M_FADE_OUT_WHITE;
    const uint32_t rgb = white ? (COLOR_WHITE & 0xffffff) : 0;
    switch (ending->fade_type) {
    case M_FADE_IN_BLACK:
    case M_FADE_IN_WHITE:
        if (done) {
            ending->fade_type = M_FADE_NONE;
            ending->fade_color = 0;
            break;
        }
        ending->fade_color = (uint32_t)(0xff - alpha) << 24 | rgb;
        ending->fade_timer++;
        break;
    case M_FADE_OUT_BLACK:
    case M_FADE_OUT_WHITE:
        if (done) {
            ending->fade_color = 0xff000000 | rgb;
            break;
        }
        ending->fade_color = (uint32_t)alpha << 24 | rgb;
        ending->fade_timer++;
        break;
    case M_FADE_NONE:
        ending->fade_color = 0;
        break;
    }
    return ending->fade_color;
}

static void M_Draw(void)
{
    M_ENDING *const ending = &m_Ending;
    const GFX_RECT background = {
        (int32_t)ending->scroll_x,
        (int32_t)ending->scroll_y,
        640,
        480,
    };
    Anm_CopySurfaceRectToBackBuffer(0, 0, 0, background);
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    for (int32_t i = 0; i < M_SHOWN_SPRITES; i++) {
        draw.part = (uint32_t)i;
        Anm_Draw(&ending->sprites[i], &draw);
    }
    const uint32_t color = M_StepFade(ending);
    if ((color & 0xff000000) != 0) {
        Anm_DrawRect((GFX_RECT) { 0, 0, 640, 480 }, color);
    }
}

// Returns the script for the character: the bad ending without a clear,
// else the good ending of the final stage played.
static const char *M_ScriptPath(void)
{
    const int32_t character = g_Session->run.character;
    if (!g_Session->run.game_cleared) {
        return g_EndingBadPaths[character];
    }
    if (g_Session->run.stage != STAGE_6B) {
        return g_EndingFinalAPaths[character];
    }
    return g_EndingFinalBPaths[character];
}

// Records the clear, or takes the bad ending's skip mark, and sets whether
// the ending can be skipped.
static void M_Record(M_ENDING *const ending)
{
    const int32_t character = g_Session->run.character;
    if (!g_Session->run.game_cleared) {
        ending->can_skip = Progress_TakeEndingSkip(character);
        return;
    }
    const int32_t stage = g_Session->run.stage;
    const bool final_b = stage == STAGE_6B;
    ending->next_can_skip = (final_b && Progress_AnyShotHasExtraOpen())
        || (stage == STAGE_6A && Progress_AnyShotHasClearedFinalA());
    const bool continued = g_Session->stats.continues_used != 0;
    const int32_t difficulty = g_Session->run.difficulty;
    ending->can_skip =
        Progress_MarkCleared(character, difficulty, stage, continued);
}

static RESULT M_Begin(const SCENE from)
{
    M_ENDING *const ending = &m_Ending;
    Ending_FreeScript(&ending->script);
    *ending = (M_ENDING) { .line_delay = 8 };
    Timer_Set(&ending->line_timer, 0);
    Timer_Set(&ending->timer, 0);
    Ascii_HideFrameRate(true);
    MUST(Anm_Load(M_STAFF_SLOT, "staff01.anm", M_FIRST_STAFF));
    M_Record(ending);
    for (int32_t i = 0; i < M_SHOWN_SPRITES; i++) {
        ANM_VM *const vm = &ending->sprites[i];
        Anm_StartScriptAtOrigin(vm, M_FIRST_TEXT_SCRIPT + i);
        vm->pos = (VEC3) { 64.0f, (float)i * 16.0f + 400.0f, 0.0f };
    }
    return M_Load(ending, M_ScriptPath());
}

static void M_End(const SCENE to)
{
    M_ENDING *const ending = &m_Ending;
    Anm_Free(M_STAFF_SLOT);
    Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    Anm_FreeSurface(0);
    Ending_FreeScript(&ending->script);
    Ascii_HideFrameRate(false);
}

void Ending_LoadScript(
    const void *const data, const size_t size, ENDING_SCRIPT *const out)
{
    *out = (ENDING_SCRIPT) {
        .data = Mem_Dup(data, size),
        .size = size,
    };
    M_ConvertLines(out);
}

void Ending_FreeScript(ENDING_SCRIPT *const script)
{
    if (script->lines != nullptr) {
        for (size_t i = 0; i < script->size; i++) {
            Mem_Free(script->lines[i]);
        }
    }
    Mem_Free(script->lines);
    Mem_Free(script->data);
    *script = (ENDING_SCRIPT) {};
}

const char *Ending_GetScriptLine(
    const ENDING_SCRIPT *const script, const size_t offset)
{
    return offset < script->size ? script->lines[offset] : nullptr;
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
