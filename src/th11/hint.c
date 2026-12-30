#include "th11/hint.h"

#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/settings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/writer.h"
#include "core/vfs.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define M_CALC_PRIORITY 25
#define M_LINE_SIZE 4096
#define M_TEXT_SLOT 0
#define M_LAYER 22
#define M_SMALL_SCRIPT 4
#define M_LARGE_SCRIPT 14
#define M_SCALE_FRAMES 8
#define M_FADE_REACH 32.0f
#define M_DEFAULT_TIME 300
#define M_TEXT_COLOR COLOR_ARGB(0x00, 0xff, 0xff, 0xff)
#define M_CAUTION_TEXT "Caution!"
#define M_CAUTION_LEAD 60
#define M_CAUTION_TIME 90
#define M_CAUTION_COLOR COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_CAUTION_REMAIN 30

typedef struct {
    HINT lists;
    ANM_ID texts[HINT_TEXT_COUNT];
    VEC3 text_pos[HINT_TEXT_COUNT];
    float text_width[HINT_TEXT_COUNT];
    int32_t next_text; // the oldest
    int32_t stage;
    VEC3 player;
    int32_t base;
    int32_t stage_frames;
    int32_t base_frames; // since the base changed
} M_HINT;

typedef struct {
    uint8_t *data;
    size_t size;
} M_FILE;

typedef struct {
    const char *cursor;
    const char *end;
    char line[M_LINE_SIZE];
    char key[M_LINE_SIZE];
    char value[M_LINE_SIZE]; // kept from the last line with a colon
} M_PARSER;

static M_HINT m_Hint;

const HINT *const g_Hint = &m_Hint.lists;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static bool m_Registered;
static M_FILE m_Files[2];

static uint8_t *m_Pending;
static size_t m_PendingSize;

static const char *const m_Paths[] = {
    "hint/hint_auto.txt",
    "hint/hint_user.txt",
};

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

