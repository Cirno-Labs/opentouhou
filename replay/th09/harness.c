#include "replay/th09/harness.h"

#include "th09/buttons.h"

#include "core/base/utils.h"

// P1's buttons in the low half of the button word, P2's in the high half.
// A P2 binding is named with a p2_ prefix and drives the unprefixed action
// of P2's input.
static const BINDING m_Bindings[] = {
#define M_BINDING(name, mask, ...) { #name, mask, nullptr, 0 },
#define M_P2_BINDING(name, mask, ...)                                          \
    { "p2_" #name, (mask) << TH09_P2_SHIFT, #name, 1 },
#define M_STICK(...)
    BUTTONS_ACTIONS(M_BINDING, M_STICK) BUTTONS_ACTIONS(M_P2_BINDING, M_STICK)
#undef M_BINDING
#undef M_P2_BINDING
#undef M_STICK
};

#define M_COLUMN(name, kind) { #name, COLUMN_##kind },
static const COLUMN m_Columns[] = { TH09_CALC_FIELDS(M_COLUMN) };
#undef M_COLUMN

static_assert(ARRAY_SIZE(m_Columns) == TH09_COLUMN_COUNT);

const HARNESS_GAME g_Th09Harness = {
    .id = "th09",
    .version = "1.50a",
    .frame_rate = 60.0,
    .width = 640,
    .height = 480,
    .draw_frames = 60,
    .bindings = m_Bindings,
    .binding_count = ARRAY_SIZE(m_Bindings),
    .columns = m_Columns,
    .column_count = ARRAY_SIZE(m_Columns),
    .columns_version = 1,
    .shows_fps = true,
};
