#include "tests/th04/fakes/fonts.h"

#include "th04/assets/loaders/fonts.h"

#include <string.h>

static bool m_FailLoad;
static bool m_Loaded;

void FakeFonts_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

bool FakeFonts_IsLoaded(void)
{
    return m_Loaded;
}

RESULT Fonts_Load(TEXT_FONT *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic font failure");
    m_Loaded = true;
    return OK;
}

void Fonts_Free(TEXT_FONT *const font)
{
    memset(font, 0, sizeof(*font));
    m_Loaded = false;
}