static bool M_ReadLine(M_PARSER *const parser)
{
    parser->line[0] = '\0';
    while (parser->line[0] == '\0') {
        if (parser->cursor >= parser->end) {
            return false;
        }
        const size_t remaining = (size_t)(parser->end - parser->cursor);
        const char *stop = memchr(parser->cursor, '\n', remaining);
        if (stop == nullptr) {
            stop = memchr(parser->cursor, '\r', remaining);
        }
        const bool terminated = stop != nullptr;
        if (!terminated) {
            stop = parser->end;
        }
        size_t length = (size_t)(stop - parser->cursor);
        if (length >= M_LINE_SIZE) {
            length = M_LINE_SIZE - 1;
        }
        memcpy(parser->line, parser->cursor, length);
        parser->line[length] = '\0';
        parser->cursor = stop;
        if (!terminated) {
            break;
        }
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

static int32_t M_Integer(const char *const text)
{
    return (int32_t)(uint32_t)strtoll(text, nullptr, 10);
}

static int32_t M_Truncate(const double value)
{
    return value >= INT32_MIN && value < 2147483648.0 //
        ? (int32_t)value
        : INT32_MIN;
}

static void M_ReadText(const char *const text, HINT_TIP *const tip)
{
    size_t size = strlen(text);
    if (size > 65) {
        size = 65;
    }
    const size_t stored = size;
    size_t index = 0;
    while (index < size) {
        if (Cp932_IsLeadByte((uint8_t)text[index])) {
            if (index + 1 == size) {
                size--;
                break;
            }
            index++;
        }
        index++;
    }
    char *utf8 = nullptr;
    if (Result_Ignore(Cp932_Decode(text, size, &utf8))) {
        strcpy(tip->text, utf8);
        Mem_Free(utf8);
    }
    tip->width = (float)stored;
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
    const uint32_t red = (uint8_t)M_Integer(M_Trim(value));
    tip->color = (tip->color & 0xff00ffffu) | red << 16;
    char *const blue = strchr(green, ',');
    if (blue == nullptr) {
        return;
    }
    *blue = '\0';
    const uint32_t g = (uint8_t)M_Integer(M_Trim(green));
    const uint32_t b = (uint8_t)M_Integer(M_Trim(blue + 1));
    tip->color = (tip->color & 0xff000000u) | red << 16 | g << 8 | b;
}

static void M_ReadTip(M_PARSER *const parser, HINT_TIP *const tip)
{
    while (M_ReadLine(parser)) {
        char *const value = parser->value;
        if (M_IsKey(parser, "Pos")) {
            char *const y = strchr(value, ',');
            if (y != nullptr) {
                *y = '\0';
                tip->pos.x = (float)M_Integer(M_Trim(value));
                tip->pos.y = (float)M_Integer(M_Trim(y + 1));
            }
        } else if (M_IsKey(parser, "Text")) {
            char *const text = strchr(value, '"');
            if (text != nullptr) {
                char *const end = strrchr(text + 1, '"');
                if (end == nullptr) {
                    return;
                }
                *end = '\0';
                M_ReadText(text + 1, tip);
            }
        } else if (M_IsKey(parser, "Count")) {
            tip->delay = M_Integer(value);
        } else if (M_IsKey(parser, "Time")) {
            tip->time = M_Integer(value);
        } else if (M_IsKey(parser, "Base")) {
            tip->base = M_FindName(value, m_BaseNames, ARRAY_SIZE(m_BaseNames));
        } else if (M_IsKey(parser, "Align")) {
            tip->align = (HINT_ALIGN)M_FindName(
                value, m_AlignNames, ARRAY_SIZE(m_AlignNames));
        } else if (M_IsKey(parser, "Remain")) {
            tip->remain = M_Integer(value);
        } else if (M_IsKey(parser, "Scale")) {
            tip->scale = (float)atof(value);
            if (tip->scale > 4.0f) {
                tip->scale = 4.0f;
            } else if (tip->scale < -4.0f) {
                tip->scale = -4.0f;
            }
        } else if (M_IsKey(parser, "Color")) {
            M_ReadColor(value, tip);
        } else if (M_IsKey(parser, "Alpha")) {
            const uint32_t alpha = (uint8_t)M_Integer(value);
            tip->color = (tip->color & 0x00ffffffu) | alpha << 24;
        } else if (M_IsKey(parser, "End")) {
            return;
        }
    }
}

static void M_AddTip(HINT_STAGE *const list, const HINT_TIP *const tip)
{
    list->tips =
        Mem_ReallocArr(list->tips, (size_t)list->count + 1, sizeof(HINT_TIP));
    list->tips[list->count++] = *tip;
}

static void M_FreeTips(void)
{
    for (int32_t i = 0; i < HINT_STAGE_COUNT; i++) {
        Mem_Free(m_Hint.lists.stages[i].tips);
        Mem_Free(m_Hint.lists.records[i].tips);
        memset(&m_Hint.lists.stages[i], 0, sizeof(m_Hint.lists.stages[i]));
        memset(&m_Hint.lists.records[i], 0, sizeof(m_Hint.lists.records[i]));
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
            tip.width = (float)((double)(tip.width * tip.scale) * 15.0 * 0.5);
            M_AddTip(&m_Hint.lists.stages[stage], &tip);
            if (record) {
                M_AddTip(&m_Hint.lists.records[stage], &tip);
            }
        }
    }
}

static void M_ReadTips(READER *const reader, const bool record)
{
    const size_t size = Reader_Remaining(reader);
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

static void M_StartScale(ANM_VM *const vm, const float scale)
{
    const bool small = scale <= 1.0f;
    const float start[2] = {
        (float)(small ? scale * 1.5 : scale * 0.5 * 1.5),
        0.0f,
    };
    const float half = small ? scale : scale * 0.5f;
    const float goal[2] = { half, half };
    Anm_EaseScale(vm, M_SCALE_FRAMES, ANM_EASE_OUT2, start, goal);
}

static uint8_t M_FontSize(const float scale)
{
    if (scale <= 1.0f) {
        return 15;
    }
    return scale <= 2.0f ? (uint8_t)M_Truncate(scale * 15.0) : 30;
}

static void M_Show(HINT_TIP *const tip)
{
    const int32_t slot = m_Hint.next_text;
    Anm_Remove(&m_Hint.texts[slot]);
    tip->pos.y = (float)(tip->pos.y + tip->scale * 8.0);
    const int32_t first = tip->scale <= 1.0f ? M_SMALL_SCRIPT : M_LARGE_SCRIPT;
    const VEC3 placed = {
        (float)(tip->pos.x + 32.0 + 192.0),
        (float)(tip->pos.y + 16.0),
        tip->pos.z,
    };
    m_Hint.texts[slot] = Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, first + slot, M_LAYER, placed);
    ANM_VM *const vm = Anm_Find(m_Hint.texts[slot]);
    m_Hint.next_text = (slot + 1) % HINT_TEXT_COUNT;
    if (vm == nullptr) {
        return;
    }
    vm->font_width = M_FontSize(tip->scale);
    vm->font_height = vm->font_width;
    M_StartScale(vm, tip->scale);
    VEC3 pos = vm->pos_offset;
    switch (tip->align) {
    case HINT_ALIGN_LEFT:
        pos.x = (float)(pos.x + tip->width * 0.5);
        Result_Ignore(Anm_RenderText(
            vm, ANM_TEXT_LEFT, 0, M_TEXT_COLOR, 0, ANM_TEXT_GOTHIC, 0,
            tip->text));
        vm->anchor_x = ANM_ANCHOR_START;
        break;
    case HINT_ALIGN_RIGHT:
        pos.x = (float)(pos.x - tip->width * 0.5);
        Result_Ignore(Anm_RenderText(
            vm, ANM_TEXT_RIGHT, 0, M_TEXT_COLOR, 0, ANM_TEXT_GOTHIC, 0,
            tip->text));
        vm->anchor_x = ANM_ANCHOR_END;
        break;
    default:
        Result_Ignore(Anm_RenderText(
            vm, ANM_TEXT_CENTER, 0, M_TEXT_COLOR, 0, ANM_TEXT_GOTHIC, 0,
            tip->text));
        break;
    }
    m_Hint.text_pos[slot] = pos;
    m_Hint.text_width[slot] = tip->width;
    vm->color = tip->color & 0x00ffffffu;
    vm->int_vars[0] = tip->time;
    vm->int_vars[1] = (int32_t)(tip->color >> 24);
}

static void M_ShowDue(HINT_STAGE *const list)
{
    int32_t kept = 0;
    for (int32_t i = 0; i < list->count; i++) {
        HINT_TIP *const tip = &list->tips[i];
        if (tip->base == 0 || tip->base == m_Hint.base) {
            tip->delay = (int32_t)((uint32_t)tip->delay - 1);
        }
        if (tip->delay > 0) {
            list->tips[kept++] = *tip;
            continue;
        }
        M_Show(tip);
    }
    list->count = kept;
}

static void M_Fade(const int32_t slot, const VEC3 player)
{
    ANM_VM *const vm = Anm_Find(m_Hint.texts[slot]);
    if (vm == nullptr || vm->alpha_interp.end_time != 0) {
        return;
    }
    const int32_t alpha = vm->int_vars[1];
    const float dx = fabsf(player.x - m_Hint.text_pos[slot].x);
    const float dy = fabsf(player.y - m_Hint.text_pos[slot].y);
    const double half_width = m_Hint.text_width[slot] * 0.5;
    const double half_height = (float)(vm->sprite_height * vm->scale_y) * 0.5;
    const int32_t faded = (int32_t)((uint32_t)alpha * 3) / 4;
    uint32_t shown = (uint32_t)alpha;
    if (dx < half_width && dy < half_height) {
        shown = (uint32_t)alpha >> 2;
    } else if (dx < half_width + M_FADE_REACH && dy < half_height) {
        shown = (uint32_t)M_Truncate(
            alpha - (half_width + M_FADE_REACH - dx) * faded * 0.03125);
    } else if (dx < half_width && dy < half_height + M_FADE_REACH) {
        shown = (uint32_t)M_Truncate(
            alpha - (half_height + M_FADE_REACH - dy) * faded * 0.03125);
    }
    vm->color = (vm->color & 0x00ffffffu) | (shown & 0xff) << 24;
}

static void M_Update(void)
{
    const int32_t stage = m_Hint.stage;
    if (stage > 0 && stage < HINT_STAGE_COUNT) {
        M_ShowDue(&m_Hint.lists.stages[stage]);
    }
    const VEC3 player = {
        (float)(m_Hint.player.x + 32.0 + 192.0),
        (float)(m_Hint.player.y + 16.0),
        0,
    };
    for (int32_t i = 0; i < HINT_TEXT_COUNT; i++) {
        M_Fade(i, player);
    }
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    M_Update();
    return CHAIN_CONTINUE;
}

static void M_Reset(void)
{
    for (int32_t i = 0; i < HINT_TEXT_COUNT; i++) {
        Anm_Remove(&m_Hint.texts[i]);
    }
    M_FreeTips();
    memset(&m_Hint, 0, sizeof(m_Hint));
}

static void M_WriteText(WRITER *const writer, const char *const text)
{
    Writer_WriteBytes(writer, text, strlen(text));
}

static const char *M_BaseName(const int32_t base)
{
    if (base < 0 || base >= (int32_t)ARRAY_SIZE(m_BaseNames)) {
        return "(null)";
    }
    return m_BaseNames[base];
}

static const char *M_AlignName(const int32_t align)
{
    if (align < 0 || align >= (int32_t)ARRAY_SIZE(m_AlignNames)) {
        return "(null)";
    }
    return m_AlignNames[align];
}

static void M_QueueRecords(void)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    M_WriteText(&writer, "\r\n\r\nVersion = 0.0\r\n\r\n");
    for (int32_t stage = 0; stage < HINT_STAGE_COUNT; stage++) {
        const HINT_STAGE *const list = &m_Hint.lists.records[stage];
        int32_t count = 0;
        for (int32_t i = 0; i < list->count; i++) {
            const HINT_TIP *const tip = &list->tips[i];
            if (tip->remain == 0) {
                continue;
            }
            if (count == 0) {
                char *const heading = Str_Format(
                    "# ================================== \r\nStage : "
                    "%d\r\n\r\n",
                    stage);
                M_WriteText(&writer, heading);
                Mem_Free(heading);
            }
            M_WriteText(&writer, "Tips\r\n");
            if (tip->remain > 0) {
                char *const remain =
                    Str_Format("\tRemain\t: %d\r\n", tip->remain);
                M_WriteText(&writer, remain);
                Mem_Free(remain);
            } else {
                M_WriteText(&writer, "Tips\r\n");
            }
            char *const text = Str_Format(
                "\tText\t: \"%s\"\r\n\tPos\t\t: %d, %d\r\n"
                "\tCount\t: %d\r\n\tBase\t: %s\r\n\tAlign\t: %s\r\n"
                "\tTime\t: %d\r\n\tAlpha\t: %d\r\n\tColor\t: %d, %d, %d\r\n"
                "\tScale\t: %.1f\r\nEnd\r\n\r\n",
                tip->text, M_Truncate(tip->pos.x), M_Truncate(tip->pos.y),
                tip->delay, M_BaseName(tip->base), M_AlignName(tip->align),
                tip->time, (int32_t)(tip->color >> 24),
                (int32_t)((tip->color >> 16) & 255),
                (int32_t)((tip->color >> 8) & 255), (int32_t)(tip->color & 255),
                (double)tip->scale);
            M_WriteText(&writer, text);
            Mem_Free(text);
            if (++count >= HINT_STAGE_TIP_MAX) {
                break;
            }
        }
        if (count != 0) {
            M_WriteText(&writer, "StageEnd\r\n");
        }
    }
    Writer_WriteU8(&writer, 0);
    size_t size;
    uint8_t *const text = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    char *encoded = nullptr;
    if (Result_Log(
            Cp932_Encode((char *)text, size - 1, &encoded),
            LOG_LEVEL_WARNING)) {
        Mem_Free(m_Pending);
        m_Pending = (uint8_t *)encoded;
        m_PendingSize = strlen(encoded);
        Mem_Free(m_Files[0].data);
        m_Files[0].size = m_PendingSize;
        m_Files[0].data = Mem_Dup(m_Pending, m_PendingSize);
    }
    Allocator_Free(&g_HeapAllocator, text, size);
}

