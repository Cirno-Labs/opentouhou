#include "replay/th10/harness.h"

#include "th10/buttons.h"

#include "core/base/utils.h"

static const BINDING m_Bindings[] = {
#define M_BINDING(name, mask, ...) { #name, mask, nullptr, 0 },
#define M_STICK(...)
    BUTTONS_ACTIONS(M_BINDING, M_STICK)
    // The digit keys, after the buttons.
    BUTTONS_DIGITS(M_BINDING)
#undef M_BINDING
#undef M_STICK
};

#define M_COLUMN(name, kind) { #name, COLUMN_##kind },
static const COLUMN m_Columns[] = { TH10_CALC_FIELDS(M_COLUMN) };
#undef M_COLUMN

static_assert(ARRAY_SIZE(m_Columns) == TH10_COLUMN_COUNT);

const HARNESS_GAME g_Th10Harness = {
    .id = "th10",
    .version = "1.00a",
    .frame_rate = 60.0,
    .width = 640,
    .height = 480,
    .draw_frames = 60,
    .shows_fps = true,
    .bindings = m_Bindings,
    .binding_count = ARRAY_SIZE(m_Bindings),
    .columns = m_Columns,
    .column_count = ARRAY_SIZE(m_Columns),
    .columns_version = 5,
};
