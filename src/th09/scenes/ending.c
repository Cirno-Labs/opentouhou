#include "th09/scenes/ending.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/scene.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/chain.h"
#include "stg/timer.h"

#include <string.h>

#define M_CALC_PRIORITY 5
#define M_DRAW_PRIORITY 4
#define M_FIRST_STAFF 0x900
#define M_FIRST_TEXT_SCRIPT 0x70e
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

const char *const g_EndingPaths[ENDING_COUNT] = {
    "end00.end", "end01.end", "end02.end", "end03.end", "end04.end",
    "end05.end", "end06.end", "end07.end", "end08.end", "end09.end",
    "end10.end", "end11.end", "end12.end", "end13.end",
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
        Ending_LoadScript(data, size, out);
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

static bool M_SkipHeld(void)
{
    return (g_Buttons[SIDE_SHARED].word & BUTTONS_MASK_skip) != 0;
}

static bool M_SkipPressed(const M_ENDING *const ending)
{
    return Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)
        || (ending->can_skip && M_SkipHeld());
}

// Zeroes the script numbers, as the original's "@R" does; the scripts run
// on.
static void M_ClearScripts(M_ENDING *const ending)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        ending->sprites[i].script_index = 0;
    }
}

// Steps the fade. Fades in clear themselves when they end; fades out keep
// their last color.
static void M_StepFade(M_ENDING *const ending)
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
}

// Starts a fade over half the frames that the script gives, and takes its
// first step.
static void M_StartFade(M_ENDING *const ending, const M_FADE type)
{
    ending->cursor++;
    ending->fade_type = type;
    ending->fade_timer = 0;
    ending->fade_duration = M_ReadInt(ending) / 2;
    M_StepFade(ending);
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
        Anm_RenderText(vm, ending->text_color, 0, "%s", text);
    Result_Log(rendered, LOG_LEVEL_WARNING);
    vm->pending_interrupt = 1;
}

// Loads the staff sprites and the script at path, then zeroes the script
// numbers, as the original's "@F" goes on into "@R". The command's line
// skip then skips the loaded script's first line. Returns false when the
// script fails to load.
static bool M_LoadStaff(M_ENDING *const ending, const char *const path)
{
    Anm_Free(ANM_SLOT_STAFF);
    const RESULT staff = Anm_Load(ANM_SLOT_STAFF, "staff01.anm", M_FIRST_STAFF);
    Result_Log(staff, LOG_LEVEL_WARNING);
    if (!Result_Log(M_Load(ending, path), LOG_LEVEL_ERROR)) {
        return false;
    }
    M_ClearScripts(ending);
    return true;
}

// Stops the music and plays the piece with id, as the original's "@m"
// does with the byte after the letter.
static void M_PlayMusic(const int32_t id)
{
    Sound_StopMusic();
    Menu_PlayMusic(id);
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
        if (!M_LoadStaff(ending, path)) {
            return false;
        }
        break;
    case 'R':
        M_ClearScripts(ending);
        break;
    case 'm':
        M_PlayMusic((int8_t)M_ByteAt(ending, ending->cursor + 1));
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
    const bool fast = (g_Buttons[SIDE_SHARED].word & BUTTONS_MASK_ok) != 0;
    const int32_t delay = fast ? ending->line_delay_fast : ending->line_delay;
    Timer_Set(&ending->line_timer, delay);
    ending->line_min_frames = ending->line_delay_fast;
    ending->line++;
}

// Runs the script until it waits, as the original's RunScript does. The
// fade steps first, on every run.
static M_STEP M_RunScript(M_ENDING *const ending)
{
    M_StepFade(ending);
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
        if (!ending->can_skip || !M_SkipHeld() || run >= M_EXTRA_RUNS) {
            return CHAIN_CONTINUE;
        }
    }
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
    if ((ending->fade_color & 0xff000000) != 0) {
        Anm_DrawRect((GFX_RECT) { 0, 0, 640, 480 }, ending->fade_color);
    }
}

