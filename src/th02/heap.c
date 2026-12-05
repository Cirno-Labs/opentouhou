#include "th02/heap.h"

#include "th02/assets/loaders/data.h"
#include "th02/display/video.h"

#include "core/base/assert.h"
#include "core/base/utils.h"

#include <string.h>

#define M_PARAGRAPHS (288000 / 16)
#define M_BLOCK_LIMIT 1024

typedef struct {
    uint16_t first;
    uint16_t end;
    bool used;
} M_BLOCK;

typedef struct {
    M_BLOCK blocks[M_BLOCK_LIMIT];
    uint16_t count;
    uint16_t top;
    uint16_t patterns[PATTERN_LIMIT];
    uint16_t columns[49];
    uint16_t tiles;
    uint16_t files[2];
    uint16_t faces[6];
    bool active;
    bool sprite_buffer;
} M_HEAP;

static M_HEAP m_Heap;

static void M_Insert(const uint16_t index, const M_BLOCK block)
{
    ASSERT(m_Heap.count < M_BLOCK_LIMIT);
    memmove(
        &m_Heap.blocks[index + 1], &m_Heap.blocks[index],
        (m_Heap.count - index) * sizeof(M_BLOCK));
    m_Heap.blocks[index] = block;
    m_Heap.count++;
}

static void M_Remove(const uint16_t index)
{
    m_Heap.count--;
    memmove(
        &m_Heap.blocks[index], &m_Heap.blocks[index + 1],
        (m_Heap.count - index) * sizeof(M_BLOCK));
}

static uint16_t M_Allocate(const size_t bytes)
{
    if (bytes == 0) {
        return 0;
    }
    const size_t paragraphs = (bytes + 15) / 16 + 1;
    for (uint16_t i = 0; i < m_Heap.count; i++) {
        M_BLOCK *const block = &m_Heap.blocks[i];
        if (block->used || (size_t)(block->end - block->first) < paragraphs) {
            continue;
        }
        const uint16_t first = block->first;
        const uint16_t end = block->end;
        block->used = true;
        if (end - first - paragraphs > 1) {
            block->end = first + paragraphs;
            M_Insert(i + 1, (M_BLOCK) { block->end, end, false });
        }
        return first + 1;
    }
    ASSERT(paragraphs <= m_Heap.top);
    m_Heap.top -= paragraphs;
    M_Insert(0, (M_BLOCK) { m_Heap.top, m_Heap.top + paragraphs, true });
    return m_Heap.top + 1;
}

static void M_Free(const uint16_t handle)
{
    if (handle == 0) {
        return;
    }
    uint16_t index = 0;
    while (index < m_Heap.count && m_Heap.blocks[index].first + 1 != handle) {
        index++;
    }
    ASSERT(index < m_Heap.count && m_Heap.blocks[index].used);
    m_Heap.blocks[index].used = false;
    if (index > 0 && !m_Heap.blocks[index - 1].used) {
        m_Heap.blocks[index - 1].end = m_Heap.blocks[index].end;
        M_Remove(index--);
    }
    if (index + 1 < m_Heap.count && !m_Heap.blocks[index + 1].used) {
        m_Heap.blocks[index].end = m_Heap.blocks[index + 1].end;
        M_Remove(index + 1);
    }
    if (index == 0) {
        m_Heap.top = m_Heap.blocks[0].end;
        M_Remove(0);
    }
}

static void M_OpenFile(void)
{
    m_Heap.files[0] = M_Allocate(32);
    m_Heap.files[1] = M_Allocate(528);
}

static void M_CloseFile(void)
{
    M_Free(m_Heap.files[1]);
    M_Free(m_Heap.files[0]);
    memset(m_Heap.files, 0, sizeof(m_Heap.files));
}

static void M_ReadFile(void)
{
    M_OpenFile();
    M_CloseFile();
}

static void M_Image(const PI_IMAGE *const image)
{
    M_OpenFile();
    M_Allocate((size_t)image->width * (image->height + 2) / 2);
    M_CloseFile();
}

