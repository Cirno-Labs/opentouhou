#include "th02/demo.h"

#include "core/base/assert.h"

#include <string.h>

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
