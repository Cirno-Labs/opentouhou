#include "th10/hint.h"

#include "th10/anm.h"
#include "th10/player.h"
#include "th10/playfield.h"
#include "th10/session.h"
#include "th10/settings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/chain.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define M_CALC_PRIORITY 25
#define M_LINE_SIZE 4096
// Is text.anm's slot, as th10/ascii loads it.
#define M_TEXT_SLOT 0
#define M_LAYER 0
// Name the first text scripts of the small and the large texts.
#define M_SMALL_SCRIPT 2
#define M_LARGE_SCRIPT 12
#define M_SCALE_FRAMES 8
#define M_FADE_REACH 32.0f
#define M_DEFAULT_TIME 300
#define M_TEXT_COLOR COLOR_ARGB(0x00, 0xff, 0xff, 0xff)
// Describe the tip that a death adds: it comes M_CAUTION_LEAD frames
// before the death's frame.
#define M_CAUTION_TEXT "Caution!"
#define M_CAUTION_LEAD 60
#define M_CAUTION_TIME 90
#define M_CAUTION_COLOR COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_CAUTION_REMAIN 30

typedef struct {
    HINT_TIP *tips;
    int32_t count;
} M_STAGE;

typedef struct {
    M_STAGE stages[HINT_STAGE_COUNT]; // to show
    // Hold hint_auto.txt's tips and the deaths' cautions, which record
    // mode writes back; none of them shows in this run.
    M_STAGE records[HINT_STAGE_COUNT];
    ANM_ID texts[HINT_TEXT_COUNT];
    VEC3 text_pos[HINT_TEXT_COUNT];
    float text_width[HINT_TEXT_COUNT];
    int32_t next_text; // the oldest
    int32_t base;
    int32_t stage_frames;
    int32_t base_frames; // since the base changed
} M_HINT;

static M_HINT m_Hint;
static CHAIN_ELEM m_CalcElem;

// Name the bases a tip waits for, by number.
static const char *const m_BaseNames[] = {
    "start",        "converse_1",   "converse_2",   "converse_3",
    "converse_4",   "converse_5",   "mboss_1",      "mboss_2",
    "mboss_3",      "mboss_4",      "mboss_5",      "mboss_6",
    "mboss_7",      "mboss_8",      "mboss_9",      "mboss_card_1",
    "mboss_card_2", "mboss_card_3", "mboss_card_4", "mboss_card_5",
    "mboss_card_6", "mboss_card_7", "mboss_card_8", "mboss_card_9",
    "boss_1",       "boss_2",       "boss_3",       "boss_4",
    "boss_5",       "boss_6",       "boss_7",       "boss_8",
    "boss_9",       "boss_10",      "boss_11",      "boss_12",
    "boss_13",      "boss_14",      "boss_15",      "boss_16",
    "boss_17",      "boss_18",      "boss_19",      "boss_card_1",
    "boss_card_2",  "boss_card_3",  "boss_card_4",  "boss_card_5",
    "boss_card_6",  "boss_card_7",  "boss_card_8",  "boss_card_9",
    "boss_card_10", "boss_card_12", "boss_card_13", "boss_card_14",
    "boss_card_15", "boss_card_16", "boss_card_17", "boss_card_18",
    "boss_card_19",
};

static const char *const m_AlignNames[] = { "center", "left", "right" };

// Returns the number of name in names, or 0.
static int32_t M_FindName(
    const char *const name, const char *const *const names, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        if (strcmp(name, names[i]) == 0) {
            return i;
        }
    }
    return 0;
}

