#include "core/text/ligatures.h"

#include "core/base/memory.h"
#include "core/base/utils.h"

#include <string.h>

#define M_TAG(a, b, c, d)                                                      \
    (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8)      \
     | (uint32_t)(d))

// The GSUB layout read here: big-endian 16-bit fields, and offsets from
// the start of the structure that holds them. A list is a 16-bit count
// and then its items. The header holds the version (1.0) and the offsets
// of the script, feature and lookup lists.
#define M_HEADER_SCRIPTS 4
#define M_HEADER_FEATURES 6
#define M_HEADER_LOOKUPS 8
// The script and feature lists hold records of a tag and an offset.
#define M_RECORD_SIZE 6
#define M_RECORD_OFFSET 4
// A script starts with the offset of its default language system, which
// holds a lookup order and a required feature before its feature list.
#define M_LANG_SYS_FEATURES 4
// A feature holds the offset of its parameters before its lookup list.
#define M_FEATURE_LOOKUPS 2
// A lookup holds its type and flags before its list of subtables.
#define M_LOOKUP_SUBTABLES 4
#define M_LOOKUP_LIGATURE 4
#define M_LOOKUP_EXTENSION 7
// An extension holds its format (1), the type it wraps and a 32-bit
// offset of the wrapped subtable.
#define M_EXTENSION_TYPE 2
#define M_EXTENSION_OFFSET 4
// A ligature subtable holds its format (1) and the offset of its coverage
// before the list of its ligature sets, one per covered glyph. A set is a
// list of ligatures, and a ligature holds its glyph before the list of
// its components, whose count includes the covered first one that the
// list leaves out.
#define M_LIGATURES_COVERAGE 2
#define M_LIGATURES_SETS 4
#define M_LIGATURE_COMPONENTS 2
// A coverage holds its format before a list of glyphs, in format 1, or of
// ranges of a first glyph, a last glyph and the first glyph's index.
#define M_COVERAGE_GLYPHS 1
#define M_COVERAGE_RANGES 2
#define M_COVERAGE_LIST 2
#define M_RANGE_SIZE 6
#define M_RANGE_LAST 2
#define M_RANGE_INDEX 4

// The features that Wine shapes Latin text with, in its order.
static const uint32_t m_Features[] = {
    M_TAG('l', 'o', 'c', 'l'), M_TAG('c', 'c', 'm', 'p'),
    M_TAG('r', 'l', 'i', 'g'), M_TAG('l', 'i', 'g', 'a'),
    M_TAG('c', 'l', 'i', 'g'),
};

struct TEXT_LIGATURES {
    uint8_t *table;
    size_t size;
    // The offsets of the ligature subtables in the table, lookup by
    // lookup: lookup i owns the subtables from lookup_ends[i - 1], or 0,
    // to lookup_ends[i].
    uint32_t *subtables;
    int32_t subtable_count;
    int32_t *lookup_ends;
    int32_t lookup_count;
};

// Reads the big-endian numbers of the table. A read past its end gives 0,
// which matches no glyph.
static uint32_t M_U16(const TEXT_LIGATURES *const ligatures, const size_t at)
{
    if (at > ligatures->size || ligatures->size - at < 2) {
        return 0;
    }
    const uint8_t *const p = ligatures->table + at;
    return ((uint32_t)p[0] << 8) | p[1];
}

static uint32_t M_U32(const TEXT_LIGATURES *const ligatures, const size_t at)
{
    return (M_U16(ligatures, at) << 16) | M_U16(ligatures, at + 2);
}

// Reads item i of the list of 16-bit items at list.
static uint32_t M_Item(
    const TEXT_LIGATURES *const ligatures, const size_t list, const uint32_t i)
{
    return M_U16(ligatures, list + 2 + (size_t)i * 2);
}

// Returns the offset of record i of the record list at list.
static size_t M_Record(const size_t list, const uint32_t i)
{
    return list + 2 + (size_t)i * M_RECORD_SIZE;
}

