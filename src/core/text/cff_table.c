#include "core/text/cff_table.h"

#include "core/base/memory.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// The CFF layout read here: a header of major version 1 whose third byte
// is its size, then the Name, Top DICT, String and Global Subr INDEXes.
// An INDEX is a 16-bit count, then offSize, the byte size of each offset,
// then count + 1 offsets that count from 1 at the byte before its data.
#define M_HEADER_SIZE 2
// DICT operators: two-byte ones are 12 and a second byte, here 1200 plus
// that byte.
#define M_ESCAPE(op_) (1200 + (op_))
#define M_DICT_BLUE_VALUES 6
#define M_DICT_OTHER_BLUES 7
#define M_DICT_STD_HW 10
#define M_DICT_STD_VW 11
#define M_DICT_CHARSTRINGS 17
#define M_DICT_PRIVATE 18
#define M_DICT_SUBRS 19
#define M_DICT_CHARSTRING_TYPE M_ESCAPE(6)
#define M_DICT_BLUE_SCALE M_ESCAPE(9)
#define M_DICT_BLUE_SHIFT M_ESCAPE(10)
#define M_DICT_BLUE_FUZZ M_ESCAPE(11)
#define M_DICT_STEM_SNAP_H M_ESCAPE(12)
#define M_DICT_STEM_SNAP_V M_ESCAPE(13)
#define M_DICT_FD_ARRAY M_ESCAPE(36)
#define M_DICT_FD_SELECT M_ESCAPE(37)
// The most operands of a DICT operator.
#define M_MAX_OPERANDS 48

// The items of an INDEX: item i lies at offsets [i] to [i + 1] counted
// from data.
typedef struct {
    size_t offsets;
    size_t data;
    int32_t count;
    int32_t offset_size;
} M_INDEX;

// A Private DICT's values and its local subroutines.
typedef struct {
    TEXT_CFF_TABLE_PRIVATE values;
    M_INDEX subrs;
} M_PRIVATE;

struct TEXT_CFF_TABLE {
    uint8_t *bytes;
    size_t size;
    M_INDEX charstrings;
    M_INDEX global_subrs;
    // One Private DICT, or one per Font DICT of a CID-keyed font, which
    // fd_select assigns to the glyphs.
    M_PRIVATE *privates;
    int32_t private_count;
    size_t fd_select;
};

static uint32_t M_Read(
    const TEXT_CFF_TABLE *const table, const size_t at, const int32_t bytes)
{
    uint32_t value = 0;
    for (int32_t i = 0; i < bytes; i++) {
        value = (value << 8) | table->bytes[at + (size_t)i];
    }
    return value;
}

static bool M_Fits(
    const TEXT_CFF_TABLE *const table, const size_t at, const size_t length)
{
    return at <= table->size && length <= table->size - at;
}

// Reads the INDEX at at into index and gives the offset after it in end.
static RESULT M_ReadIndex(
    const TEXT_CFF_TABLE *const table, const size_t at, M_INDEX *const index,
    size_t *const end)
{
    FAIL_IF(!M_Fits(table, at, 2), "Cut CFF INDEX");
    *index = (M_INDEX) { .count = (int32_t)M_Read(table, at, 2) };
    if (index->count == 0) {
        *end = at + 2;
        return OK;
    }
    FAIL_IF(!M_Fits(table, at, 3), "Cut CFF INDEX");
    index->offset_size = (int32_t)table->bytes[at + 2];
    FAIL_IF(
        index->offset_size < 1 || index->offset_size > 4,
        "Invalid CFF INDEX offset size");
    index->offsets = at + 3;
    const size_t offsets_size =
        ((size_t)index->count + 1) * (size_t)index->offset_size;
    FAIL_IF(!M_Fits(table, index->offsets, offsets_size), "Cut CFF INDEX");
    index->data = index->offsets + offsets_size - 1;
    const size_t last = index->offsets + offsets_size - index->offset_size;
    const uint32_t data_end = M_Read(table, last, index->offset_size);
    FAIL_IF(!M_Fits(table, index->data, data_end), "Cut CFF INDEX");
    *end = index->data + data_end;
    return OK;
}

