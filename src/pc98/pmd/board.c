#include "pc98/pmd/board.h"

#include "core/base/utils.h"

static const uint8_t m_PartOrder26[] = { 6, 7, 8, 0, 1, 2, 3, 4, 5, 10 };
static const uint8_t m_PartOrder86[] = {
    6, 7, 8, 3, 4, 5, 0, 1, 2, 11, 12, 13, 10,
};

static const PMD_BOARD_LAYOUT m_Layouts[] = {
    [PMD_BOARD_26] = {
        .part_order = m_PartOrder26,
        .part_count = ARRAY_SIZE(m_PartOrder26),
        .fm_voice_count = 3,
        .fm_bank_count = 1,
        .effect_part = 2,
        .fm3_extend_part = 3,
        .volume_down = 16,
    },
    [PMD_BOARD_86] = {
        .part_order = m_PartOrder86,
        .part_count = ARRAY_SIZE(m_PartOrder86),
        .fm_voice_count = 6,
        .fm_bank_count = 2,
        .effect_part = 5,
        .fm3_extend_part = 11,
        .volume_down = 0,
    },
    [PMD_BOARD_YMF288] = {
        .part_order = m_PartOrder86,
        .part_count = ARRAY_SIZE(m_PartOrder86),
        .fm_voice_count = 6,
        .fm_bank_count = 2,
        .effect_part = 5,
        .fm3_extend_part = 11,
        .volume_down = 0,
    },
};

const PMD_BOARD_LAYOUT *PmdBoard_GetLayout(const PMD_BOARD board)
{
    return &m_Layouts[board];
}
