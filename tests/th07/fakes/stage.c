// Implements th07/stage.h: records the tint in fake_Stage and draws no
// stage.
#include "th07/stage.h"

#include "tests/th07/fakes/fake.h"

STAGE g_Stage;
FAKE_STAGE fake_Stage;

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
