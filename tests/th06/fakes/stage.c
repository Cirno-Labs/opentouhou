// Implements th06/stage.h: shows fake_Stage.state as g_Stage and draws no
// stage.
#include "th06/stage.h"

#include "tests/th06/fakes/fake.h"

FAKE_STAGE fake_Stage;
const STAGE *const g_Stage = &fake_Stage.state;

RESULT Stage_Register(void)
{
    return OK;
}

void Stage_Remove(void)
{
}

GFX_FOG Stage_GetFog(const float begin, const float end)
{
    return (GFX_FOG) { .begin = begin, .end = end };
}

void Stage_StartSpellCard(void)
{
    fake_Stage.state.spell_card.state = 1;
    fake_Stage.state.spell_card.frames = 0;
}

void Stage_EndSpellCard(void)
{
    fake_Stage.state.spell_card.state = 0;
}

void Stage_Resume(void)
{
    fake_Stage.state.script.resume = true;
}
