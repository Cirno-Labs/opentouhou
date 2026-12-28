#include "th095/replay_save.h"

#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/progress.h"
#include "th095/replay.h"
#include "th095/saves.h"
#include "th095/session.h"
#include "th095/sound.h"
#include "th095/strings.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/writer.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

// The keys of the name entry, row by row; its last three insert a space,
// delete a character and end the name, which glyphs of their own show.
#define M_KEY_COLUMNS 16
#define M_KEY_ROWS 6
#define M_KEY_COUNT (M_KEY_COLUMNS * M_KEY_ROWS)
#define M_KEY_SPACE (M_KEY_COUNT - 3)
#define M_KEY_BACKSPACE (M_KEY_COUNT - 2)
#define M_KEY_END (M_KEY_COUNT - 1)
#define M_GLYPH_BACKSPACE '\x7f'
#define M_GLYPH_END '\x80'
#define M_GLYPH_SPACE '\x81'
#define M_NAME_LENGTH 8

static const char m_Keys[M_KEY_COUNT + 1] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ.,:;_@"
    "abcdefghijklmnopqrstuvwxyz+-/*=%"
    "0123456789#!?'\"$(){}[]<>&\\|~^ --";

static const char m_BlankName[] = "        ";

#define M_TITLE_X 160.0f
#define M_TITLE_Y 32.0f
#define M_LIST_X 144.0f
#define M_LIST_Y 64.0f
#define M_LINE_HEIGHT 18.0f
#define M_NAME_Y 128.0f
#define M_NAME_CURSOR_X 198.0f
#define M_NAME_CHAR_WIDTH 9
#define M_KEYS_X 208.0f
#define M_KEYS_Y 320.0f
#define M_KEY_SPACING_X 12.0f
#define M_KEY_SPACING_Y 16.0f
// The key under the cursor pulses between 1.2 and 2 times its size, over
// 16 frames each way, kept centred on its place.
#define M_PULSE_MIN 1.2f
#define M_PULSE_MAX 2.0f
#define M_PULSE_RANGE 0.8f
#define M_PULSE_FRAMES 16
#define M_PULSE_CENTRING 8.0f

#define M_UNSELECTED_COLOR COLOR_ARGB(0xff, 0x40, 0x40, 0x40)
#define M_NAME_CURSOR_COLOR COLOR_ARGB(0xa0, 0xff, 0xff, 0xc0)
#define M_SELECTED_KEY_COLOR COLOR_ARGB(0xff, 0xff, 0xff, 0xc0)
#define M_KEY_COLOR COLOR_ARGB(0xc0, 0xc0, 0xc0, 0xc0)

typedef enum {
    M_PHASE_SLOT,
    M_PHASE_NAME,
    // The frame after the end key: it saves, and draws nothing.
    M_PHASE_WRITE,
} M_PHASE;

typedef struct {
    M_PHASE phase;
    int32_t frames; // since the screen showed
    int32_t slot;
    uint32_t date;
    char name[M_NAME_LENGTH + 1];
    int32_t name_cursor;
    int32_t key;
} M_SAVE;

static M_SAVE m_Save;

static void M_SetPhase(const M_PHASE phase)
{
    m_Save.phase = phase;
    m_Save.frames = 0;
}

void ReplaySave_Open(const uint32_t date)
{
    memset(&m_Save, 0, sizeof(m_Save));
    m_Save.date = date;
}

static void M_UpdateSlot(void)
{
    const int32_t previous = m_Save.slot;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        m_Save.slot =
            m_Save.slot > 0 ? m_Save.slot - 1 : SAVED_REPLAY_SLOT_COUNT - 1;
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        m_Save.slot =
            m_Save.slot < SAVED_REPLAY_SLOT_COUNT - 1 ? m_Save.slot + 1 : 0;
    }
    if (m_Save.slot != previous) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
}

static void M_OpenName(void)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    M_SetPhase(M_PHASE_NAME);
    snprintf(m_Save.name, sizeof(m_Save.name), "%s", Progress_GetReplayName());
    if (strcmp(m_Save.name, m_BlankName) != 0) {
        m_Save.key = M_KEY_END;
    }
}

