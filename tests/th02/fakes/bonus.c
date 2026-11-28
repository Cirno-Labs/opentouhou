#include "th02/screens/bonus.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

STAGE_BONUS_VIEW Bonus_View(const STAGE_BONUS_ASSETS *assets)
{
    Fake_Called("Bonus_View");
    return (STAGE_BONUS_VIEW) {};
}

void Bonus_Init(void)
{
    Fake_Called("Bonus_Init");
}

STAGE_BONUS_RESULT Bonus_Grant(
    const STAGE_BONUS_RUN *run, bool extra, const STAGE_BONUS_VIEW *view)
{
    Fake_Called("Bonus_Grant");
    return (STAGE_BONUS_RESULT) {};
}

STAGE_BONUS_RESULT Bonus_Begin(
    const STAGE_BONUS_ASSETS *assets, const STAGE_BONUS_RUN *run, bool extra,
    uint8_t waits, const INPUT_SAMPLE *input)
{
    Fake_Called("Bonus_Begin");
    return (STAGE_BONUS_RESULT) {};
}

bool Bonus_Update(const INPUT_SAMPLE *input)
{
    Fake_Called("Bonus_Update");
    return Fake_GetReturn("Bonus_Update", 0) != 0;
}
