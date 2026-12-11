// Implements th08/enemy/ecl/vm.h: records the started subs and the runs in
// fake_Ecl, runs no script and fires nothing.
#include "tests/th08/fakes/fake.h"
#include "th08/enemy/ecl/vm.h"

#include "core/base/utils.h"
#include "stg/timer.h"

FAKE_ECL fake_Ecl;

void EnemyEcl_StartSub(ECL_STATE *const state, const int16_t sub)
{
    const int32_t index = MIN(fake_Ecl.start_count, FAKE_MAX_CALLS - 1);
    fake_Ecl.starts[index] = sub;
    fake_Ecl.start_count++;
    if (sub < 0) {
        return;
    }
    state->pc = 0;
    Timer_Set(&state->timer, 0);
    Timer_Set(&state->wait, 0);
    state->sub = sub;
}

ECL_RUN EnemyEcl_RunEnemy(ENEMY *const enemy)
{
    fake_Ecl.run_count++;
    return fake_Ecl.on_run != nullptr //
        ? fake_Ecl.on_run(enemy)
        : ECL_RUN_CONTINUE;
}

void EnemyEcl_Call(ENEMY *const enemy, const int32_t next, const int16_t sub)
{
}

void EnemyEcl_FireShot(ENEMY *const enemy, const ECL_INSTR *const instr)
{
}
