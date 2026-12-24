#include "th06/strings.h"

// Each default is one array, so that an entry of g_Strings that holds it
// is the same pointer as in m_Defaults.
#define M_TEXT(id_, text_) static const char m_Text##id_[] = text_;
#define M_DEFAULT(id_, text_) [STRING_##id_] = m_Text##id_,
#define M_NAME(id_, text_) [STRING_##id_] = #id_,

STRINGS(M_TEXT)

static const char *const m_Defaults[STRING_COUNT] = { STRINGS(M_DEFAULT) };
static const char *const m_Names[STRING_COUNT] = { STRINGS(M_NAME) };

const char *g_Strings[STRING_COUNT] = { STRINGS(M_DEFAULT) };

void Strings_Load(const TRANSLATION *const translation)
{
    Translation_LoadStrings(
        translation, m_Names, m_Defaults, STRING_COUNT, g_Strings);
}

void Strings_Free(void)
{
    Translation_FreeStrings(m_Defaults, STRING_COUNT, g_Strings);
}
