#include "th095/ascii.h"

#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 1

static ASCII_TEXT m_Text;
static CHAIN_ELEM m_CalcElem;

const ASCII_TEXT *const g_AsciiText = &m_Text;

static CHAIN_STATUS M_Calc(void *const arg)
{
    m_Text.update_count++;
    return CHAIN_CONTINUE;
}

RESULT Ascii_Register(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void Ascii_ResetUpdateCount(void)
{
    m_Text.update_count = 0;
}
