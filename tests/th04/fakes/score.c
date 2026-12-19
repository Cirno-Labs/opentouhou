#include "tests/th04/fakes/score.h"

SCORE fake_Score;
const SCORE *const g_Score = &fake_Score;

RESULT Score_Begin(CHARACTER character, uint8_t rank)
{
    return OK;
}

void Score_End(void)
{
}

void Score_Continue(void)
{
}

void Score_DisableExtends(void)
{
}

void Score_Add(uint32_t points)
{
}

void Score_AddGraze(void)
{
}

SCORE_EXTEND_RESULT Score_UpdateAndDraw(void)
{
    return (SCORE_EXTEND_RESULT)0;
}