static bool M_IsSpace(const char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static char *M_Trim(char *text)
{
    while (M_IsSpace(*text)) {
        memmove(text, text + 1, strlen(text));
    }
    for (size_t length = strlen(text); length > 0; length--) {
        if (!M_IsSpace(text[length - 1])) {
            break;
        }
        text[length - 1] = '\0';
    }
    return text;
}

typedef struct {
    const char *cursor;
    const char *end;
    char line[M_LINE_SIZE];
    char key[M_LINE_SIZE];
    char value[M_LINE_SIZE]; // kept from the last line with a colon
} M_PARSER;

// Reads the next line that is not empty without its comment, and splits
// it at its first colon. Returns false at the end of the text.
static bool M_ReadLine(M_PARSER *const parser)
{
    parser->line[0] = '\0';
    while (parser->line[0] == '\0') {
        if (parser->cursor >= parser->end) {
            return false;
        }
        const char *stop = parser->cursor;
        while (stop < parser->end && *stop != '\n' && *stop != '\r') {
            stop++;
        }
        size_t length = (size_t)(stop - parser->cursor);
        if (length >= M_LINE_SIZE - 1) {
            length = M_LINE_SIZE - 1;
        }
        memcpy(parser->line, parser->cursor, length);
        parser->line[length] = '\0';
        parser->cursor = stop;
        while (parser->cursor < parser->end
               && (*parser->cursor == '\n' || *parser->cursor == '\r')) {
            parser->cursor++;
        }
        char *const hash = strchr(parser->line, '#');
        if (hash != nullptr) {
            *hash = '\0';
        }
        M_Trim(parser->line);
    }
    strcpy(parser->key, parser->line);
    char *const colon = strchr(parser->key, ':');
    if (colon != nullptr) {
        strcpy(parser->value, colon + 1);
        *colon = '\0';
        M_Trim(parser->value);
    }
    M_Trim(parser->key);
    return true;
}

static bool M_IsKey(const M_PARSER *const parser, const char *const key)
{
    return strcmp(parser->key, key) == 0;
}

static void M_ReadColor(char *const value, HINT_TIP *const tip)
{
    char *green = strchr(value, ',');
    if (green == nullptr) {
        return;
    }
    *green++ = '\0';
    const uint32_t red = (uint8_t)atol(M_Trim(value));
    char *const blue = strchr(green, ',');
    if (blue == nullptr) {
        return;
    }
    *blue = '\0';
    const uint32_t g = (uint8_t)atol(M_Trim(green));
    const uint32_t b = (uint8_t)atol(M_Trim(blue + 1));
    tip->color = (tip->color & 0xff000000u) | red << 16 | g << 8 | b;
}

// Reads the lines of a Tips entry up to its End.
static void M_ReadTip(M_PARSER *const parser, HINT_TIP *const tip)
{
    while (M_ReadLine(parser)) {
        char *const value = parser->value;
        if (M_IsKey(parser, "Pos")) {
            char *const y = strchr(value, ',');
            if (y != nullptr) {
                *y = '\0';
                tip->pos.x = (float)atol(M_Trim(value));
                tip->pos.y = (float)atol(M_Trim(y + 1));
            }
        } else if (M_IsKey(parser, "Text")) {
            char *const text = strchr(value, '"');
            if (text != nullptr) {
                char *const end = strrchr(text + 1, '"');
                if (end == nullptr) {
                    return;
                }
                *end = '\0';
                strncpy(tip->text, text + 1, HINT_TEXT_SIZE - 1);
            }
        } else if (M_IsKey(parser, "Count")) {
            tip->delay = (int32_t)atol(value);
        } else if (M_IsKey(parser, "Time")) {
            tip->time = (int32_t)atol(value);
        } else if (M_IsKey(parser, "Base")) {
            tip->base = M_FindName(value, m_BaseNames, ARRAY_SIZE(m_BaseNames));
        } else if (M_IsKey(parser, "Align")) {
            tip->align = (HINT_ALIGN)M_FindName(
                value, m_AlignNames, ARRAY_SIZE(m_AlignNames));
        } else if (M_IsKey(parser, "Remain")) {
            tip->remain = (int32_t)atol(value);
        } else if (M_IsKey(parser, "Scale")) {
            tip->scale = fmaxf(-4.0f, fminf((float)atof(value), 4.0f));
        } else if (M_IsKey(parser, "Color")) {
            M_ReadColor(value, tip);
        } else if (M_IsKey(parser, "Alpha")) {
            const uint32_t alpha = (uint8_t)atol(value);
            tip->color = (tip->color & 0x00ffffffu) | alpha << 24;
        } else if (M_IsKey(parser, "End")) {
            return;
        }
    }
}

static void M_AddTip(M_STAGE *const list, const HINT_TIP *const tip)
{
    list->tips =
        Mem_ReallocArr(list->tips, (size_t)list->count + 1, sizeof(HINT_TIP));
    list->tips[list->count++] = *tip;
}

static void M_FreeTips(void)
{
    for (int32_t i = 0; i < HINT_STAGE_COUNT; i++) {
        Mem_Free(m_Hint.stages[i].tips);
        Mem_Free(m_Hint.records[i].tips);
        m_Hint.stages[i] = (M_STAGE) {};
        m_Hint.records[i] = (M_STAGE) {};
    }
}

static void M_Parse(M_PARSER *const parser, const bool record)
{
    int32_t stage = -1;
    int32_t count = 0;
    while (M_ReadLine(parser)) {
        if (M_IsKey(parser, "Version")) {
            if (strcmp(parser->value, "0.0") != 0) {
                M_FreeTips();
                return;
            }
        } else if (M_IsKey(parser, "Stage")) {
            stage = (int32_t)atol(parser->value);
            count = 0;
            if (stage <= 0 || stage >= HINT_STAGE_COUNT) {
                stage = -1;
            }
        } else if (M_IsKey(parser, "StageEnd")) {
            stage = -1;
        } else if (M_IsKey(parser, "Tips") && stage > 0) {
            if (count >= HINT_STAGE_TIP_MAX) {
                stage = -1;
                continue;
            }
            count++;
            HINT_TIP tip = {
                .time = M_DEFAULT_TIME,
                .scale = 1.0f,
                .color = COLOR_WHITE,
                .remain = -1,
            };
            M_ReadTip(parser, &tip);
            tip.width = (float)strlen(tip.text) * tip.scale * 7.5f;
            M_AddTip(&m_Hint.stages[stage], &tip);
            if (record) {
                M_AddTip(&m_Hint.records[stage], &tip);
            }
        }
    }
}

void Hint_ReadTips(READER *const reader, const bool record)
{
    const size_t size = Reader_Size(reader);
    char *const text = Mem_Alloc(size + 1);
    Reader_ReadBytes(reader, text, size);
    text[size] = '\0';
    M_PARSER *const parser = Mem_AllocZ(sizeof(M_PARSER));
    parser->cursor = text;
    parser->end = text + strlen(text);
    M_Parse(parser, record);
    Mem_Free(parser);
    Mem_Free(text);
}

const HINT_TIP *Hint_GetTips(const int32_t stage, int32_t *const count)
{
    const M_STAGE *const list = &m_Hint.stages[stage];
    *count = list->count;
    return list->tips;
}

const HINT_TIP *Hint_GetRecords(const int32_t stage, int32_t *const count)
{
    const M_STAGE *const list = &m_Hint.records[stage];
    *count = list->count;
    return list->tips;
}

void Hint_SetBase(const int32_t base)
{
    if (base != m_Hint.base) {
        m_Hint.base_frames = 0;
    }
    m_Hint.base = base;
}

void Hint_CountFrame(void)
{
    m_Hint.stage_frames++;
    m_Hint.base_frames++;
}

void Hint_ResetFrames(void)
{
    m_Hint.stage_frames = 0;
    m_Hint.base_frames = 0;
}

void Hint_AddCaution(const VEC3 pos)
{
    const int32_t stage = g_Session->run.stage;
    if (stage <= 0 || stage >= HINT_STAGE_COUNT) {
        return;
    }
    M_STAGE *const list = &m_Hint.records[stage];
    for (int32_t i = 0; i < list->count; i++) {
        if (list->tips[i].remain > 0) {
            list->tips[i].remain--;
        }
    }
    const int32_t frames =
        m_Hint.base == 0 ? m_Hint.stage_frames : m_Hint.base_frames;
    HINT_TIP tip = {
        .pos = pos,
        .text = M_CAUTION_TEXT,
        .delay = MAX(frames - M_CAUTION_LEAD, 1),
        .align = HINT_ALIGN_CENTER,
        .base = m_Hint.base,
        .time = M_CAUTION_TIME,
        .scale = 1.0f,
        .color = M_CAUTION_COLOR,
        .remain = M_CAUTION_REMAIN,
        // No width, as in the original: the text never fades.
    };
    M_AddTip(list, &tip);
}

static void M_StartScale(ANM_VM *const vm, const float scale)
{
    const bool small = scale <= 1.0f;
    const float start[2] = { scale * (small ? 1.5f : 0.75f), 0.0f };
    const float half = small ? scale : scale * 0.5f;
    const float goal[2] = { half, half };
    Anm_EaseScale(vm, M_SCALE_FRAMES, ANM_EASE_OUT2, start, goal);
}

static uint8_t M_FontSize(const float scale)
{
    if (scale <= 1.0f) {
        return 15;
    }
    return scale <= 2.0f ? (uint8_t)(scale * 15.0f) : 30;
}

// Shows tip in the place of the oldest text.
static void M_Show(HINT_TIP *const tip)
{
    const int32_t slot = m_Hint.next_text;
    Anm_Remove(&m_Hint.texts[slot]);
    tip->pos.y += tip->scale * 8.0f;
    const int32_t first = tip->scale <= 1.0f ? M_SMALL_SCRIPT : M_LARGE_SCRIPT;
    m_Hint.texts[slot] =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, first + slot, M_LAYER);
    ANM_VM *const vm = Anm_Find(m_Hint.texts[slot]);
    m_Hint.next_text = (slot + 1) % HINT_TEXT_COUNT;
    if (vm == nullptr) {
        return;
    }
    vm->pos = tip->pos;
    vm->font_width = M_FontSize(tip->scale);
    vm->font_height = vm->font_width;
    M_StartScale(vm, tip->scale);
    VEC3 pos = tip->pos;
    switch (tip->align) {
    case HINT_ALIGN_LEFT:
        pos.x += tip->width * 0.5f;
        Result_Ignore(Anm_RenderText(vm, M_TEXT_COLOR, "%s", tip->text));
        vm->anchor_x = ANM_ANCHOR_START;
        break;
    case HINT_ALIGN_RIGHT:
        pos.x -= tip->width * 0.5f;
        Result_Ignore(
            Anm_RenderTextRightAligned(vm, M_TEXT_COLOR, "%s", tip->text));
        vm->anchor_x = ANM_ANCHOR_END;
        break;
    default:
        Result_Ignore(
            Anm_RenderTextCentered(vm, M_TEXT_COLOR, "%s", tip->text));
        break;
    }
    m_Hint.text_pos[slot] = pos;
    m_Hint.text_width[slot] = tip->width;
    vm->color = tip->color & 0x00ffffffu;
    vm->int_vars[0] = tip->time;
    vm->int_vars[1] = (int32_t)(tip->color >> 24);
}

