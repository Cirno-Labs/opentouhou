#include "replay/th03/harness.h"

#include "core/base/utils.h"

#include <string.h>

#define M_BINDING(name, mask) { #name, mask, nullptr, 0 },
#define M_ALIAS(name, action, mask) { #name, mask, #action, 0 },
static const BINDING m_Bindings[] = { TH03_BUTTONS(M_BINDING, M_ALIAS) };
#undef M_ALIAS
#undef M_BINDING

#define M_COLUMN(name, kind) { #name, COLUMN_##kind },
static const COLUMN m_Columns[] = { TH03_CALC_FIELDS(M_COLUMN) };
static const COLUMN m_Choices[] = { TH03_CHOICE_FIELDS(M_COLUMN) };
static const COLUMN m_Starts[] = { TH03_START_FIELDS(M_COLUMN) };
#undef M_COLUMN

const HARNESS_GAME g_Th03Harness = {
    .id = "th03",
    .version = "jp-original",
    .frame_rate = 60.0,
    .width = 640,
    .height = 400,
    .draw_frames = 1,
    .bindings = m_Bindings,
    .binding_count = ARRAY_SIZE(m_Bindings),
    .columns = m_Columns,
    .column_count = ARRAY_SIZE(m_Columns),
    .choices = m_Choices,
    .choice_count = ARRAY_SIZE(m_Choices),
    .columns_version = 3,
    .starts = m_Starts,
    .start_count = ARRAY_SIZE(m_Starts),
};

uint32_t Th03_ReferenceProfile(
    const STAGED_FILE *const files, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (strcmp(files[i].path, "yume.ref") == 0) {
            return TH03_REFERENCE_PROFILE_STAGED_SCORES;
        }
    }
    return TH03_REFERENCE_PROFILE_HDI;
}

void Th03_ApplyStart(
    const START_VALUE *const starts, const size_t count, SESSION *const session)
{
    for (size_t i = 0; i < count; i++) {
        const uint32_t value = starts[i].value;
        switch (starts[i].field) {
        case TH03_START_seed:
            session->seed = value;
            break;
        case TH03_START_mode:
            session->mode = (SESSION_MODE)(uint8_t)value;
            break;
        case TH03_START_p1_character:
            session->paletted[0] = (uint8_t)value;
            break;
        case TH03_START_p2_character:
            session->paletted[1] = (uint8_t)value;
            break;
        case TH03_START_rank:
            session->options.difficulty = (uint8_t)value;
            break;
        case TH03_START_music:
            session->options.music = (uint8_t)value;
            break;
        case TH03_START_keys:
            session->options.keys = (uint8_t)value;
            break;
        }
    }
}