static void M_Patterns(
    const PATTERN_BANK *const bank, const uint16_t first, const uint16_t end)
{
    bool open = false;
    for (uint16_t slot = first; slot < end; slot++) {
        const PATTERN *const pattern = &bank->entries[slot];
        if (pattern->size == 0) {
            continue;
        }
        if (!open || pattern->sheet_start) {
            if (open) {
                M_CloseFile();
            }
            M_OpenFile();
            open = true;
        }
        const size_t bytes =
            (size_t)(pattern->size >> 8) * (pattern->size & 255) * 5;
        const uint16_t handle = M_Allocate(bytes);
        if (!m_Heap.sprite_buffer) {
            M_Allocate(9216);
            m_Heap.sprite_buffer = true;
        }
        M_Free(m_Heap.patterns[slot]);
        m_Heap.patterns[slot] = handle;
    }
    if (open) {
        M_CloseFile();
    }
}

void Heap_Begin(
    const GAMEPLAY_ASSETS *const assets, const BOMB_ASSETS *const bomb,
    const bool demo)
{
    memset(&m_Heap, 0, sizeof(m_Heap));
    m_Heap.active = true;
    m_Heap.top = M_PARAGRAPHS;
    for (size_t i = 0; i < ARRAY_SIZE(m_Heap.faces); i++) {
        m_Heap.faces[i] = assets->bosses.stages[i].faces.count;
    }
    if (demo) {
        M_Allocate(DEMO_INPUT_COUNT * 2);
    }
    M_Image(&assets->backdrop.image);
    M_Patterns(&assets->patterns, 0, 128);
    M_Allocate(8192);
    M_ReadFile();
    M_OpenFile();
    M_Allocate(0x438);
    M_CloseFile();
    M_Image(&bomb->illustration);
    if (bomb->shot_type == SHOT_TYPE_DEFENSE) {
        M_OpenFile();
        M_Allocate(0x1440);
        M_CloseFile();
    }
}

void Heap_LoadStage(
    const STAGE_ASSETS *const stage, const PATTERN_BANK *const patterns)
{
    if (!m_Heap.active) {
        return;
    }
    for (uint16_t slot = 193; slot-- > 128;) {
        M_Free(m_Heap.patterns[slot]);
        m_Heap.patterns[slot] = 0;
    }
    M_Patterns(
        patterns, stage->pattern_first,
        stage->pattern_first + stage->pattern_count);
    M_ReadFile();
    M_OpenFile();
    M_Free(m_Heap.tiles);
    m_Heap.tiles = M_Allocate((size_t)stage->background.tiles.count * 128);
    M_CloseFile();
    for (size_t i = 0; i < ARRAY_SIZE(m_Heap.columns); i++) {
        M_Free(m_Heap.columns[i]);
    }
    M_OpenFile();
    const uint16_t data = M_Allocate(stage->data.payload_size);
    M_CloseFile();
    for (size_t i = 0; i < ARRAY_SIZE(m_Heap.columns); i++) {
        m_Heap.columns[i] =
            M_Allocate((size_t)stage->data.declared_line_count * 2);
    }
    M_Free(data);
    M_ReadFile();
    M_Free(m_Heap.tiles);
    M_OpenFile();
    m_Heap.tiles = M_Allocate((size_t)m_Heap.faces[stage->stage] * 128);
    M_CloseFile();
}

void Heap_End(void)
{
    memset(&m_Heap, 0, sizeof(m_Heap));
}

void Heap_SelectPatterns(const PATTERN_BANK *const patterns)
{
    if (!m_Heap.active) {
        return;
    }
    for (uint16_t slot = 128; slot < PATTERN_LIMIT; slot++) {
        M_Free(m_Heap.patterns[slot]);
        m_Heap.patterns[slot] = 0;
    }
    M_Patterns(patterns, 128, patterns->next);
}

RESULT Heap_CopyPage(const uint8_t destination)
{
    FAIL_IF(
        m_Heap.active && m_Heap.top * 16u < 32000,
        "Insufficient page-copy scratch memory");
    Video_CopyPage(destination);
    return OK;
}
