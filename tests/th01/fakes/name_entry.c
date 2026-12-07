#include "th01/name_entry.h"

#include "tests/th01/fakes/fake.h"

void NameEntry_Begin(
    const NAME_ENTRY_ASSETS *assets, NAME_ENTRY_CONTEXT context,
    int32_t difficulty, const HIGH_SCORE *entry)
{
    Fake_Called("NameEntry_Begin");
}

bool NameEntry_Tick(const INPUT_SAMPLE *input)
{
    Fake_Called("NameEntry_Tick");
    return Fake_GetReturn("NameEntry_Tick", false) != 0;
}

bool NameEntry_OnInput(void)
{
    Fake_Called("NameEntry_OnInput");
    return Fake_GetReturn("NameEntry_OnInput", false) != 0;
}

void NameEntry_End(void)
{
    Fake_Called("NameEntry_End");
}
