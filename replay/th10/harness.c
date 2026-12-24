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
static const COLUMN m_Starts[] = { TH10_START_FIELDS(M_COLUMN) };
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
    .starts = m_Starts,
    .start_count = ARRAY_SIZE(m_Starts),
};

TH10_START Th10_Start(const START_VALUE *const starts, const size_t count)
{
    TH10_START start = {};
    for (size_t i = 0; i < count; i++) {
        const uint16_t value = (uint16_t)starts[i].value;
        switch (starts[i].field) {
        case TH10_START_rng_seed:
            start.rng_seed = value;
            break;
        case TH10_START_effect_rng_seed:
            start.effect_rng_seed = value;
            break;
        }
    }
    return start;
}
