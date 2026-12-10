#include "th05/piano.h"

#include "th05/display/video.h"

#include "core/base/utils.h"

#include <string.h>

#define M_ROW_BYTES (VIDEO_WIDTH / 8)
#define M_TOP 64
#define M_PART_HEIGHT 18
#define M_LEFT 384
#define M_HEIGHT 15
#define M_KEY_WIDTH 4
#define M_OCTAVES 8
#define M_OCTAVE_WIDTH (7 * M_KEY_WIDTH)
#define M_BYTES (M_OCTAVES * M_OCTAVE_WIDTH / 8)
#define M_BLACK_HEIGHT 9
#define M_BLACK_PRESSED_HEIGHT 8
#define M_FM_PARTS 5
#define M_SSG_ROW 5
#define M_WHITE 3
#define M_BLACK 1
#define M_PRESSED 5

typedef enum {
    LABEL_F,
    LABEL_M,
    LABEL_1,
    LABEL_2,
    LABEL_3,
    LABEL_4,
    LABEL_5,
    LABEL_S,
    LABEL_G,
    LABEL_COUNT,
} LABEL;

// The black keys of two octaves, repeated across each of their rows.
static const uint8_t m_BlackKeys[7] = {
    0x3b, 0x83, 0xbb, 0x83, 0xb8, 0x3b, 0xb8,
};

static const uint8_t m_Labels[LABEL_COUNT][8] = {
    { 0x3f, 0x60, 0xc0, 0xfe, 0x80, 0x80, 0xc0, 0x40 },
    { 0x66, 0xa9, 0x99, 0x81, 0x81, 0x81, 0xc3, 0x42 },
    { 0x3c, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0c, 0x08 },
    { 0x3c, 0x42, 0x81, 0x01, 0x06, 0x18, 0x61, 0x7e },
    { 0x3c, 0x42, 0x01, 0x0e, 0x01, 0xc1, 0x42, 0x7c },
    { 0x0c, 0x12, 0x22, 0x42, 0x42, 0x7f, 0x02, 0x02 },
    { 0x3e, 0x40, 0x80, 0xbc, 0x42, 0x01, 0x82, 0x7c },
    { 0x7e, 0xc1, 0x80, 0x70, 0x0e, 0x01, 0x83, 0x7e },
    { 0x3e, 0x63, 0xc0, 0x80, 0x86, 0xc1, 0x63, 0x3c },
};

static const uint8_t m_RowLabels[6][3] = {
    { LABEL_F, LABEL_M, LABEL_1 }, { LABEL_F, LABEL_M, LABEL_2 },
    { LABEL_F, LABEL_M, LABEL_3 }, { LABEL_F, LABEL_M, LABEL_4 },
    { LABEL_F, LABEL_M, LABEL_5 }, { LABEL_S, LABEL_S, LABEL_G },
};

// Each semitone's left pixel within its octave; sharps sit halfway
// between the white keys.
static const uint8_t m_NoteLeft[12] = {
    0, 2, 4, 6, 8, 12, 14, 16, 18, 20, 22, 24,
};

static const bool m_Sharp[12] = {
    false, true,  false, true,  false, false,
    true,  false, true,  false, true,  false,
};

// The pressed key's dots in the black keys' band, left-aligned.
static const uint8_t m_PressedTop[12] = {
    0xc0, 0xc0, 0x40, 0xc0, 0x60, 0xc0, 0xc0, 0x40, 0xc0, 0x40, 0xc0, 0x60,
};

static struct {
    uint8_t current[M_FM_PARTS];
    uint8_t previous[M_FM_PARTS];
} m_Piano;

// Writes color to the dots of mask, as the GRCG's read-modify-write mode
// does for one byte.
static void M_Put(
    const uint32_t offset, const uint8_t mask, const uint8_t color)
{
    for (uint32_t dot = 0; dot < 8; dot++) {
        if ((mask & (0x80 >> dot)) != 0) {
            Video_WritePixel(offset * 8 + dot, 0, color);
        }
    }
}

static uint32_t M_RowOffset(const uint8_t row)
{
    return (M_TOP + row * M_PART_HEIGHT) * M_ROW_BYTES;
}

static void M_Keys(const uint8_t row)
{
    const uint32_t left = M_RowOffset(row) + M_LEFT / 8;
    for (uint32_t y = 0; y < M_HEIGHT; y++) {
        for (uint32_t x = 0; x < M_BYTES; x++) {
            M_Put(left + y * M_ROW_BYTES + x, 0xee, M_WHITE);
        }
    }
    for (uint32_t y = 0; y < M_BLACK_HEIGHT; y++) {
        for (uint32_t x = 0; x < M_BYTES; x++) {
            const uint8_t dots = m_BlackKeys[x % ARRAY_SIZE(m_BlackKeys)];
            M_Put(left + y * M_ROW_BYTES + x, dots, M_BLACK);
        }
    }
}

static void M_Pressed(const uint8_t row, const uint8_t note)
{
    const uint8_t semitone = note & 0x0f;
    const uint8_t octave = note >> 4;
    if (note == 0xff || semitone >= 12 || octave >= M_OCTAVES) {
        return;
    }
    const uint32_t x = M_LEFT + octave * M_OCTAVE_WIDTH + m_NoteLeft[semitone];
    const uint8_t shift = x & 7;
    uint32_t offset = M_RowOffset(row) + x / 8;
    if (m_Sharp[semitone]) {
        const uint16_t dots = (uint16_t)(m_PressedTop[semitone] << 8 >> shift);
        for (uint32_t y = 0; y < M_BLACK_PRESSED_HEIGHT; y++) {
            M_Put(offset, (uint8_t)(dots >> 8), M_PRESSED);
            M_Put(offset + 1, (uint8_t)dots, M_PRESSED);
            offset += M_ROW_BYTES;
        }
        return;
    }
    for (uint32_t y = 0; y < M_HEIGHT; y++) {
        const uint8_t top = m_PressedTop[semitone] >> shift;
        const uint8_t dots = y < M_BLACK_HEIGHT ? top : 0xe0 >> shift;
        M_Put(offset, dots, M_PRESSED);
        offset += M_ROW_BYTES;
    }
}

void Piano_Reset(void)
{
    memset(&m_Piano, 0, sizeof(m_Piano));
}

void Piano_DrawAll(void)
{
    for (uint8_t row = 0; row <= M_SSG_ROW; row++) {
        M_Keys(row);
    }
    for (uint8_t row = 0; row <= M_SSG_ROW; row++) {
        const uint32_t top = M_RowOffset(row) + 4 * M_ROW_BYTES;
        for (uint32_t column = 0; column < 3; column++) {
            const uint8_t *const glyph = m_Labels[m_RowLabels[row][column]];
            for (uint32_t y = 0; y < 8; y++) {
                const uint32_t left = (M_LEFT - 32) / 8 + column;
                M_Put(top + y * M_ROW_BYTES + left, glyph[y], M_PRESSED);
            }
        }
    }
}

void Piano_Update(const uint8_t notes[PIANO_PARTS])
{
    M_Keys(M_SSG_ROW);
    for (uint8_t part = 0; part < M_FM_PARTS; part++) {
        const uint8_t note = notes[part];
        if (note == m_Piano.current[part] && note == m_Piano.previous[part]) {
            continue;
        }
        m_Piano.previous[part] = m_Piano.current[part];
        m_Piano.current[part] = note;
        M_Keys(part);
        M_Pressed(part, note);
    }
    M_Pressed(M_SSG_ROW, notes[M_FM_PARTS]);
    M_Pressed(M_SSG_ROW, notes[M_FM_PARTS + 1]);
}
