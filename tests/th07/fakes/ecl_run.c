// Implements th07/ecl/run.h: records the started subs in fake_EclRun and
// runs no script.
#include "tests/th07/fakes/fake.h"
#include "th07/ecl/run.h"

#include "core/base/utils.h"
#include "stg/timer.h"

FAKE_ECL_RUN fake_EclRun;

void Ecl_StartSub(ECL_STATE *const state, const int16_t sub)
{
    state->pc = 0;
    Timer_Set(&state->timer, 0);
    Timer_Set(&state->wait, 0);
    state->sub = sub;
    const int32_t index = MIN(fake_EclRun.start_count, FAKE_MAX_CALLS - 1);
    fake_EclRun.starts[index] = sub;
    fake_EclRun.start_count++;
}

ECL_RUN Ecl_RunEnemy(ENEMY *const enemy)
{
    fake_EclRun.run_count++;
    return fake_EclRun.on_run != nullptr ? fake_EclRun.on_run(enemy)
                                         : ECL_RUN_CONTINUE;
}
