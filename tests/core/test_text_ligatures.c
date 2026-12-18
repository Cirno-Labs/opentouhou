#include "tests/test.h"

#include "core/text/ligatures.h"

#include <string.h>

// A GSUB table for the script latn: the feature liga forms "ffi" (100) and
// "fi" (101) from f (10) and i (11) through an extension lookup, and the
// feature dlig forms "xx" (300) from x (12).
// Where the ligature fi ends in m_Gsub: a table cut before it forms
// nothing.
#define M_FI_END 122
// The last letter of the tag latn in m_Gsub's script list.
#define M_SCRIPT_TAG_LAST 15

// clang-format off
static const uint8_t m_Gsub[] = {
    // Header: version 1.0, script list, feature list, lookup list.
    0x00, 0x01, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x20, 0x00, 0x3a,
    // Script list (10): latn.
    0x00, 0x01, 'l', 'a', 't', 'n', 0x00, 0x08,
    // Script (18) and its default language system (22): features 0, 1.
    0x00, 0x04, 0x00, 0x00,
    0x00, 0x00, 0xff, 0xff, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01,
    // Feature list (32): liga (46) uses lookup 1 and dlig (52) lookup 0.
    0x00, 0x02, 'l', 'i', 'g', 'a', 0x00, 0x0e, 'd', 'l', 'i', 'g', 0x00, 0x14,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
    // Lookup list (58).
    0x00, 0x02, 0x00, 0x06, 0x00, 0x0e,
    // Lookup 0 (64): the ligatures at 122.
    0x00, 0x04, 0x00, 0x00, 0x00, 0x01, 0x00, 0x3a,
    // Lookup 1 (72): an extension (80) of the ligatures at 88.
    0x00, 0x07, 0x00, 0x00, 0x00, 0x01, 0x00, 0x08,
    0x00, 0x01, 0x00, 0x04, 0x00, 0x00, 0x00, 0x08,
    // Ligatures (88), coverage (96) and set (102) of f: ffi, fi.
    0x00, 0x01, 0x00, 0x08, 0x00, 0x01, 0x00, 0x0e,
    0x00, 0x01, 0x00, 0x01, 0x00, 0x0a,
    0x00, 0x02, 0x00, 0x06, 0x00, 0x0e,
    0x00, 0x64, 0x00, 0x03, 0x00, 0x0a, 0x00, 0x0b,
    0x00, 0x65, 0x00, 0x02, 0x00, 0x0b,
    // Ligatures (122), coverage (130) and set (136) of x: xx.
    0x00, 0x01, 0x00, 0x08, 0x00, 0x01, 0x00, 0x0e,
    0x00, 0x01, 0x00, 0x01, 0x00, 0x0c,
    0x00, 0x01, 0x00, 0x04,
    0x01, 0x2c, 0x00, 0x02, 0x00, 0x0c,
};
// clang-format on

static TEXT_LIGATURES *M_Load(const uint8_t *const gsub, const size_t size)
{
    TEXT_LIGATURES *ligatures = nullptr;
    CHECK(IS_OK(TextLigatures_Load(gsub, size, &ligatures)));
    CHECK(ligatures != nullptr);
    return ligatures;
}

TEST(liga_forms_the_longest_ligature_first)
{
    TEXT_LIGATURES *const ligatures = M_Load(m_Gsub, sizeof(m_Gsub));
    uint32_t glyphs[] = { 10, 10, 11, 12, 10, 11, 10, 12 };
    const int32_t count = TextLigatures_Apply(ligatures, glyphs, 8);
    CHECK_EQ_INT(count, 5);
    const uint32_t expected[] = { 100, 12, 101, 10, 12 };
    for (int32_t i = 0; i < 5; i++) {
        CHECK_EQ_INT(glyphs[i], expected[i]);
    }
    TextLigatures_Free(ligatures);
}

TEST(other_features_form_nothing)
{
    TEXT_LIGATURES *const ligatures = M_Load(m_Gsub, sizeof(m_Gsub));
    uint32_t glyphs[] = { 12, 12 };
    CHECK_EQ_INT(TextLigatures_Apply(ligatures, glyphs, 2), 2);
    CHECK_EQ_INT(glyphs[0], 12);
    CHECK_EQ_INT(glyphs[1], 12);
    TextLigatures_Free(ligatures);
}

TEST(a_ligature_needs_all_its_components)
{
    TEXT_LIGATURES *const ligatures = M_Load(m_Gsub, sizeof(m_Gsub));
    uint32_t glyphs[] = { 10, 10 };
    CHECK_EQ_INT(TextLigatures_Apply(ligatures, glyphs, 2), 2);
    CHECK_EQ_INT(glyphs[0], 10);
    CHECK_EQ_INT(glyphs[1], 10);
    TextLigatures_Free(ligatures);
}

TEST(a_cut_table_forms_no_cut_ligature)
{
    for (size_t size = 0; size < sizeof(m_Gsub); size++) {
        TEXT_LIGATURES *const ligatures = M_Load(m_Gsub, size);
        uint32_t glyphs[] = { 10, 11 };
        const int32_t count = TextLigatures_Apply(ligatures, glyphs, 2);
        CHECK_EQ_INT(count, size < M_FI_END ? 2 : 1);
        TextLigatures_Free(ligatures);
    }
}

TEST(a_table_without_latin_forms_nothing)
{
    uint8_t gsub[sizeof(m_Gsub)];
    memcpy(gsub, m_Gsub, sizeof(gsub));
    gsub[M_SCRIPT_TAG_LAST] = 'm';
    TEXT_LIGATURES *const ligatures = M_Load(gsub, sizeof(gsub));
    uint32_t glyphs[] = { 10, 11 };
    CHECK_EQ_INT(TextLigatures_Apply(ligatures, glyphs, 2), 2);
    CHECK_EQ_INT(glyphs[0], 10);
    TextLigatures_Free(ligatures);
}
