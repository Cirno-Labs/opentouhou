#include "th03/assets/fonts.h"

RESULT Fonts_Open(TEXT_FONT *const font)
{
    font->rom = nullptr;
    return OK;
}

void Fonts_Close(TEXT_FONT *const font)
{
    font->rom = nullptr;
}
