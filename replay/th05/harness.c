#include "replay/th05/harness.h"

#include "core/base/utils.h"

#define M_BINDING(name, mask) { #name, mask, nullptr, 0 },
static const BINDING m_Bindings[] = { TH05_BUTTONS(M_BINDING) };
#undef M_BINDING

#define M_COLUMN(name, kind) { #name, COLUMN_##kind },
static const COLUMN m_Columns[] = { TH05_CALC_FIELDS(M_COLUMN) };
#undef M_COLUMN

const HARNESS_GAME g_Th05Harness = {
    .id = "th05",
    .version = "jp-original",
    .frame_rate = 60.0,
    .width = 640,
    .height = 400,
    .draw_frames = 1,
    .bindings = m_Bindings,
    .binding_count = ARRAY_SIZE(m_Bindings),
    .columns = m_Columns,
    .column_count = ARRAY_SIZE(m_Columns),
    .columns_version = TH05_COLUMNS_VERSION,
};