// Gives the place of item i of index in start and length.
static RESULT M_GetItem(
    const TEXT_CFF_TABLE *const table, const M_INDEX *const index,
    const int32_t i, size_t *const start, size_t *const length)
{
    FAIL_IF(i < 0 || i >= index->count, "CFF INDEX item %d is missing", i);
    const int32_t size = index->offset_size;
    const size_t at = index->offsets + (size_t)i * (size_t)size;
    const uint32_t first = M_Read(table, at, size);
    const uint32_t next = M_Read(table, at + (size_t)size, size);
    FAIL_IF(
        first == 0 || next < first
            || !M_Fits(table, index->data + first, next - first),
        "Invalid CFF INDEX offsets");
    *start = index->data + first;
    *length = next - first;
    return OK;
}

// Reads a DICT real number, nibbles of BCD, at at and moves at past it.
static RESULT M_ReadReal(
    const TEXT_CFF_TABLE *const table, size_t *const at, const size_t end,
    double *const out)
{
    double mantissa = 0.0;
    double scale = 1.0;
    bool fraction = false;
    bool negative = false;
    int32_t exponent = 0;
    int32_t exponent_sign = 0;
    while (true) {
        FAIL_IF(*at >= end, "Cut CFF DICT real number");
        const uint8_t byte = table->bytes[(*at)++];
        for (int32_t shift = 4; shift >= 0; shift -= 4) {
            const int32_t nibble = (byte >> shift) & 0xf;
            if (nibble == 0xf) {
                const double value =
                    mantissa / scale * pow(10.0, exponent_sign * exponent);
                *out = negative ? -value : value;
                return OK;
            }
            if (nibble <= 9 && exponent_sign != 0) {
                exponent = exponent * 10 + nibble;
            } else if (nibble <= 9) {
                mantissa = mantissa * 10.0 + nibble;
                scale *= fraction ? 10.0 : 1.0;
            } else if (nibble == 0xa) {
                fraction = true;
            } else if (nibble == 0xb || nibble == 0xc) {
                exponent_sign = nibble == 0xb ? 1 : -1;
            } else if (nibble == 0xe) {
                negative = true;
            } else {
                return FAIL("Invalid CFF DICT real number");
            }
        }
    }
}

// Finds the operator op in the DICT from start to end and gives its first
// operands, at most max, in values and their count in count. Leaves count
// at 0 when the DICT lacks op.
static RESULT M_FindInDict(
    const TEXT_CFF_TABLE *const table, const size_t start, const size_t end,
    const int32_t op, double *const values, const int32_t max,
    int32_t *const count)
{
    double operands[M_MAX_OPERANDS];
    int32_t depth = 0;
    size_t at = start;
    *count = 0;
    while (at < end) {
        const uint8_t b0 = table->bytes[at++];
        double value = 0.0;
        if (b0 <= 21) {
            int32_t found = b0;
            if (b0 == 12) {
                FAIL_IF(at >= end, "Cut CFF DICT operator");
                found = M_ESCAPE(table->bytes[at++]);
            }
            if (found == op) {
                *count = depth < max ? depth : max;
                memcpy(values, operands, sizeof(double) * (size_t)*count);
                return OK;
            }
            depth = 0;
            continue;
        }
        if (b0 == 28 || b0 == 29) {
            const int32_t bytes = b0 == 28 ? 2 : 4;
            FAIL_IF(end - at < (size_t)bytes, "Cut CFF DICT number");
            const uint32_t raw = M_Read(table, at, bytes);
            value = b0 == 28 ? (int16_t)raw : (int32_t)raw;
            at += (size_t)bytes;
        } else if (b0 == 30) {
            MUST(M_ReadReal(table, &at, end, &value));
        } else if (b0 >= 32 && b0 <= 246) {
            value = b0 - 139;
        } else if (b0 >= 247 && b0 <= 254) {
            FAIL_IF(at >= end, "Cut CFF DICT number");
            const int32_t magnitude =
                ((b0 - 247) & 3) * 256 + table->bytes[at++] + 108;
            value = b0 <= 250 ? magnitude : -magnitude;
        } else {
            return FAIL("Invalid CFF DICT byte %d", b0);
        }
        FAIL_IF(depth >= M_MAX_OPERANDS, "CFF DICT operands overflow");
        operands[depth++] = value;
    }
    return OK;
}