static void M_Deleted(void *const arg)
{
    if (m_Registered) {
        Hint_Remove();
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    return CHAIN_CONTINUE;
}

static void M_LoadFile(const int32_t index)
{
    VFS *files = Host_GetUserFiles();
    if (!Vfs_Exists(files, m_Paths[index])) {
        files = Host_GetFiles();
    }
    if (!Vfs_Exists(files, m_Paths[index])) {
        return;
    }
    READER reader;
    if (!Result_Log(
            Vfs_Open(files, m_Paths[index], VFS_IN_MEMORY, &reader),
            LOG_LEVEL_WARNING)) {
        return;
    }
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    if (Result_Log(Reader_Result(&reader), LOG_LEVEL_WARNING)) {
        m_Files[index].data = data;
        m_Files[index].size = size;
    } else {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    Reader_Close(&reader);
}

void Hint_SetTimeline(
    const int32_t stage, const int32_t base, const int32_t stage_frames,
    const int32_t base_frames)
{
    m_Hint.stage = stage;
    m_Hint.base = base;
    m_Hint.stage_frames = stage_frames;
    m_Hint.base_frames = base_frames;
}

void Hint_SetPlayerPosition(const VEC3 pos)
{
    m_Hint.player = pos;
}

void Hint_AddCaution(const VEC3 pos)
{
    const int32_t stage = m_Hint.stage;
    if (stage <= 0 || stage >= HINT_STAGE_COUNT) {
        return;
    }
    HINT_STAGE *const list = &m_Hint.lists.records[stage];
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
        .delay = MAX((int32_t)((uint32_t)frames - M_CAUTION_LEAD), 1),
        .align = HINT_ALIGN_CENTER,
        .base = m_Hint.base,
        .time = M_CAUTION_TIME,
        .scale = 1.0f,
        .color = M_CAUTION_COLOR,
        .remain = M_CAUTION_REMAIN,
        // Keep zero width: cautions are saved without appearing in this run.
    };
    M_AddTip(list, &tip);
}

void Hint_Load(void)
{
    Hint_Free();
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(m_Files); i++) {
        M_LoadFile(i);
    }
}