// Returns how many of the characters from CHARACTER_REIMU to last have a
// story clear.
static int32_t M_CountCleared(const int32_t last)
{
    int32_t count = 0;
    for (int32_t character = CHARACTER_REIMU; character <= last; character++) {
        if (Progress_HasCleared(character)) {
            count++;
        }
    }
    return count;
}

// Opens character in the story once a story met it as an opponent.
static void M_OpenStoryIfMet(const int32_t character)
{
    if (Progress_GetClears(character, PLAY_STATS_MATCHES_MET) != 0) {
        Progress_OpenStory(character);
    }
}

// Opens the characters that the story clears earn, as the original's
// ending does.
static void M_OpenCharacters(void)
{
    if (M_CountCleared(CHARACTER_REISEN) >= 2) {
        M_OpenStoryIfMet(CHARACTER_CIRNO);
        M_OpenStoryIfMet(CHARACTER_MYSTIA);
    }
    const int32_t cleared = M_CountCleared(CHARACTER_TEWI);
    if (cleared >= 4) {
        M_OpenStoryIfMet(CHARACTER_LYRICA);
        M_OpenStoryIfMet(CHARACTER_TEWI);
    }
    if (cleared >= 9) {
        M_OpenStoryIfMet(CHARACTER_AYA);
        M_OpenStoryIfMet(CHARACTER_YUUKA);
        M_OpenStoryIfMet(CHARACTER_MEDICINE);
    }
    if (M_CountCleared(CHARACTER_MEDICINE) >= 12) {
        Progress_OpenExtra(CHARACTER_KOMACHI);
    }
    if (Progress_HasCleared(CHARACTER_KOMACHI)) {
        Progress_OpenExtra(CHARACTER_EIKI);
    }
    if (Progress_HasCleared(CHARACTER_EIKI)) {
        for (int32_t character = CHARACTER_REIMU; character <= CHARACTER_EIKI;
             character++) {
            Progress_OpenStory(character);
            Progress_OpenExtra(character);
        }
        Progress_OpenVersus(CHARACTER_MERLIN);
        Progress_OpenVersus(CHARACTER_LUNASA);
    }
}

// Counts P1's clear in the story and the Extra story, then opens what the
// clears earn.
static void M_Record(void)
{
    const SESSION_MODE mode = g_Session->run.mode;
    if (mode == SESSION_MODE_STORY || mode == SESSION_MODE_EXTRA) {
        const int32_t character = g_Session->run.characters[SIDE_P1];
        Progress_CountClear(character, g_Session->run.difficulty);
    }
    M_OpenCharacters();
}

static RESULT M_Begin(const SCENE from)
{
    M_ENDING *const ending = &m_Ending;
    Ending_FreeScript(&ending->script);
    memset(ending, 0, sizeof(*ending));
    ending->line_delay = 8;
    // ascii: hides the frame rate until the ending ends.
    for (int32_t i = 0; i < M_SHOWN_SPRITES; i++) {
        ANM_VM *const vm = &ending->sprites[i];
        Anm_StartScriptAtOrigin(vm, M_FIRST_TEXT_SCRIPT + i);
        vm->pos = (VEC3) { 64.0f, (float)i * 16.0f + 400.0f, 0.0f };
    }
    M_Record();
    ending->can_skip = true;
    const int32_t character = g_Session->run.characters[SIDE_P1];
    ASSERT(character >= 0 && character < ENDING_COUNT);
    MUST(M_Load(ending, g_EndingPaths[character]));
    // screen_effect: ends the white fade-out of the last dialogue, which
    // the original keeps in g_Unknown4a7c80.
    return OK;
}

static void M_End(const SCENE to)
{
    M_ENDING *const ending = &m_Ending;
    Anm_Free(ANM_SLOT_STAFF);
    Scene_Notify(SCENE_EVENT_SCORE_ENTRY);
    Anm_FreeSurface(0);
    Ending_FreeScript(&ending->script);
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