// Returns the offset of the default language system of the script tag in
// the script list at list, or 0.
static size_t M_FindLangSys(
    const TEXT_LIGATURES *const ligatures, const size_t list,
    const uint32_t tag)
{
    const uint32_t count = M_U16(ligatures, list);
    for (uint32_t i = 0; i < count; i++) {
        const size_t record = M_Record(list, i);
        if (M_U32(ligatures, record) != tag) {
            continue;
        }
        const size_t script = list + M_U16(ligatures, record + M_RECORD_OFFSET);
        const uint32_t lang_sys = M_U16(ligatures, script);
        return lang_sys != 0 ? script + lang_sys : 0;
    }
    return 0;
}

static void M_AddSubtable(TEXT_LIGATURES *const ligatures, const size_t at)
{
    ligatures->subtables = Mem_ReallocArr(
        ligatures->subtables, (size_t)ligatures->subtable_count + 1,
        sizeof(uint32_t));
    ligatures->subtables[ligatures->subtable_count++] = (uint32_t)at;
}

// Adds the ligature subtables of the lookup at lookup as one lookup.
static void M_AddLookup(TEXT_LIGATURES *const ligatures, const size_t lookup)
{
    const uint32_t type = M_U16(ligatures, lookup);
    const size_t list = lookup + M_LOOKUP_SUBTABLES;
    const uint32_t count = M_U16(ligatures, list);
    for (uint32_t i = 0; i < count; i++) {
        size_t subtable = lookup + M_Item(ligatures, list, i);
        if (type == M_LOOKUP_EXTENSION && M_U16(ligatures, subtable) == 1
            && M_U16(ligatures, subtable + M_EXTENSION_TYPE)
                == M_LOOKUP_LIGATURE) {
            subtable += M_U32(ligatures, subtable + M_EXTENSION_OFFSET);
        } else if (type != M_LOOKUP_LIGATURE) {
            continue;
        }
        M_AddSubtable(ligatures, subtable);
    }
    ligatures->lookup_ends = Mem_ReallocArr(
        ligatures->lookup_ends, (size_t)ligatures->lookup_count + 1,
        sizeof(int32_t));
    ligatures->lookup_ends[ligatures->lookup_count++] =
        ligatures->subtable_count;
}

static void M_ReadLookups(TEXT_LIGATURES *const ligatures)
{
    if (M_U16(ligatures, 0) != 1) {
        return;
    }
    const size_t scripts = M_U16(ligatures, M_HEADER_SCRIPTS);
    const size_t features = M_U16(ligatures, M_HEADER_FEATURES);
    const size_t lookups = M_U16(ligatures, M_HEADER_LOOKUPS);
    size_t lang_sys =
        M_FindLangSys(ligatures, scripts, M_TAG('l', 'a', 't', 'n'));
    if (lang_sys == 0) {
        lang_sys = M_FindLangSys(ligatures, scripts, M_TAG('D', 'F', 'L', 'T'));
    }
    if (lang_sys == 0) {
        return;
    }
    const uint32_t lookup_count = M_U16(ligatures, lookups);
    const size_t indices = lang_sys + M_LANG_SYS_FEATURES;
    const uint32_t feature_count = M_U16(ligatures, indices);
    for (size_t f = 0; f < ARRAY_SIZE(m_Features); f++) {
        for (uint32_t i = 0; i < feature_count; i++) {
            const uint32_t index = M_Item(ligatures, indices, i);
            const size_t record = M_Record(features, index);
            if (index >= M_U16(ligatures, features)
                || M_U32(ligatures, record) != m_Features[f]) {
                continue;
            }
            const size_t feature =
                features + M_U16(ligatures, record + M_RECORD_OFFSET);
            const size_t list = feature + M_FEATURE_LOOKUPS;
            const uint32_t count = M_U16(ligatures, list);
            for (uint32_t j = 0; j < count; j++) {
                const uint32_t lookup = M_Item(ligatures, list, j);
                if (lookup < lookup_count) {
                    const size_t at =
                        lookups + M_Item(ligatures, lookups, lookup);
                    M_AddLookup(ligatures, at);
                }
            }
        }
    }
}

