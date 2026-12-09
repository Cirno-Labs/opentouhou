#include "th01/black_out.h"

void BlackOut_Begin(BLACK_OUT *const black_out)
{
    Colors_BeginFade(&black_out->fade, COLORS_FADE_BLACK_OUT);
    Wait_BeginEdge(&black_out->wait);
    Wait_Mask(true);
}

bool BlackOut_Tick(BLACK_OUT *const black_out)
{
    if (!Wait_EdgeReady(&black_out->wait)) {
        return false;
    }
    Colors_FadeStep(&black_out->fade);
    if (black_out->fade.remaining > 0) {
        Wait_BeginEdge(&black_out->wait);
        return false;
    }
    return true;
}
