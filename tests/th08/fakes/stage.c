// Implements th08/stage.h: shows fake_Stage.state as g_Stage, records the
// tint in fake_Stage and draws no stage.
#include "th08/stage.h"

#include "tests/th08/fakes/fake.h"

FAKE_STAGE fake_Stage;
const STAGE *const g_Stage = &fake_Stage.state;

RESULT Stage_Register(void)
{
    return fake_Stage.on_register != nullptr ? fake_Stage.on_register() : OK;
}

void Stage_Remove(void)
{
    if (fake_Stage.on_remove != nullptr) {
        fake_Stage.on_remove();
    }
}

void Stage_SetTint(const uint32_t color)
{
    fake_Stage.tint = color;
}

void Stage_KeepTint(const uint32_t color)
{
    fake_Stage.tint = color;
    fake_Stage.state.tint.keep = true;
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

void Stage_UseSpellBackgrounds(const int32_t offset, const int32_t count)
{
    fake_Stage.state.spell_background.offset = offset;
    fake_Stage.state.spell_background.count = count;
}

void Stage_SetSpellBackgroundDraw(const STAGE_SPELL_DRAW draw)
{
    fake_Stage.state.spell_background.draw = draw;
}

void Stage_InterruptSpellBackgrounds(const int16_t interrupt)
{
    fake_Stage.state.spell_background.sprites[0].pending_interrupt = interrupt;
    fake_Stage.state.spell_background.sprites[1].pending_interrupt = interrupt;
}

void Stage_JumpToLabel(const int32_t label)
{
    fake_Stage.state.script.label = label;
}