RESULT TextLigatures_Load(
    const uint8_t *const gsub, const size_t size, TEXT_LIGATURES **const out)
{
    *out = nullptr;
    FAIL_IF(gsub == nullptr && size != 0, "Missing GSUB table");
    TEXT_LIGATURES *const ligatures = Mem_AllocZ(sizeof(*ligatures));
    ligatures->table = size != 0 ? Mem_Dup(gsub, size) : nullptr;
    ligatures->size = size;
    M_ReadLookups(ligatures);
    *out = ligatures;
    return OK;
}

// Returns the coverage index of glyph in the coverage table at coverage,
// or -1.
static int32_t M_Cover(
    const TEXT_LIGATURES *const ligatures, const size_t coverage,
    const uint32_t glyph)
{
    const uint32_t format = M_U16(ligatures, coverage);
    const size_t list = coverage + M_COVERAGE_LIST;
    const uint32_t count = M_U16(ligatures, list);
    for (uint32_t i = 0; i < count; i++) {
        if (format == M_COVERAGE_GLYPHS) {
            if (M_Item(ligatures, list, i) == glyph) {
                return (int32_t)i;
            }
        } else if (format == M_COVERAGE_RANGES) {
            const size_t range = list + 2 + (size_t)i * M_RANGE_SIZE;
            const uint32_t start = M_U16(ligatures, range);
            if (glyph >= start
                && glyph <= M_U16(ligatures, range + M_RANGE_LAST)) {
                return (int32_t)(M_U16(ligatures, range + M_RANGE_INDEX) + glyph
                                 - start);
            }
        }
    }
    return -1;
}

// Forms the first ligature of the subtable at subtable that starts at
// glyphs[at]: puts it there and returns the count of its components, or 0.
static int32_t M_Form(
    const TEXT_LIGATURES *const ligatures, const size_t subtable,
    uint32_t *const glyphs, const int32_t at, const int32_t count)
{
    if (M_U16(ligatures, subtable) != 1) {
        return 0;
    }
    const size_t coverage =
        subtable + M_U16(ligatures, subtable + M_LIGATURES_COVERAGE);
    const int32_t covered = M_Cover(ligatures, coverage, glyphs[at]);
    const size_t sets = subtable + M_LIGATURES_SETS;
    if (covered < 0 || (uint32_t)covered >= M_U16(ligatures, sets)) {
        return 0;
    }
    const size_t set = subtable + M_Item(ligatures, sets, (uint32_t)covered);
    const uint32_t ligature_count = M_U16(ligatures, set);
    for (uint32_t i = 0; i < ligature_count; i++) {
        const size_t ligature = set + M_Item(ligatures, set, i);
        const size_t list = ligature + M_LIGATURE_COMPONENTS;
        const int32_t components = (int32_t)M_U16(ligatures, list);
        if (components < 1 || components > count - at) {
            continue;
        }
        bool matched = true;
        for (int32_t j = 1; j < components && matched; j++) {
            const uint32_t component =
                M_Item(ligatures, list, (uint32_t)(j - 1));
            matched = component == glyphs[at + j];
        }
        if (matched) {
            glyphs[at] = M_U16(ligatures, ligature);
            return components;
        }
    }
    return 0;
}

int32_t TextLigatures_Apply(
    const TEXT_LIGATURES *const ligatures, uint32_t *const glyphs,
    int32_t count)
{
    int32_t first = 0;
    for (int32_t lookup = 0; lookup < ligatures->lookup_count; lookup++) {
        const int32_t end = ligatures->lookup_ends[lookup];
        for (int32_t at = 0; at < count; at++) {
            for (int32_t s = first; s < end; s++) {
                const int32_t components = M_Form(
                    ligatures, ligatures->subtables[s], glyphs, at, count);
                if (components > 1) {
                    memmove(
                        glyphs + at + 1, glyphs + at + components,
                        (size_t)(count - at - components) * sizeof(*glyphs));
                    count -= components - 1;
                }
                if (components > 0) {
                    break;
                }
            }
        }
        first = end;
    }
    return count;
}

void TextLigatures_Free(TEXT_LIGATURES *const ligatures)
{
    if (ligatures != nullptr) {
        Mem_Free(ligatures->table);
        Mem_Free(ligatures->subtables);
        Mem_Free(ligatures->lookup_ends);
        Mem_Free(ligatures);
    }
}