// Counts the tips of stage down and shows those due, in their order.
static void M_ShowDue(M_STAGE *const list)
{
    int32_t kept = 0;
    for (int32_t i = 0; i < list->count; i++) {
        HINT_TIP *const tip = &list->tips[i];
        if (tip->base == 0 || tip->base == m_Hint.base) {
            tip->delay--;
        }
        if (tip->delay > 0) {
            list->tips[kept++] = *tip;
            continue;
        }
        M_Show(tip);
    }
    list->count = kept;
}

// Fades the text of slot where the player stands behind it.
static void M_Fade(const int32_t slot, const VEC3 player)
{
    ANM_VM *const vm = Anm_Find(m_Hint.texts[slot]);
    if (vm == nullptr || vm->pending_interrupt != 0) {
        return;
    }
    const int32_t alpha = vm->int_vars[1];
    const float dx = fabsf(player.x - m_Hint.text_pos[slot].x);
    const float dy = fabsf(player.y - m_Hint.text_pos[slot].y);
    const float half_width = m_Hint.text_width[slot] * 0.5f;
    const float half_height = vm->sprite_height * vm->scale_y * 0.5f;
    const float faded = (float)(alpha * 3 / 4) / M_FADE_REACH;
    uint32_t shown = (uint32_t)alpha;
    if (dx < half_width && dy < half_height) {
        shown = (uint32_t)alpha >> 2;
    } else if (dx < half_width + M_FADE_REACH && dy < half_height) {
        shown = (uint32_t)(alpha - (half_width + M_FADE_REACH - dx) * faded);
    } else if (dx < half_width && dy < half_height + M_FADE_REACH) {
        shown = (uint32_t)(alpha - (half_height + M_FADE_REACH - dy) * faded);
    }
    vm->color = (vm->color & 0x00ffffffu) | (shown & 0xff) << 24;
}