void Hint_Free(void)
{
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(m_Files); i++) {
        Allocator_Free(&g_HeapAllocator, m_Files[i].data, m_Files[i].size);
    }
    memset(m_Files, 0, sizeof(m_Files));
    Mem_Free(m_Pending);
    m_Pending = nullptr;
    m_PendingSize = 0;
}

RESULT Hint_Register(void)
{
    Hint_Remove();
    M_Reset();
    if (g_Settings->hints != SETTINGS_HINTS_OFF) {
        for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(m_Files); i++) {
            if (m_Files[i].data == nullptr) {
                continue;
            }
            READER reader;
            Reader_OpenBuffer(
                &reader, m_Files[i].data, m_Files[i].size, nullptr);
            M_ReadTips(&reader, i == 0);
            Reader_Close(&reader);
        }
    }
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    m_CalcElem.disabled = true;
    m_CalcElem.deleted = M_Deleted;
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_DrawElem.disabled = true;
    m_Registered = true;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    return Chain_AddDraw(&m_DrawElem, 51);
}

void Hint_Remove(void)
{
    if (m_Registered) {
        m_Registered = false;
        Chain_Remove(&m_CalcElem);
        Chain_Remove(&m_DrawElem);
        if (g_Settings->hints == SETTINGS_HINTS_RECORD) {
            M_QueueRecords();
        }
    }
    M_Reset();
}

