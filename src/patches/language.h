#pragma once

#include "core/base/types.h"
#include "core/io/locale.h"

// Matches language codes such as "de", "pt_BR" or "zh-Hant" against the
// language of a language pack. Codes ignore ASCII case, and '_' equals '-'.

// Stands for the original language, which has no language pack.
#define PATCH_LANGUAGE_ORIGINAL "ja"

// Sets the size of a tag, NUL included.
#define PATCH_LANGUAGE_TAG_SIZE 32

#define PATCH_LANGUAGE_MAX_TAGS 2

// Writes the tags that code matches into tags, best first, in lowercase
// and with '-', and returns their number: the full tag, then the primary
// subtag ("pt_BR" gives "pt-br", "pt"). Chinese of China and Singapore
// gives "zh-hans" instead of its full tag, and of Taiwan, Hong Kong and
// Macao "zh-hant". An empty code, and one too long for a tag, give none.
int32_t Patch_GetLanguageTags(
    const char *code,
    char tags[PATCH_LANGUAGE_MAX_TAGS][PATCH_LANGUAGE_TAG_SIZE]);

// Writes the code of locale into code, such as "pt-BR", or an empty string
// for an unknown locale.
void Patch_GetLocaleCode(LOCALE locale, char code[PATCH_LANGUAGE_TAG_SIZE]);

// Returns whether pack_code, the language of a language pack, is tag.
// The comparison ignores case, and '_' equals '-'.
bool Patch_LanguageIs(const char *pack_code, const char *tag);

// Returns whether tag, as Patch_GetLanguageTags writes it, stands for the
// original language: its primary subtag is PATCH_LANGUAGE_ORIGINAL.
bool Patch_IsOriginalLanguage(const char *tag);
