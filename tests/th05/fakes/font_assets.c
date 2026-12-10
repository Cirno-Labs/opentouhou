#include "tests/th05/fakes/font_assets.h"

#include "th05/assets/loaders/font_assets.h"

#include <string.h>

static bool m_FailLoad;
static bool m_Loaded;

void FakeFontAssets_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

bool FakeFontAssets_IsLoaded(void)
{
    return m_Loaded;
}

RESULT FontAssets_Load(TEXT_FONT *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic font failure");
    m_Loaded = true;
    return OK;
}

void FontAssets_Free(TEXT_FONT *const font)
{
    memset(font, 0, sizeof(*font));
    m_Loaded = false;
}