// Finds an operator of a single operand, and gives fallback when the DICT
// lacks it.
static RESULT M_FindNumber(
    const TEXT_CFF_TABLE *const table, const size_t start, const size_t end,
    const int32_t op, const double fallback, double *const out)
{
    int32_t count = 0;
    MUST(M_FindInDict(table, start, end, op, out, 1, &count));
    if (count == 0) {
        *out = fallback;
    }
    return OK;
}

// Reads the delta array of operator op, where each value counts from the
// one before it, into values, at most max.
static RESULT M_ReadDeltas(
    const TEXT_CFF_TABLE *const table, const size_t start, const size_t end,
    const int32_t op, double *const values, const int32_t max,
    int32_t *const count)
{
    MUST(M_FindInDict(table, start, end, op, values, max, count));
    for (int32_t i = 1; i < *count; i++) {
        values[i] += values[i - 1];
    }
    return OK;
}

// Adds the blue zones of operator op to the zones of out.
static RESULT M_ReadZones(
    const TEXT_CFF_TABLE *const table, const size_t start, const size_t end,
    const int32_t op, TEXT_CFF_TABLE_PRIVATE *const out)
{
    double values[2 * TEXT_CFF_TABLE_MAX_ZONES];
    int32_t count = 0;
    MUST(M_ReadDeltas(
        table, start, end, op, values, 2 * TEXT_CFF_TABLE_MAX_ZONES, &count));
    for (int32_t i = 0;
         i + 1 < count && out->zone_count < TEXT_CFF_TABLE_MAX_ZONES; i += 2) {
        out->zones[out->zone_count++] =
            (TEXT_CFF_TABLE_ZONE) { .bottom = values[i], .top = values[i + 1] };
    }
    return OK;
}

static RESULT M_ReadWidths(
    const TEXT_CFF_TABLE *const table, const size_t start, const size_t end,
    const int32_t standard_op, const int32_t snap_op,
    TEXT_CFF_TABLE_WIDTHS *const out)
{
    MUST(M_FindNumber(table, start, end, standard_op, 0.0, &out->standard));
    return M_ReadDeltas(
        table, start, end, snap_op, out->snaps, TEXT_CFF_TABLE_MAX_SNAPS,
        &out->snap_count);
}

// Reads the Private DICT that the Top or Font DICT from start to end
// points to.
static RESULT M_ReadPrivate(
    const TEXT_CFF_TABLE *const table, const size_t start, const size_t end,
    M_PRIVATE *const out)
{
    double place[2];
    int32_t count = 0;
    MUST(M_FindInDict(table, start, end, M_DICT_PRIVATE, place, 2, &count));
    FAIL_IF(count != 2, "Missing CFF Private DICT");
    FAIL_IF(place[0] < 0.0 || place[1] < 0.0, "Invalid CFF Private DICT");
    const size_t size = (size_t)place[0];
    const size_t at = (size_t)place[1];
    FAIL_IF(!M_Fits(table, at, size), "Cut CFF Private DICT");
    const size_t private_end = at + size;
    *out = (M_PRIVATE) {};
    TEXT_CFF_TABLE_PRIVATE *const values = &out->values;
    MUST(M_ReadZones(table, at, private_end, M_DICT_BLUE_VALUES, values));
    const int32_t blue_count = values->zone_count;
    MUST(M_ReadZones(table, at, private_end, M_DICT_OTHER_BLUES, values));
    for (int32_t i = 0; i < values->zone_count; i++) {
        values->zones[i].lower = i == 0 || i >= blue_count;
    }
    MUST(M_FindNumber(
        table, at, private_end, M_DICT_BLUE_SCALE, 0.039625,
        &values->blue_scale));
    MUST(M_FindNumber(
        table, at, private_end, M_DICT_BLUE_SHIFT, 7.0, &values->blue_shift));
    MUST(M_ReadWidths(
        table, at, private_end, M_DICT_STD_HW, M_DICT_STEM_SNAP_H,
        &values->widths[0]));
    MUST(M_ReadWidths(
        table, at, private_end, M_DICT_STD_VW, M_DICT_STEM_SNAP_V,
        &values->widths[1]));
    MUST(M_FindNumber(
        table, at, private_end, M_DICT_BLUE_FUZZ, 1.0, &values->blue_fuzz));
    double subrs = 0.0;
    MUST(M_FindNumber(table, at, private_end, M_DICT_SUBRS, -1.0, &subrs));
    if (subrs > 0.0) {
        size_t subrs_end = 0;
        MUST(M_ReadIndex(table, at + (size_t)subrs, &out->subrs, &subrs_end));
    }
    return OK;
}

