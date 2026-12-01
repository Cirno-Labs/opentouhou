#include "th02/screens/bonus.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

void Bonus_Init(void)
{
    Fake_Called("Bonus_Init");
}

BONUS_RESULT Bonus_Begin(
    const BONUS_ASSETS *assets, const BONUS_RUN *run, bool extra, uint8_t waits,
    const INPUT_SAMPLE *input)
{
    Fake_Called("Bonus_Begin");
    return (BONUS_RESULT) {};
}

BONUS_EVENTS Bonus_Update(const INPUT_SAMPLE *input)
{
    Fake_Called("Bonus_Update");
    return (BONUS_EVENTS) {
        .complete = Fake_GetReturn("Bonus_Update", 0) != 0,
    };
}
