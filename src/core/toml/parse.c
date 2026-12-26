#include "core/toml/parse.h"

#include "core/base/array.h"
#include "core/base/string.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    M_NODE_VALUE,
    M_NODE_IMPLICIT, // a table named only on the way to another one
    M_NODE_HEADER, // a table that a [header] defined
    M_NODE_DOTTED, // a table that a dotted key defined
    M_NODE_INLINE, // an inline table, closed to keys from outside it
} M_NODE_KIND;

typedef struct M_NODE M_NODE;
typedef ARRAY(M_NODE *) M_NODES;

struct M_NODE {
    char *name;
    M_NODE_KIND kind;
    M_NODES children;
};

typedef ARRAY(char *) M_PARTS;
typedef ARRAY(char) M_BUFFER;
typedef ARRAY(TOML_VALUE) M_VALUES;

typedef struct {
    const char *c;
    const char *end;
    int32_t line;
    const ALLOCATOR *allocator;
    M_NODE root;
    M_NODE *table; // the table that the last header opened
    M_PARTS header; // the parts of the last header
    M_PARTS key; // the parts of the key being read
    M_BUFFER buffer; // the string being read
    M_VALUES values;
} M_PARSER;

#define M_FAIL(parser_, ...)                                                   \
    Result_Prefix(FAIL(__VA_ARGS__), "line %d", (parser_)->line)

static char M_Peek(const M_PARSER *const parser, const size_t ahead)
{
    const bool inside = (size_t)(parser->end - parser->c) > ahead;
    return inside ? parser->c[ahead] : '\0';
}

static bool M_AtEnd(const M_PARSER *const parser)
{
    return parser->c >= parser->end;
}

static bool M_StartsWith(const M_PARSER *const parser, const char *const text)
{
    const size_t length = strlen(text);
    return (size_t)(parser->end - parser->c) >= length
        && memcmp(parser->c, text, length) == 0;
}

static bool M_IsControl(const char c)
{
    const uint8_t byte = (uint8_t)c;
    return (byte < 0x20 && byte != '\t') || byte == 0x7F;
}