static void M_MoveKey(void)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        m_Save.key -= M_KEY_COLUMNS;
        if (m_Save.key < 0) {
            m_Save.key += M_KEY_COUNT;
        }
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        m_Save.key += M_KEY_COLUMNS;
        if (m_Save.key >= M_KEY_COUNT) {
            m_Save.key -= M_KEY_COUNT;
        }
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        if (m_Save.key % M_KEY_COLUMNS == 0) {
            m_Save.key += M_KEY_COLUMNS - 1;
        } else {
            m_Save.key--;
        }
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        m_Save.key++;
        if (m_Save.key % M_KEY_COLUMNS == 0) {
            m_Save.key -= M_KEY_COLUMNS;
        }
    }
}

// Saves the recording to the slot picked under the name, which the score
// file keeps for the next save.
static void M_Write(void)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "replay");
    const REPLAY_SAVE_INFO info = { .name = m_Save.name, .date = m_Save.date };
    const bool saved = Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_ERROR);
    const size_t size = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const taken = Writer_TakeBuffer(&writer, &capacity);
    Result_Ignore(Writer_Close(&writer));
    if (saved && size > 0) {
        char *const path = Saves_GetSlotPath(m_Save.slot);
        Saves_PutReplayFile(path, Mem_Dup(taken, size), size);
        Mem_Free(path);
    }
    if (taken != nullptr) {
        Allocator_Free(&g_HeapAllocator, taken, capacity);
    }
    Progress_SetReplayName(m_Save.name);
}

static void M_PressKey(void)
{
    if (m_Save.key == M_KEY_END) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_SetPhase(M_PHASE_WRITE);
    } else if (m_Save.key == M_KEY_BACKSPACE) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        if (m_Save.name_cursor == M_NAME_LENGTH - 1
            && m_Save.name[M_NAME_LENGTH - 1] != ' ') {
            m_Save.name[M_NAME_LENGTH - 1] = ' ';
        } else {
            m_Save.name_cursor--;
            if (m_Save.name_cursor < 0) {
                m_Save.name_cursor = 0;
            }
            m_Save.name[m_Save.name_cursor] = ' ';
        }
    } else {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        m_Save.name[m_Save.name_cursor] = m_Keys[m_Save.key];
        m_Save.name_cursor++;
        if (m_Save.name_cursor >= M_NAME_LENGTH) {
            m_Save.name_cursor = M_NAME_LENGTH - 1;
            m_Save.key = M_KEY_END;
        }
    }
}

static void M_UpdateName(void)
{
    M_MoveKey();
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_PressKey();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        if (m_Save.name_cursor > 0) {
            m_Save.name_cursor--;
            m_Save.name[m_Save.name_cursor] = ' ';
        } else {
            M_SetPhase(M_PHASE_SLOT);
        }
    }
}

bool ReplaySave_Update(void)
{
    bool open = true;
    switch (m_Save.phase) {
    case M_PHASE_SLOT:
        M_UpdateSlot();
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_OpenName();
        } else if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            open = false;
        }
        break;
    case M_PHASE_NAME:
        M_UpdateName();
        break;
    case M_PHASE_WRITE:
        M_Write();
        M_SetPhase(M_PHASE_SLOT);
        break;
    }
    m_Save.frames++;
    return open;
}

// Writes the level of a slot's line into text: Extra's name, or the level
// from 1 in format.
static void M_FormatLevel(
    char *const text, const size_t size, const char *const format,
    const int32_t level)
{
    if (level == SCORE_LEVEL_EXTRA) {
        snprintf(text, size, "%s", g_Strings[STRING_LEVEL_EXTRA]);
    } else {
        snprintf(text, size, format, level + 1);
    }
}

