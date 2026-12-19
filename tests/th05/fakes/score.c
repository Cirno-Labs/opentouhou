#include "tests/th05/fakes/score.h"

SCORE fake_Score;
const SCORE *const g_Score = &fake_Score;

RESULT Score_Begin(CHARACTER character, uint8_t rank, const uint8_t best[8])
{
    return OK;
}

void Score_End(void)
{
}

void Score_Reset(void)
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

void Score_UpdateAndDraw(void)
{
}

SCORE_EXTEND_RESULT Score_CheckExtend(uint16_t extend_point_items)
{
    return (SCORE_EXTEND_RESULT)0;
}
