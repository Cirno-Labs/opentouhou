// Implements th07/ecl/ecl.h: records the started subs in fake_Ecl and
// runs no script.
#include "th07/ecl.h"

#include "tests/th07/fakes/fake.h"

#include "core/base/utils.h"
#include "stg/timer.h"

FAKE_ECL fake_Ecl;

void Ecl_StartSub(ECL_STATE *const state, const int16_t sub)
{
    state->pc = 0;
    Timer_Set(&state->timer, 0);
    Timer_Set(&state->wait, 0);
    state->sub = sub;
    const int32_t index = MIN(fake_Ecl.start_count, FAKE_MAX_CALLS - 1);
    fake_Ecl.starts[index] = sub;
    fake_Ecl.start_count++;
}

ECL_RUN Ecl_RunEnemy(ENEMY *const enemy)
{
    fake_Ecl.run_count++;
    return fake_Ecl.on_run != nullptr ? fake_Ecl.on_run(enemy)
                                      : ECL_RUN_CONTINUE;
}
