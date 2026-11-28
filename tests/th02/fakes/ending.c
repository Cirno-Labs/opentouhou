#include "th02/screens/ending.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

void Ending_DrawImage(const ENDING_IMAGES *images, ENDING_IMAGE image)
{
    Fake_Called("Ending_DrawImage");
}

void Ending_ApplyImagePalette(const ENDING_IMAGES *images, ENDING_IMAGE image)
{
    Fake_Called("Ending_ApplyImagePalette");
}

void Ending_RecolorImage(const ENDING_IMAGES *images, ENDING_COLOR color)
{
    Fake_Called("Ending_RecolorImage");
}

void Ending_ClearText(void)
{
    Fake_Called("Ending_ClearText");
}

void Ending_PutText(
    const DRAW_TEXT *line, uint16_t bytes, int16_t left, int16_t top,
    uint16_t style)
{
    Fake_Called("Ending_PutText");
}

void Ending_BeginText(
    ENDING_TEXT *text, const DRAW_TEXT *line, int16_t left, int16_t top,
    uint16_t length, uint16_t frames_per_pair, uint16_t style,
    bool fast_forward)
{
    Fake_Called("Ending_BeginText");
}

ENDING_TEXT_EVENT Ending_StepText(ENDING_TEXT *text, const TH02_INPUT *sample)
{
    Fake_Called("Ending_StepText");
    return (ENDING_TEXT_EVENT) {};
}

void Ending_BeginRotation(
    ENDING_ROTATION *rotation, uint8_t speed, uint8_t angle)
{
    Fake_Called("Ending_BeginRotation");
}

bool Ending_StepRotation(ENDING_ROTATION *rotation)
{
    Fake_Called("Ending_StepRotation");
    return Fake_GetReturn("Ending_StepRotation", 0) != 0;
}

void Ending_DrawStage(
    const ENDING_IMAGES *images, ENDING_IMAGE image, bool apply_palette)
{
    Fake_Called("Ending_DrawStage");
}

void Ending_CopyQuarter(
    int16_t left, int16_t top, uint8_t quarter, int16_t source_top,
    int16_t rows)
{
    Fake_Called("Ending_CopyQuarter");
}

void Ending_DrawCredits(const ENDING_LABELS *labels, ENDING_CREDIT section)
{
    Fake_Called("Ending_DrawCredits");
}

void Ending_DrawVerdictRow(
    const ENDING_LABELS *labels, const ENDING_TEXT_SCRIPT *titles,
    const GAIJI *gaiji, const TH02_SESSION *session, uint8_t row,
    uint16_t style)
{
    Fake_Called("Ending_DrawVerdictRow");
}

RESULT Ending_LoadRevealMasks(VFS *files, ENDING_REVEAL_MASKS *out)
{
    Fake_Called("Ending_LoadRevealMasks");
    return Fake_GetReturn("Ending_LoadRevealMasks", 0) != 0
        ? FAIL("Ending_LoadRevealMasks fake failure")
        : OK;
}

void Ending_BeginReveal(
    ENDING_REVEAL *reveal, const ENDING_REVEAL_MASKS *masks, int16_t left,
    int16_t top, uint16_t columns)
{
    Fake_Called("Ending_BeginReveal");
}

bool Ending_StepReveal(ENDING_REVEAL *reveal)
{
    Fake_Called("Ending_StepReveal");
    return Fake_GetReturn("Ending_StepReveal", 0) != 0;
}

void Ending_InitCredits(void)
{
    Fake_Called("Ending_InitCredits");
}

void Ending_BeginCredits(const ENDING_ASSETS *assets)
{
    Fake_Called("Ending_BeginCredits");
}

bool Ending_UpdateCredits(
    const TH02_INPUT *input, bool music_active, uint16_t measure)
{
    Fake_Called("Ending_UpdateCredits");
    return Fake_GetReturn("Ending_UpdateCredits", 0) != 0;
}

void Ending_InitStory(void)
{
    Fake_Called("Ending_InitStory");
}

void Ending_BeginStory(
    const ENDING_ASSETS *assets, const TH02_SESSION *session, STORY_AUDIO music,
    void *music_context)
{
    Fake_Called("Ending_BeginStory");
}

bool Ending_UpdateStory(
    const TH02_INPUT *input, bool music_active, uint16_t measure)
{
    Fake_Called("Ending_UpdateStory");
    return Fake_GetReturn("Ending_UpdateStory", 0) != 0;
}

void Ending_InitVerdict(void)
{
    Fake_Called("Ending_InitVerdict");
}

void Ending_BeginVerdict(
    const ENDING_ASSETS *assets, const TH02_SESSION *session,
    ENDING_STORY route, uint16_t style)
{
    Fake_Called("Ending_BeginVerdict");
}

bool Ending_UpdateVerdict(const TH02_INPUT *input)
{
    Fake_Called("Ending_UpdateVerdict");
    return Fake_GetReturn("Ending_UpdateVerdict", 0) != 0;
}

void Ending_Init(void)
{
    Fake_Called("Ending_Init");
}

void Ending_Begin(
    const ENDING_ASSETS *assets, const TH02_SESSION *session, STORY_AUDIO music,
    void *music_context, bool extra_unlocked)
{
    Fake_Called("Ending_Begin");
}

bool Ending_Update(const TH02_INPUT *input, bool music_active, uint16_t measure)
{
    Fake_Called("Ending_Update");
    return Fake_GetReturn("Ending_Update", 0) != 0;
}

RESULT Ending_Load(
    VFS *files, const DRAW_TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out)
{
    Fake_Called("Ending_Load");
    return Fake_GetReturn("Ending_Load", 0) != 0
        ? FAIL("Ending_Load fake failure")
        : OK;
}
