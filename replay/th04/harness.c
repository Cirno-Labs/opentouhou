#include "replay/th04/harness.h"

#include "core/base/utils.h"

#define M_BINDING(name, mask) { #name, mask, nullptr },
static const BINDING m_Bindings[] = { TH04_BUTTONS(M_BINDING) };
#undef M_BINDING

#define M_COLUMN(name, kind) { #name, COLUMN_##kind },
static const COLUMN m_Columns[] = { TH04_CALC_FIELDS(M_COLUMN) };
#undef M_COLUMN

const HARNESS_GAME g_Th04Harness = {
    .id = "th04",
    .version = "jp-op-primitives-1",
    .frame_rate = 60.0,
    .width = 640,
    .height = 400,
    .draw_frames = 1,
    .bindings = m_Bindings,
    .binding_count = ARRAY_SIZE(m_Bindings),
    .columns = m_Columns,
    .column_count = ARRAY_SIZE(m_Columns),
    .columns_version = TH04_COLUMNS_VERSION,
};