void Hint_Update(void)
{
    const int32_t stage = g_Session->run.stage;
    if (stage > 0 && stage < HINT_STAGE_COUNT) {
        M_ShowDue(&m_Hint.stages[stage]);
    }
    const VEC3 player =
        Playfield_ToScreen((VEC3) { g_Player->pos.x, g_Player->pos.y, 0.0f });
    for (int32_t i = 0; i < HINT_TEXT_COUNT; i++) {
        M_Fade(i, player);
    }
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    Hint_Update();
    return CHAIN_CONTINUE;
}

void Hint_Reset(void)
{
    M_FreeTips();
    memset(&m_Hint, 0, sizeof(m_Hint));
}

static void M_LoadTips(const char *const path, const bool record)
{
    READER reader;
    if (!Result_Ignore(
            Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader))) {
        return;
    }
    Hint_ReadTips(&reader, record);
    Reader_Close(&reader);
}

RESULT Hint_Register(void)
{
    Hint_Reset();
    if (g_Settings->hints != SETTINGS_HINTS_OFF) {
        M_LoadTips("hint/hint_auto.txt", true);
        M_LoadTips("hint/hint_user.txt", false);
    }
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void Hint_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    for (int32_t i = 0; i < HINT_TEXT_COUNT; i++) {
        Anm_Remove(&m_Hint.texts[i]);
    }
    M_FreeTips();
}
