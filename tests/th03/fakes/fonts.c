#include "th03/assets/fonts.h"

RESULT Fonts_Load(TEXT_FONT *const font)
{
    font->rom = nullptr;
    return OK;
}

void Fonts_Free(TEXT_FONT *const font)
{
    font->rom = nullptr;
}
