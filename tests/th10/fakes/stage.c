// Implements th10/stage.h: loads no background, and hides the objects of
// g_Stage.
#include "th10/stage.h"

static STAGE m_Stage;

const STAGE *g_Stage = &m_Stage;

RESULT Stage_Load(const int32_t stage)
{
    return OK;
}

RESULT Stage_Register(void)
{
    return OK;
}

void Stage_BeginFade(void)
{
}

void Stage_FreeFaded(void)
{
}

void Stage_Remove(void)
{
}

void Stage_HideObjects(const bool hidden)
{
    m_Stage.objects_hidden = hidden;
}
