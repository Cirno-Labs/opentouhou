#include "tests/th03/fakes/input.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

INPUT_FRAME fake_Input;
FAKE_KEPT fake_Kept;
INPUT_SAMPLE fake_Samples[2];
const INPUT_FRAME *const g_Input = &fake_Input;
const INPUT_FRAME *const g_InputKept = &fake_Kept.frame;
const INPUT_SAMPLE *const g_InputSamples = fake_Samples;
const INPUT_SCHEMA g_InputSchema = {};

void Input_Store(const INPUT_SAMPLE samples[2])
{
    Fake_Called("Input_Store");
}

uint16_t Input_Sense(const INPUT_SAMPLE *const sample)
{
    Fake_Called("Input_Sense");
    return 0;
}

bool Input_HasLogoKey(const INPUT_SAMPLE *const sample)
{
    Fake_Called("Input_HasLogoKey");
    return false;
}

static void M_Keep(const INPUT_FRAME *const frame, const bool interface_input)
{
    Fake_Called("Input_Keep");
    fake_Kept = (FAKE_KEPT) {
        .frame = *frame,
        .interface_input = interface_input,
    };
}

void Input_Keep(const INPUT_FRAME *const frame)
{
    M_Keep(frame, false);
}

void Input_KeepMerged(const INPUT_FRAME *const frame)
{
    M_Keep(frame, true);
}

void Input_Clear(void)
{
    Fake_Called("Input_Clear");
    memset(&fake_Kept, 0, sizeof(fake_Kept));
}

void Input_ClearSingle(void)
{
    Fake_Called("Input_ClearSingle");
    fake_Kept.frame.single = 0;
}