// Reads the Font DICTs of a CID-keyed font and their Private DICTs.
static RESULT M_ReadFontDicts(TEXT_CFF_TABLE *const table, const double at)
{
    FAIL_IF(at < 0.0, "Invalid CFF FDArray");
    M_INDEX fonts;
    size_t end = 0;
    MUST(M_ReadIndex(table, (size_t)at, &fonts, &end));
    FAIL_IF(fonts.count == 0, "Empty CFF FDArray");
    table->privates = Mem_AllocArrZ((size_t)fonts.count, sizeof(M_PRIVATE));
    table->private_count = fonts.count;
    for (int32_t i = 0; i < fonts.count; i++) {
        size_t start = 0;
        size_t length = 0;
        MUST(M_GetItem(table, &fonts, i, &start, &length));
        MUST(M_ReadPrivate(table, start, start + length, &table->privates[i]));
    }
    return OK;
}

static RESULT M_ReadTable(TEXT_CFF_TABLE *const table)
{
    FAIL_IF(table->size < 4 || table->bytes[0] != 1, "Not a CFF table");
    size_t at = table->bytes[M_HEADER_SIZE];
    M_INDEX names;
    MUST(M_ReadIndex(table, at, &names, &at));
    M_INDEX top_dicts;
    MUST(M_ReadIndex(table, at, &top_dicts, &at));
    M_INDEX strings;
    MUST(M_ReadIndex(table, at, &strings, &at));
    MUST(M_ReadIndex(table, at, &table->global_subrs, &at));
    size_t top = 0;
    size_t top_size = 0;
    MUST(M_GetItem(table, &top_dicts, 0, &top, &top_size));
    const size_t top_end = top + top_size;
    double type = 0.0;
    MUST(M_FindNumber(table, top, top_end, M_DICT_CHARSTRING_TYPE, 2.0, &type));
    FAIL_IF(type != 2.0, "CFF charstrings are not of type 2");
    double charstrings = 0.0;
    MUST(M_FindNumber(
        table, top, top_end, M_DICT_CHARSTRINGS, -1.0, &charstrings));
    FAIL_IF(charstrings < 0.0, "Missing CFF charstrings");
    MUST(M_ReadIndex(table, (size_t)charstrings, &table->charstrings, &at));
    double fd_array = 0.0;
    MUST(M_FindNumber(table, top, top_end, M_DICT_FD_ARRAY, -1.0, &fd_array));
    if (fd_array < 0.0) {
        table->privates = Mem_AllocZ(sizeof(M_PRIVATE));
        table->private_count = 1;
        return M_ReadPrivate(table, top, top_end, table->privates);
    }
    double fd_select = 0.0;
    MUST(M_FindNumber(table, top, top_end, M_DICT_FD_SELECT, -1.0, &fd_select));
    FAIL_IF(
        fd_select < 0.0 || !M_Fits(table, (size_t)fd_select, 1),
        "Missing CFF FDSelect");
    table->fd_select = (size_t)fd_select;
    return M_ReadFontDicts(table, fd_array);
}

