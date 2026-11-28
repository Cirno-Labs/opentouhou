#include "th02/demo.h"

#include "core/base/assert.h"

#include <string.h>

void Demo_ConfigureSession(TH02_SESSION *const session)
{
    static const uint8_t stages[] = { 3, 2, 1 };
    static const uint8_t shots[] = { 0, 2, 1 };
    ASSERT(session->demo_num >= 1 && session->demo_num <= 3);
    session->stage = stages[session->demo_num - 1];
    session->shot_type = shots[session->demo_num - 1];
    session->frame = 18;
}

void Demo_Begin(DEMO *const demo, const DEMO_RECORD *const record)
{
    memset(demo, 0, sizeof(*demo));
    demo->record = record;
}

bool Demo_Input(DEMO *const demo, uint16_t *const keys)
{
    if (!demo->ending) {
        ASSERT(demo->frame < DEMO_PLAY_COUNT);
        if (*keys == 0) {
            *keys = demo->record->keys[demo->frame++];
            if (demo->frame < DEMO_PLAY_COUNT) {
                return true;
            }
        }
        demo->ending = true;
    }
    *keys = 0;
    return false;
}