void Hint_SetEnabled(const bool enabled)
{
    m_CalcElem.disabled = !enabled;
    m_DrawElem.disabled = !enabled;
}

RESULT Hint_Write(void)
{
    if (m_Pending == nullptr) {
        return OK;
    }
    const time_t timestamp = (time_t)Host_GetDate();
    const struct tm *const date = localtime(&timestamp);
    FAIL_IF(date == nullptr, "hint timestamp is out of range");
    char *const header = Str_Format(
        "# ========================================================= \r\n"
        "# 東方風神録　攻略ヒントファイル \r\n#\r\n"
        "# このファイルは、自動的に生成、上書きされます \r\n"
        "# 自分で攻略ヒントを作成したい場合は、別のファイルを使用してください "
        "\r\n"
        "#\r\n#                                Time-stamp: <%.4d/%.2d/%.2d "
        "%.2d:%.2d>\r\n",
        date->tm_year + 1900, date->tm_mon + 1, date->tm_mday, date->tm_hour,
        date->tm_min);
    char *encoded = nullptr;
    const RESULT converted = Cp932_Encode(header, strlen(header), &encoded);
    Mem_Free(header);
    MUST(converted);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    M_WriteText(&writer, encoded);
    Mem_Free(encoded);
    Writer_WriteBytes(&writer, m_Pending, m_PendingSize);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    const RESULT written =
        Vfs_Write(Host_GetUserFiles(), m_Paths[0], data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    Mem_Free(m_Pending);
    m_Pending = nullptr;
    m_PendingSize = 0;
    return written;
}