// Gives the Private DICT of glyph: that of its Font DICT, which FDSelect
// format 0 or 3 assigns, in a CID-keyed font.
static RESULT M_GetPrivate(
    const TEXT_CFF_TABLE *const table, const uint32_t glyph,
    const M_PRIVATE **const out)
{
    if (table->fd_select == 0) {
        *out = table->privates;
        return OK;
    }
    const size_t at = table->fd_select;
    uint32_t fd = UINT32_MAX;
    if (table->bytes[at] == 0) {
        FAIL_IF(!M_Fits(table, at + 1 + glyph, 1), "Cut CFF FDSelect");
        fd = table->bytes[at + 1 + glyph];
    } else if (table->bytes[at] == 3) {
        FAIL_IF(!M_Fits(table, at + 1, 2), "Cut CFF FDSelect");
        const uint32_t ranges = M_Read(table, at + 1, 2);
        FAIL_IF(
            !M_Fits(table, at + 3, (size_t)ranges * 3 + 2), "Cut CFF FDSelect");
        for (uint32_t i = 0; i < ranges; i++) {
            const size_t range = at + 3 + (size_t)i * 3;
            const uint32_t next = M_Read(table, range + 3, 2);
            if (glyph >= M_Read(table, range, 2) && glyph < next) {
                fd = table->bytes[range + 2];
            }
        }
    }
    FAIL_IF(
        fd >= (uint32_t)table->private_count,
        "CFF FDSelect has no Font DICT for glyph %u", glyph);
    *out = &table->privates[fd];
    return OK;
}

RESULT TextCffTable_Load(
    const uint8_t *const cff, const size_t size, TEXT_CFF_TABLE **const out)
{
    *out = nullptr;
    FAIL_IF(cff == nullptr || size == 0, "Missing CFF table");
    TEXT_CFF_TABLE *const table = Mem_AllocZ(sizeof(*table));
    table->bytes = Mem_Dup(cff, size);
    table->size = size;
    const RESULT result = M_ReadTable(table);
    if (!IS_OK(result)) {
        TextCffTable_Free(table);
        return result;
    }
    *out = table;
    return OK;
}

RESULT TextCffTable_GetCharstring(
    const TEXT_CFF_TABLE *const table, const uint32_t glyph,
    const uint8_t **const code, size_t *const size)
{
    FAIL_IF(
        glyph >= (uint32_t)table->charstrings.count, "CFF font has no glyph %u",
        glyph);
    size_t start = 0;
    MUST(M_GetItem(table, &table->charstrings, (int32_t)glyph, &start, size));
    *code = table->bytes + start;
    return OK;
}

RESULT TextCffTable_GetPrivate(
    const TEXT_CFF_TABLE *const table, const uint32_t glyph,
    const TEXT_CFF_TABLE_PRIVATE **const out)
{
    const M_PRIVATE *private_dict = nullptr;
    MUST(M_GetPrivate(table, glyph, &private_dict));
    *out = &private_dict->values;
    return OK;
}

RESULT TextCffTable_GetSubr(
    const TEXT_CFF_TABLE *const table, const uint32_t glyph, const bool global,
    const int32_t number, const uint8_t **const code, size_t *const size)
{
    const M_INDEX *subrs = &table->global_subrs;
    if (!global) {
        const M_PRIVATE *private_dict = nullptr;
        MUST(M_GetPrivate(table, glyph, &private_dict));
        subrs = &private_dict->subrs;
    }
    const int32_t count = subrs->count;
    const int32_t bias = count < 1240 ? 107 : count < 33900 ? 1131 : 32768;
    size_t start = 0;
    MUST(M_GetItem(table, subrs, number + bias, &start, size));
    *code = table->bytes + start;
    return OK;
}

void TextCffTable_Free(TEXT_CFF_TABLE *const table)
{
    if (table != nullptr) {
        Mem_Free(table->privates);
        Mem_Free(table->bytes);
        Mem_Free(table);
    }
}
