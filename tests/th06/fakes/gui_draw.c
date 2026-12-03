// Implements th06/gui/draw.h: adds no element and draws nothing.
#include "th06/gui.h"

RESULT Gui_RegisterDraw(void)
{
    return OK;
}

void Gui_RemoveDraw(void)
{
}

CHAIN_STATUS Gui_Draw(void)
{
    return CHAIN_CONTINUE;
}