static void M_DrawSlots(void)
{
    Ascii_AddString(
        (VEC3) { M_TITLE_X, M_TITLE_Y, 0.0f },
        g_Strings[STRING_REPLAY_SAVE_HEADER]);
    VEC3 pos = { M_LIST_X, M_LIST_Y, 0.0f };
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        const uint32_t color =
            i == m_Save.slot ? COLOR_WHITE : M_UNSELECTED_COLOR;
        Ascii_SetColor(color);
        const SAVED_REPLAY *const replay = Saves_GetSlot(i);
        if (!replay->valid) {
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_EMPTY], i + 1, "--------",
                "--", "-", "--/-- --:--");
        } else {
            const REPLAY_SUMMARY *const summary = &replay->summary;
            const time_t date = summary->date;
            const struct tm *const local = localtime(&date);
            char level[8];
            M_FormatLevel(level, sizeof(level), "%2d", summary->level);
            char scene[8];
            snprintf(scene, sizeof(scene), "%d", summary->scene + 1);
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], i + 1, summary->name,
                level, scene, local->tm_mon + 1, local->tm_mday, local->tm_hour,
                local->tm_min, summary->score);
        }
        pos.y += M_LINE_HEIGHT;
    }
    Ascii_SetColor(COLOR_WHITE);
}

// Returns the scale of the key under the cursor at frame of the pulse.
static float M_PulseScale(const int32_t frame)
{
    const float step =
        (float)(frame % M_PULSE_FRAMES) * M_PULSE_RANGE / (float)M_PULSE_FRAMES;
    if (frame % (M_PULSE_FRAMES * 2) < M_PULSE_FRAMES) {
        return step + M_PULSE_MIN;
    }
    return M_PULSE_MAX - step;
}

static void M_DrawKeys(void)
{
    float y = M_KEYS_Y;
    for (int32_t row = 0; row < M_KEY_ROWS; row++) {
        float x = M_KEYS_X;
        for (int32_t column = 0; column < M_KEY_COLUMNS; column++) {
            x += M_KEY_SPACING_X;
            const int32_t key = row * M_KEY_COLUMNS + column;
            float offset = 0.0f;
            if (m_Save.key == key) {
                Ascii_SetColor(M_SELECTED_KEY_COLOR);
                const float scale = M_PulseScale(m_Save.frames);
                Ascii_SetScale(scale, scale);
                offset = -(scale - 1.0f) * M_PULSE_CENTRING;
            } else {
                Ascii_SetColor(M_KEY_COLOR);
                Ascii_SetScale(1.0f, 1.0f);
            }
            char text[2] = { m_Keys[key], 0 };
            if (key == M_KEY_BACKSPACE) {
                text[0] = M_GLYPH_BACKSPACE;
            } else if (key == M_KEY_END) {
                text[0] = M_GLYPH_END;
            } else if (key == M_KEY_SPACE) {
                text[0] = M_GLYPH_SPACE;
            }
            Ascii_AddString((VEC3) { x + offset, y + offset, 0.0f }, text);
        }
        y += M_KEY_SPACING_Y;
    }
    Ascii_SetScale(1.0f, 1.0f);
}

static void M_DrawName(void)
{
    Ascii_AddString(
        (VEC3) { M_TITLE_X, M_TITLE_Y, 0.0f },
        g_Strings[STRING_REPLAY_NAME_HEADER]);
    Ascii_SetColor(M_NAME_CURSOR_COLOR);
    const float cursor_x =
        (float)(m_Save.name_cursor * M_NAME_CHAR_WIDTH) + M_NAME_CURSOR_X;
    Ascii_AddString((VEC3) { cursor_x, M_NAME_Y, 0.0f }, "_");
    Ascii_SetColor(COLOR_WHITE);
    const time_t date = m_Save.date;
    const struct tm *const local = localtime(&date);
    char level[8];
    M_FormatLevel(level, sizeof(level), " %d", g_Session->level);
    char scene[8];
    snprintf(scene, sizeof(scene), "%d", g_Session->scene + 1);
    Ascii_AddFormat(
        (VEC3) { M_LIST_X, M_NAME_Y, 0.0f }, g_Strings[STRING_REPLAY_SAVE_SLOT],
        m_Save.slot + 1, m_Save.name, level, scene, local->tm_mon + 1,
        local->tm_mday, local->tm_hour, local->tm_min, g_Session->score);
    M_DrawKeys();
}

void ReplaySave_Draw(void)
{
    switch (m_Save.phase) {
    case M_PHASE_SLOT:
        M_DrawSlots();
        break;
    case M_PHASE_NAME:
        M_DrawName();
        break;
    case M_PHASE_WRITE:
        break;
    }
}
