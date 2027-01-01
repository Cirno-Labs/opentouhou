#include "replay/th11/harness.h"

#include "th11/buttons.h"

#include "core/base/utils.h"

#include <stdio.h>

static const BINDING m_Bindings[] = {
#define M_BINDING(name, mask, ...) { #name, mask, nullptr, 0 },
#define M_STICK(...)
    BUTTONS_ACTIONS(M_BINDING, M_STICK) BUTTONS_DIGITS(M_BINDING)
#undef M_BINDING
#undef M_STICK
};

#define M_COLUMN(name, kind) { #name, COLUMN_##kind },
static const COLUMN m_Columns[] = { TH11_CALC_FIELDS(M_COLUMN) };
static const COLUMN m_Starts[] = { TH11_START_FIELDS(M_COLUMN) };
#undef M_COLUMN

static_assert(ARRAY_SIZE(m_Columns) == TH11_COLUMN_COUNT);
static_assert(ARRAY_SIZE(m_Starts) == TH11_START_COUNT);

const HARNESS_GAME g_Th11Harness = {
    .id = "th11",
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
    .columns_version = 2,
    .starts = m_Starts,
    .start_count = ARRAY_SIZE(m_Starts),
};

TH11_START Th11_Start(const START_VALUE *const starts, const size_t count)
{
    TH11_START start = {};
    for (size_t i = 0; i < count; i++) {
        switch (starts[i].field) {
        case TH11_START_rng_seed:
            start.rng_seed = (uint16_t)starts[i].value;
            break;
        case TH11_START_effect_rng_seed:
            start.effect_rng_seed = (uint16_t)starts[i].value;
            break;
        case TH11_START_stage_states:
            start.stage_states = starts[i].value;
            break;
        case TH11_START_continues:
            start.continues = starts[i].value;
            break;
        }
    }
    return start;
}

RESULT Th11_StageStatesName(
    const TH11_START *const start, char *const name, const size_t size)
{
    FAIL_IF(
        start->stage_states == 0
            || start->stage_states > TH11_STAGE_STATES_SLOTS,
        "stage_states names no replay slot: %u", start->stage_states);
    const int length =
        snprintf(name, size, "th11_%02u.rpy", start->stage_states);
    FAIL_IF(length < 0 || (size_t)length >= size, "replay name too long");
    return OK;
}

uint32_t Th11_ReadButtons(const bool ready, uint32_t (*const read)(void))
{
    return ready ? read() : 0;
}