static bool M_IsBare(const char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
        || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static void M_SkipBlanks(M_PARSER *const parser)
{
    while (M_Peek(parser, 0) == ' ' || M_Peek(parser, 0) == '\t') {
        parser->c++;
    }
}

static bool M_SkipNewline(M_PARSER *const parser)
{
    const size_t length = M_Peek(parser, 0) == '\r' ? 2 : 1;
    if (M_Peek(parser, length - 1) != '\n') {
        return false;
    }
    parser->c += length;
    parser->line++;
    return true;
}

static bool M_IsUtf8(const char *const text, const size_t size, int32_t *line)
{
    *line = 1;
    size_t i = 0;
    while (i < size) {
        const uint8_t lead = (uint8_t)text[i];
        size_t length = 1;
        uint32_t minimum = 0;
        uint32_t code_point = lead;
        if (lead == '\n') {
            (*line)++;
        }
        if (lead == 0) {
            return false;
        } else if ((lead & 0xE0) == 0xC0) {
            length = 2;
            minimum = 0x80;
            code_point = lead & 0x1F;
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3;
            minimum = 0x800;
            code_point = lead & 0x0F;
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4;
            minimum = 0x10000;
            code_point = lead & 0x07;
        } else if (lead >= 0x80) {
            return false;
        }
        if (i + length > size) {
            return false;
        }
        for (size_t j = 1; j < length; j++) {
            const uint8_t next = (uint8_t)text[i + j];
            if ((next & 0xC0) != 0x80) {
                return false;
            }
            code_point = (code_point << 6) | (next & 0x3F);
        }
        const bool surrogate = code_point >= 0xD800 && code_point <= 0xDFFF;
        if (code_point < minimum || code_point > 0x10FFFF || surrogate) {
            return false;
        }
        i += length;
    }
    return true;
}

static void M_AppendUtf8(M_BUFFER *const buffer, const uint32_t code_point)
{
    if (code_point < 0x80) {
        Array_Append(buffer, (char)code_point);
    } else if (code_point < 0x800) {
        Array_Append(buffer, (char)(0xC0 | (code_point >> 6)));
        Array_Append(buffer, (char)(0x80 | (code_point & 0x3F)));
    } else if (code_point < 0x10000) {
        Array_Append(buffer, (char)(0xE0 | (code_point >> 12)));
        Array_Append(buffer, (char)(0x80 | ((code_point >> 6) & 0x3F)));
        Array_Append(buffer, (char)(0x80 | (code_point & 0x3F)));
    } else {
        Array_Append(buffer, (char)(0xF0 | (code_point >> 18)));
        Array_Append(buffer, (char)(0x80 | ((code_point >> 12) & 0x3F)));
        Array_Append(buffer, (char)(0x80 | ((code_point >> 6) & 0x3F)));
        Array_Append(buffer, (char)(0x80 | (code_point & 0x3F)));
    }
}

static RESULT M_Escape(M_PARSER *const parser)
{
    static const char escapes[][2] = {
        { 'b', '\b' }, { 't', '\t' }, { 'n', '\n' },  { 'f', '\f' },
        { 'r', '\r' }, { '"', '"' },  { '\\', '\\' },
    };
    const char letter = M_Peek(parser, 0);
    for (size_t i = 0; i < sizeof(escapes) / sizeof(escapes[0]); i++) {
        if (escapes[i][0] == letter) {
            Array_Append(&parser->buffer, escapes[i][1]);
            parser->c++;
            return OK;
        }
    }
    if (letter != 'u' && letter != 'U') {
        return M_FAIL(parser, "an escape that TOML lacks");
    }
    const int32_t digits = letter == 'u' ? 4 : 8;
    parser->c++;
    uint32_t code_point = 0;
    for (int32_t i = 0; i < digits; i++) {
        const char c = M_Peek(parser, 0);
        uint32_t digit;
        if (c >= '0' && c <= '9') {
            digit = (uint32_t)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = (uint32_t)(c - 'a' + 10);
        } else if (c >= 'A' && c <= 'F') {
            digit = (uint32_t)(c - 'A' + 10);
        } else {
            return M_FAIL(parser, "\\%c needs %d hex digits", letter, digits);
        }
        if (code_point > 0x10FFFF) {
            return M_FAIL(parser, "an escape past U+10FFFF");
        }
        code_point = code_point * 16 + digit;
        parser->c++;
    }
    const bool surrogate = code_point >= 0xD800 && code_point <= 0xDFFF;
    if (code_point > 0x10FFFF || surrogate) {
        return M_FAIL(parser, "an escape that names no Unicode character");
    }
    if (code_point == 0) {
        return M_FAIL(parser, "an escape of U+0000, which no string takes");
    }
    M_AppendUtf8(&parser->buffer, code_point);
    return OK;
}

static RESULT M_String(M_PARSER *const parser, const bool key)
{
    parser->buffer.count = 0;
    const char quote = M_Peek(parser, 0);
    const bool basic = quote == '"';
    const char triple[] = { quote, quote, quote, '\0' };
    const bool multiline = !key && M_StartsWith(parser, triple);
    parser->c += multiline ? 3 : 1;
    if (multiline) {
        M_SkipNewline(parser);
    }
    while (true) {
        if (M_AtEnd(parser)) {
            return M_FAIL(parser, "a string that does not end");
        }
        const char c = M_Peek(parser, 0);
        if (multiline && M_StartsWith(parser, triple)) {
            size_t quotes = 3;
            while (quotes < 6 && M_Peek(parser, quotes) == quote) {
                quotes++;
            }
            if (quotes == 6) {
                return M_FAIL(parser, "too many quotes at the end of a string");
            }
            for (size_t i = 3; i < quotes; i++) {
                Array_Append(&parser->buffer, quote);
            }
            parser->c += quotes;
            break;
        }
        if (!multiline && c == quote) {
            parser->c++;
            break;
        }
        if (c == '\n' || c == '\r') {
            if (!multiline) {
                return M_FAIL(parser, "a string that does not end on its line");
            }
            if (!M_SkipNewline(parser)) {
                return M_FAIL(parser, "a carriage return without a line feed");
            }
            Array_Append(&parser->buffer, '\n');
            continue;
        }
        if (M_IsControl(c)) {
            return M_FAIL(parser, "a control character in a string");
        }
        if (!basic || c != '\\') {
            Array_Append(&parser->buffer, c);
            parser->c++;
            continue;
        }
        parser->c++;
        const char *const after = parser->c;
        M_SkipBlanks(parser);
        if (multiline
            && (M_Peek(parser, 0) == '\n' || M_Peek(parser, 0) == '\r')) {
            while (M_SkipNewline(parser)) {
                M_SkipBlanks(parser);
            }
            continue;
        }
        parser->c = after;
        MUST(M_Escape(parser));
    }
    Array_Append(&parser->buffer, '\0');
    return OK;
}

static RESULT M_Key(M_PARSER *const parser)
{
    for (int32_t i = 0; i < parser->key.count; i++) {
        Mem_Free(parser->key.items[i]);
    }
    parser->key.count = 0;
    while (true) {
        M_SkipBlanks(parser);
        const char c = M_Peek(parser, 0);
        if (c == '"' || c == '\'') {
            MUST(M_String(parser, true));
            Array_Append(&parser->key, Str_Dup(parser->buffer.items));
        } else if (M_IsBare(c)) {
            const char *const start = parser->c;
            while (M_IsBare(M_Peek(parser, 0))) {
                parser->c++;
            }
            const int length = (int)(parser->c - start);
            Array_Append(&parser->key, Str_Format("%.*s", length, start));
        } else {
            return M_FAIL(parser, "a key expected");
        }
        M_SkipBlanks(parser);
        if (M_Peek(parser, 0) != '.') {
            return OK;
        }
        parser->c++;
    }
}

static M_NODE *M_Child(const M_NODE *const node, const char *const name)
{
    for (int32_t i = 0; i < node->children.count; i++) {
        if (strcmp(node->children.items[i]->name, name) == 0) {
            return node->children.items[i];
        }
    }
    return nullptr;
}

static M_NODE *M_AddChild(
    M_NODE *const node, const char *const name, const M_NODE_KIND kind)
{
    M_NODE *const child = Mem_AllocZ(sizeof(*child));
    child->name = Str_Dup(name);
    child->kind = kind;
    Array_Create(&child->children, &g_HeapAllocator);
    Array_Append(&node->children, child);
    return child;
}

static void M_FreeNode(M_NODE *const node)
{
    for (int32_t i = 0; i < node->children.count; i++) {
        M_FreeNode(node->children.items[i]);
        Mem_Free(node->children.items[i]);
    }
    Array_Free(&node->children);
    Mem_Free(node->name);
}

static RESULT M_Header(M_PARSER *const parser)
{
    parser->c++;
    if (M_Peek(parser, 0) == '[') {
        return M_FAIL(
            parser, "an array of tables, which this reader does not take");
    }
    MUST(M_Key(parser));
    if (M_Peek(parser, 0) != ']') {
        return M_FAIL(parser, "']' expected after a table's name");
    }
    parser->c++;
    M_NODE *node = &parser->root;
    for (int32_t i = 0; i < parser->key.count; i++) {
        const char *const name = parser->key.items[i];
        const bool last = i == parser->key.count - 1;
        M_NODE *child = M_Child(node, name);
        if (child == nullptr) {
            child =
                M_AddChild(node, name, last ? M_NODE_HEADER : M_NODE_IMPLICIT);
        } else if (
            child->kind == M_NODE_VALUE || child->kind == M_NODE_INLINE) {
            return M_FAIL(parser, "%s is a value, not a table", name);
        } else if (last && child->kind != M_NODE_IMPLICIT) {
            return M_FAIL(parser, "the table %s is defined twice", name);
        } else if (last) {
            child->kind = M_NODE_HEADER;
        }
        node = child;
    }
    parser->table = node;
    for (int32_t i = 0; i < parser->header.count; i++) {
        Mem_Free(parser->header.items[i]);
    }
    parser->header.count = 0;
    for (int32_t i = 0; i < parser->key.count; i++) {
        Array_Append(&parser->header, Str_Dup(parser->key.items[i]));
    }
    return OK;
}

static RESULT M_Define(M_PARSER *const parser, M_NODE *node, M_NODE **out)
{
    for (int32_t i = 0; i < parser->key.count; i++) {
        const char *const name = parser->key.items[i];
        const bool last = i == parser->key.count - 1;
        M_NODE *child = M_Child(node, name);
        if (child == nullptr) {
            child = M_AddChild(node, name, last ? M_NODE_VALUE : M_NODE_DOTTED);
        } else if (last) {
            return M_FAIL(parser, "the key %s is given twice", name);
        } else if (child->kind == M_NODE_VALUE) {
            return M_FAIL(parser, "%s is a value, not a table", name);
        } else if (child->kind != M_NODE_DOTTED) {
            return M_FAIL(parser, "the table %s is defined elsewhere", name);
        }
        node = child;
    }
    *out = node;
    return OK;
}

// Reads the float of the text from start to end, as TOML writes one: an
// integer part, then a fraction, an exponent or both; or inf or nan.
static RESULT M_Float(
    M_PARSER *const parser, const char *const start, const char *const end,
    TOML_VALUE *const value)
{
    char copy[64];
    size_t length = 0;
    const char *c = start;
    if (*c == '+' || *c == '-') {
        copy[length++] = *c++;
    }
    value->type = TOML_FLOAT;
    if (end - c == 3 && memcmp(c, "inf", 3) == 0) {
        value->floating = start[0] == '-' ? -HUGE_VAL : HUGE_VAL;
        return OK;
    }
    if (end - c == 3 && memcmp(c, "nan", 3) == 0) {
        value->floating = NAN;
        return OK;
    }
    if (c + 1 < end && c[0] == '0' && c[1] >= '0' && c[1] <= '9') {
        return M_FAIL(parser, "a number with a leading zero");
    }
    // Each part is digits with '_' between them; part counts the parts read.
    int32_t part = 0;
    bool digit_before = false;
    for (; c <= end; c++) {
        const bool last = c == end;
        if (!last && *c >= '0' && *c <= '9') {
            digit_before = true;
        } else if (!last && *c == '_') {
            if (!digit_before || c + 1 >= end || c[1] < '0' || c[1] > '9') {
                return M_FAIL(parser, "a '_' that is not between digits");
            }
            continue;
        } else if (!digit_before) {
            return M_FAIL(parser, "a value that TOML lacks");
        } else if (!last && *c == '.' && part == 0) {
            digit_before = false;
            part = 1;
        } else if (!last && (*c == 'e' || *c == 'E') && part < 2) {
            digit_before = false;
            part = 2;
            if (c + 1 < end && (c[1] == '+' || c[1] == '-')) {
                copy[length++] = 'e';
                c++;
            }
        } else if (!last) {
            return M_FAIL(parser, "a value that TOML lacks");
        }
        if (last) {
            break;
        }
        if (length + 2 > sizeof(copy)) {
            return M_FAIL(
                parser, "a float of more than %zu characters",
                sizeof(copy) - 2);
        }
        copy[length++] = *c;
    }
    copy[length] = '\0';
    // strtod parses in the "C" locale, which the program never changes.
    value->floating = strtod(copy, nullptr);
    return OK;
}

static RESULT M_Number(M_PARSER *const parser, TOML_VALUE *const value)
{
    const char *const start = parser->c;
    while (M_IsBare(M_Peek(parser, 0)) || M_Peek(parser, 0) == '+'
           || M_Peek(parser, 0) == '.' || M_Peek(parser, 0) == ':') {
        parser->c++;
    }
    const size_t length = (size_t)(parser->c - start);
    if (length == 0) {
        return M_FAIL(parser, "a value expected");
    }
    const char *c = start;
    const char *const end = parser->c;
    const bool negative = *c == '-';
    const bool sign = negative || *c == '+';
    c += sign ? 1 : 0;
    const bool word =
        end - c == 3 && (memcmp(c, "inf", 3) == 0 || memcmp(c, "nan", 3) == 0);
    const bool prefixed = end - c > 2 && c[0] == '0'
        && (c[1] == 'x' || c[1] == 'o' || c[1] == 'b');
    const bool dot = memchr(start, '.', length) != nullptr;
    const bool exponent = !prefixed
        && (memchr(start, 'e', length) != nullptr
            || memchr(start, 'E', length) != nullptr);
    if (!word && (c == end || *c < '0' || *c > '9')) {
        return M_FAIL(parser, "a value that TOML lacks");
    }
    bool dash = false;
    for (const char *at = c; at < end; at++) {
        dash = dash || (*at == '-' && at[-1] != 'e' && at[-1] != 'E');
    }
    if (dash || memchr(start, ':', length) != nullptr) {
        return M_FAIL(parser, "a date, which this reader does not take");
    }
    if (word || dot || exponent) {
        return M_Float(parser, start, end, value);
    }
    if (prefixed && sign) {
        return M_FAIL(parser, "a sign before a hex, octal or binary number");
    }
    uint32_t base = 10;
    if (prefixed) {
        base = c[1] == 'x' ? 16 : c[1] == 'o' ? 8 : 2;
        c += 2;
    } else if (c[0] == '0' && end - c > 1) {
        return M_FAIL(parser, "a number with a leading zero");
    }
    const uint64_t limit = (uint64_t)INT64_MAX + (negative ? 1 : 0);
    uint64_t number = 0;
    bool digit_before = false;
    for (; c < end; c++) {
        if (*c == '_') {
            const bool between = digit_before && c + 1 < end && c[1] != '_';
            if (!between) {
                return M_FAIL(parser, "a '_' that is not between digits");
            }
            digit_before = false;
            continue;
        }
        uint32_t digit = 99;
        if (*c >= '0' && *c <= '9') {
            digit = (uint32_t)(*c - '0');
        } else if (*c >= 'a' && *c <= 'f') {
            digit = (uint32_t)(*c - 'a' + 10);
        } else if (*c >= 'A' && *c <= 'F') {
            digit = (uint32_t)(*c - 'A' + 10);
        }
        if (digit >= base) {
            return M_FAIL(parser, "a value that TOML lacks");
        }
        if (number > (limit - digit) / base) {
            return M_FAIL(parser, "an integer that needs more than 64 bits");
        }
        number = number * base + digit;
        digit_before = true;
    }
    if (!digit_before) {
        return M_FAIL(parser, "a value that TOML lacks");
    }
    value->type = TOML_INTEGER;
    value->integer = negative ? (int64_t)(0 - number) : (int64_t)number;
    return OK;
}

static RESULT M_Scalar(M_PARSER *const parser, TOML_VALUE *const value)
{
    const char c = M_Peek(parser, 0);
    if (c == '"' || c == '\'') {
        MUST(M_String(parser, false));
        value->type = TOML_STRING;
        value->string = Str_DupWith(parser->allocator, parser->buffer.items);
        return OK;
    }
    static const char *const words[] = { "false", "true" };
    for (size_t i = 0; i < 2; i++) {
        const size_t length = strlen(words[i]);
        if (M_StartsWith(parser, words[i])
            && !M_IsBare(M_Peek(parser, length))) {
            parser->c += length;
            value->type = TOML_BOOLEAN;
            value->boolean = i == 1;
            return OK;
        }
    }
    return M_Number(parser, value);
}

static void M_FreeValue(
    const ALLOCATOR *const allocator, const TOML_VALUE *const value)
{
    for (int32_t i = 0; i < value->depth; i++) {
        Allocator_Free(
            allocator, (char *)value->parts[i], strlen(value->parts[i]) + 1);
    }
    Allocator_Free(
        allocator, (void *)value->parts,
        (size_t)value->depth * sizeof(*value->parts));
    if (value->type == TOML_STRING && value->string != nullptr) {
        Allocator_Free(
            allocator, (char *)value->string, strlen(value->string) + 1);
    }
}

static RESULT M_EndLine(M_PARSER *parser);

static void M_Add(
    M_PARSER *const parser, const M_PARTS *const path, TOML_VALUE value)
{
    const char **const parts = Allocator_Alloc(
        parser->allocator, (size_t)path->count * sizeof(*parts));
    for (int32_t i = 0; i < path->count; i++) {
        parts[i] = Str_DupWith(parser->allocator, path->items[i]);
    }
    value.parts = parts;
    value.depth = path->count;
    Array_Append(&parser->values, value);
}

static RESULT M_SkipSpace(M_PARSER *const parser)
{
    while (true) {
        M_SkipBlanks(parser);
        if (M_Peek(parser, 0) == '#') {
            MUST(M_EndLine(parser));
        } else if (!M_SkipNewline(parser)) {
            return OK;
        }
    }
}

static RESULT M_ValueAt(
    M_PARSER *parser, M_NODE *node, M_PARTS *path, int32_t item,
    int32_t item_depth);

static RESULT M_Array(M_PARSER *const parser, M_PARTS *const path)
{
    parser->c++;
    int32_t item = 0;
    while (true) {
        MUST(M_SkipSpace(parser));
        if (M_Peek(parser, 0) == ']' && item == 0) {
            const TOML_VALUE value = {
                .type = TOML_EMPTY_ARRAY,
                .line = parser->line,
                .item = -1,
            };
            M_Add(parser, path, value);
        }
        if (M_Peek(parser, 0) == ']') {
            break;
        }
        M_NODE element = { 0 };
        Array_Create(&element.children, &g_HeapAllocator);
        const RESULT result =
            M_ValueAt(parser, &element, path, item++, path->count);
        M_FreeNode(&element);
        MUST(result);
        MUST(M_SkipSpace(parser));
        if (M_Peek(parser, 0) == ',') {
            parser->c++;
        } else if (M_Peek(parser, 0) != ']') {
            return M_FAIL(parser, "',' or ']' expected in an array");
        }
    }
    parser->c++;
    return OK;
}

static RESULT M_InlineTable(
    M_PARSER *const parser, M_NODE *const node, M_PARTS *const path,
    const int32_t item, const int32_t item_depth)
{
    node->kind = M_NODE_INLINE;
    parser->c++;
    M_SkipBlanks(parser);
    if (M_Peek(parser, 0) == '}') {
        parser->c++;
        return OK;
    }
    while (true) {
        MUST(M_Key(parser));
        if (M_Peek(parser, 0) != '=') {
            return M_FAIL(parser, "'=' expected after a key");
        }
        parser->c++;
        M_SkipBlanks(parser);
        M_NODE *child;
        MUST(M_Define(parser, node, &child));
        const int32_t count = path->count;
        for (int32_t i = 0; i < parser->key.count; i++) {
            Array_Append(path, Str_Dup(parser->key.items[i]));
        }
        const RESULT result = M_ValueAt(parser, child, path, item, item_depth);
        while (path->count > count) {
            Mem_Free(path->items[--path->count]);
        }
        MUST(result);
        M_SkipBlanks(parser);
        const char c = M_Peek(parser, 0);
        parser->c++;
        if (c == '}') {
            return OK;
        }
        if (c != ',') {
            return M_FAIL(parser, "',' or '}' expected in an inline table");
        }
        M_SkipBlanks(parser);
    }
}

static RESULT M_ValueAt(
    M_PARSER *const parser, M_NODE *const node, M_PARTS *const path,
    const int32_t item, const int32_t item_depth)
{
    const char c = M_Peek(parser, 0);
    if (c == '[' && item >= 0) {
        return M_FAIL(
            parser, "an array in an array, which this reader does not take");
    }
    if (c == '[') {
        return M_Array(parser, path);
    }
    if (c == '{') {
        return M_InlineTable(parser, node, path, item, item_depth);
    }
    TOML_VALUE value = {
        .line = parser->line,
        .item = item,
        .item_depth = item >= 0 ? item_depth : 0,
    };
    MUST(M_Scalar(parser, &value));
    M_Add(parser, path, value);
    return OK;
}

static RESULT M_KeyValue(M_PARSER *const parser)
{
    MUST(M_Key(parser));
    if (M_Peek(parser, 0) != '=') {
        return M_FAIL(parser, "'=' expected after a key");
    }
    parser->c++;
    M_SkipBlanks(parser);
    M_NODE *node;
    MUST(M_Define(parser, parser->table, &node));
    M_PARTS path;
    Array_Create(&path, &g_HeapAllocator);
    for (int32_t i = 0; i < parser->header.count; i++) {
        Array_Append(&path, Str_Dup(parser->header.items[i]));
    }
    for (int32_t i = 0; i < parser->key.count; i++) {
        Array_Append(&path, Str_Dup(parser->key.items[i]));
    }
    const RESULT result = M_ValueAt(parser, node, &path, -1, 0);
    for (int32_t i = 0; i < path.count; i++) {
        Mem_Free(path.items[i]);
    }
    Array_Free(&path);
    return result;
}

static RESULT M_EndLine(M_PARSER *const parser)
{
    M_SkipBlanks(parser);
    if (M_Peek(parser, 0) == '#') {
        while (!M_AtEnd(parser) && M_Peek(parser, 0) != '\n'
               && M_Peek(parser, 0) != '\r') {
            if (M_IsControl(M_Peek(parser, 0))) {
                return M_FAIL(parser, "a control character in a comment");
            }
            parser->c++;
        }
    }
    if (M_AtEnd(parser) || M_SkipNewline(parser)) {
        return OK;
    }
    return M_FAIL(parser, "the end of the line expected");
}

static RESULT M_Parse(M_PARSER *const parser)
{
    while (!M_AtEnd(parser)) {
        M_SkipBlanks(parser);
        const char c = M_Peek(parser, 0);
        if (c == '[') {
            MUST(M_Header(parser));
        } else if (c != '#' && c != '\n' && c != '\r' && c != '\0') {
            MUST(M_KeyValue(parser));
        }
        MUST(M_EndLine(parser));
    }
    return OK;
}

RESULT Toml_Parse(
    const char *text, size_t size, const ALLOCATOR *const allocator,
    TOML **const out)
{
    *out = nullptr;
    if (size >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) {
        text += 3;
        size -= 3;
    }
    int32_t bad_line;
    if (!M_IsUtf8(text, size, &bad_line)) {
        return FAIL("line %d: invalid UTF-8 or a NUL byte", bad_line);
    }
    M_PARSER parser = {
        .c = text,
        .end = text + size,
        .line = 1,
        .allocator = allocator,
    };
    Array_Create(&parser.root.children, &g_HeapAllocator);
    parser.table = &parser.root;
    Array_Create(&parser.header, &g_HeapAllocator);
    Array_Create(&parser.key, &g_HeapAllocator);
    Array_Create(&parser.buffer, &g_HeapAllocator);
    Array_Create(&parser.values, &g_HeapAllocator);
    const RESULT result = M_Parse(&parser);
    M_FreeNode(&parser.root);
    for (int32_t i = 0; i < parser.header.count; i++) {
        Mem_Free(parser.header.items[i]);
    }
    for (int32_t i = 0; i < parser.key.count; i++) {
        Mem_Free(parser.key.items[i]);
    }
    Array_Free(&parser.header);
    Array_Free(&parser.key);
    Array_Free(&parser.buffer);
    if (!IS_OK(result)) {
        for (int32_t i = 0; i < parser.values.count; i++) {
            M_FreeValue(allocator, &parser.values.items[i]);
        }
        Array_Free(&parser.values);
        return result;
    }
    TOML *const toml = Allocator_AllocZ(allocator, sizeof(*toml));
    toml->allocator = allocator;
    toml->count = parser.values.count;
    if (toml->count > 0) {
        const size_t values_size = (size_t)toml->count * sizeof(*toml->values);
        toml->values = Allocator_Alloc(allocator, values_size);
        memcpy(toml->values, parser.values.items, values_size);
    }
    Array_Free(&parser.values);
    *out = toml;
    return OK;
}

void Toml_Free(TOML *const toml)
{
    if (toml == nullptr) {
        return;
    }
    const ALLOCATOR *const allocator = toml->allocator;
    for (int32_t i = 0; i < toml->count; i++) {
        M_FreeValue(allocator, &toml->values[i]);
    }
    if (toml->values != nullptr) {
        Allocator_Free(
            allocator, toml->values,
            (size_t)toml->count * sizeof(*toml->values));
    }
    Allocator_Free(allocator, toml, sizeof(*toml));
}

char *TomlValue_Key(const TOML_VALUE *const value, const int32_t first)
{
    size_t size = 1;
    for (int32_t i = first; i < value->depth; i++) {
        size += strlen(value->parts[i]) + 1;
    }
    char *const key = Mem_Alloc(size);
    char *out = key;
    for (int32_t i = first; i < value->depth; i++) {
        if (i > first) {
            *out++ = '.';
        }
        const size_t length = strlen(value->parts[i]);
        memcpy(out, value->parts[i], length);
        out += length;
    }
    *out = '\0';
    return key;
}
