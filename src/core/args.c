#include "core/args.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define M_WIDTH 79
#define M_HELP_COLUMN_MAX 28
// Holds "tables[i]" for any int i.
#define M_TABLE_NAME_SIZE (sizeof("tables[]") + sizeof("-2147483648"))

typedef struct {
    FILE *out;
    size_t column;
    size_t indent;
} M_LINE;

// An option of any table of the schema, and the struct that it fills.
typedef struct {
    const ARG_OPTION *option;
    char *out;
    // Its index in the schema's tables, or -1 for the schema's own options.
    int table;
} M_ENTRY;

// The options and rules of every table of a schema, in the order of the
// help.
typedef struct {
    const ARG_SCHEMA *schema;
    M_ENTRY *entries;
    bool *given;
    size_t count;
    const ARG_RULE **rules;
    size_t rule_count;
} M_PARSE;

static const ARG_OPTION m_HelpOption = {
    .name = "--help",
    .short_name = "-h",
    .help = "print this help",
};

static bool M_IsPositional(const ARG_OPTION *const option)
{
    return option->name[0] != '-';
}

static bool M_TakesValue(const ARG_OPTION *const option)
{
    return option->type != ARG_FLAG;
}

static const char *M_Metavar(const ARG_OPTION *const option)
{
    return option->metavar != nullptr ? option->metavar : "<value>";
}

// Returns the name that messages use: the option's name, or the metavar of
// a positional argument.
static const char *M_Label(const ARG_OPTION *const option)
{
    if (M_IsPositional(option) && option->metavar != nullptr) {
        return option->metavar;
    }
    return option->name;
}

static bool M_ParseInt(const char *const text, int32_t *const out)
{
    if (text[0] == '\0') {
        return false;
    }
    char *end;
    errno = 0;
    const long long value = strtoll(text, &end, 10);
    if (*end != '\0' || errno != 0 || value < INT32_MIN || value > INT32_MAX) {
        return false;
    }
    *out = (int32_t)value;
    return true;
}

// Returns a name or short name that both options have, or nullptr.
static const char *M_Clash(
    const ARG_OPTION *const option, const ARG_OPTION *const other)
{
    const char *const names[] = { option->name, option->short_name };
    const char *const other_names[] = { other->name, other->short_name };
    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        for (size_t j = 0; j < ARRAY_SIZE(other_names); j++) {
            if (names[i] != nullptr && other_names[j] != nullptr
                && strcmp(names[i], other_names[j]) == 0) {
                return names[i];
            }
        }
    }
    return nullptr;
}

// Names a table in fatal messages: "the schema" for its own options, or
// "tables[i]".
static const char *M_TableName(
    const int table, char (*const name)[M_TABLE_NAME_SIZE])
{
    if (table < 0) {
        return "the schema";
    }
    snprintf(*name, sizeof(*name), "tables[%d]", table);
    return *name;
}

// Fails fatally when the option of table shares a name or short name with
// --help or an option before it.
static void M_CheckNames(
    const M_PARSE *const parse, const ARG_OPTION *const option, const int table)
{
    for (size_t i = 0; i <= parse->count; i++) {
        const bool help = i == parse->count;
        const ARG_OPTION *const other =
            help ? &m_HelpOption : parse->entries[i].option;
        const char *const name = M_Clash(option, other);
        if (name == nullptr) {
            continue;
        }
        char table_name[M_TABLE_NAME_SIZE];
        char other_table_name[M_TABLE_NAME_SIZE];
        const char *const other_table = help
            ? "the parser"
            : M_TableName(parse->entries[i].table, &other_table_name);
        LOG_FATAL(
            "args: %s: %s (%s) and %s (%s) both take %s",
            parse->schema->program, option->name,
            M_TableName(table, &table_name), other->name, other_table, name);
    }
}

// Fails fatally unless a pointer and its count agree, as when a bare array
// goes to ARG_SCHEMA_OF or ARG_TABLE_OF in place of ARG_RULES or ARG_TABLES.
static void M_CheckCount(
    const ARG_SCHEMA *const schema, const int table, const char *const field,
    const void *const pointer, const size_t count)
{
    if ((pointer != nullptr) != (count > 0)) {
        char name[M_TABLE_NAME_SIZE];
        LOG_FATAL(
            "args: %s: %s: %s and their count disagree", schema->program,
            M_TableName(table, &name), field);
    }
}

static void M_AddTable(
    M_PARSE *const parse, const ARG_TABLE *const table, const int index,
    const bool filling)
{
    const ARG_SCHEMA *const schema = parse->schema;
    M_CheckCount(schema, index, "options", table->options, table->option_count);
    M_CheckCount(schema, index, "rules", table->rules, table->rule_count);
    if (filling && table->option_count > 0 && table->out == nullptr) {
        char name[M_TABLE_NAME_SIZE];
        LOG_FATAL(
            "args: %s: %s fills no struct", parse->schema->program,
            M_TableName(index, &name));
    }
    for (size_t i = 0; i < table->option_count; i++) {
        M_CheckNames(parse, &table->options[i], index);
        parse->entries[parse->count++] = (M_ENTRY) {
            .option = &table->options[i],
            .out = table->out,
            .table = index,
        };
    }
    for (size_t i = 0; i < table->rule_count; i++) {
        parse->rules[parse->rule_count++] = &table->rules[i];
    }
}

// Lists the options and rules of every table of schema, the first filling
// out, which may be nullptr unless filling.
static void M_Collect(
    M_PARSE *const parse, const ARG_SCHEMA *const schema, void *const out,
    const bool filling)
{
    M_CheckCount(schema, -1, "tables", schema->tables, schema->table_count);
    const ARG_TABLE own = {
        .options = schema->options,
        .option_count = schema->option_count,
        .rules = schema->rules,
        .rule_count = schema->rule_count,
        .out = out,
    };
    size_t option_count = own.option_count;
    size_t rule_count = own.rule_count;
    for (size_t i = 0; i < schema->table_count; i++) {
        option_count += schema->tables[i].option_count;
        rule_count += schema->tables[i].rule_count;
    }
    *parse = (M_PARSE) {
        .schema = schema,
        .entries = Mem_AllocArrZ(option_count, sizeof(M_ENTRY)),
        .given = Mem_AllocArrZ(option_count, sizeof(bool)),
        .rules = Mem_AllocArrZ(rule_count, sizeof(const ARG_RULE *)),
    };
    M_AddTable(parse, &own, -1, filling);
    for (size_t i = 0; i < schema->table_count; i++) {
        M_AddTable(parse, &schema->tables[i], (int)i, filling);
    }
}

static void M_Free(M_PARSE *const parse)
{
    Mem_Free(parse->entries);
    Mem_Free(parse->given);
    Mem_Free(parse->rules);
}

static void M_SetFallbacks(const M_PARSE *const parse)
{
    for (size_t i = 0; i < parse->count; i++) {
        const ARG_OPTION *const option = parse->entries[i].option;
        void *const field = parse->entries[i].out + option->offset;
        switch (option->type) {
        case ARG_FLAG:
            *(bool *)field = false;
            break;
        case ARG_STRING:
            *(const char **)field = option->fallback.string;
            break;
        case ARG_INT:
            *(int32_t *)field = option->fallback.integer;
            break;
        case ARG_LIST:
            *(ARG_ITEMS *)field = (ARG_ITEMS) {};
            break;
        }
    }
}

static RESULT M_SetValue(
    M_PARSE *const parse, const size_t index, const char *const text)
{
    const ARG_OPTION *const option = parse->entries[index].option;
    void *const field = parse->entries[index].out + option->offset;
    if (parse->given[index]
        && (option->type == ARG_STRING || option->type == ARG_INT)) {
        return Args_Fail(parse->schema, "%s given twice", M_Label(option));
    }
    switch (option->type) {
    case ARG_FLAG:
        *(bool *)field = true;
        break;
    case ARG_STRING:
        *(const char **)field = text;
        break;
    case ARG_INT:
        if (!M_ParseInt(text, field)) {
            return Args_Fail(
                parse->schema, "%s needs an integer, not %s", M_Label(option),
                text);
        }
        break;
    case ARG_LIST: {
        ARG_ITEMS *const items = field;
        if (items->count == ARG_LIST_MAX) {
            return Args_Fail(
                parse->schema, "%s given more than %d times", M_Label(option),
                ARG_LIST_MAX);
        }
        items->items[items->count++] = text;
        break;
    }
    }
    parse->given[index] = true;
    return OK;
}

static int M_FindOption(const M_PARSE *const parse, const char *const arg)
{
    for (size_t i = 0; i < parse->count; i++) {
        const ARG_OPTION *const option = parse->entries[i].option;
        if (M_IsPositional(option)) {
            continue;
        }
        if (strcmp(arg, option->name) == 0
            || (option->short_name != nullptr
                && strcmp(arg, option->short_name) == 0)) {
            return (int)i;
        }
    }
    return -1;
}

// Returns the first positional argument that takes another value: one not
// given yet, or a list.
static int M_FindPositional(const M_PARSE *const parse)
{
    for (size_t i = 0; i < parse->count; i++) {
        const ARG_OPTION *const option = parse->entries[i].option;
        if (M_IsPositional(option)
            && (!parse->given[i] || option->type == ARG_LIST)) {
            return (int)i;
        }
    }
    return -1;
}

static size_t M_FindNamed(const M_PARSE *const parse, const char *const name)
{
    for (size_t i = 0; i < parse->count; i++) {
        if (strcmp(parse->entries[i].option->name, name) == 0) {
            return i;
        }
    }
    LOG_FATAL(
        "args: rule names %s, which %s lacks", name, parse->schema->program);
}

static size_t M_RuleSize(const ARG_RULE *const rule)
{
    size_t count = 0;
    while (count < ARRAY_SIZE(rule->options)
           && rule->options[count] != nullptr) {
        count++;
    }
    return count;
}

static bool M_Given(const M_PARSE *const parse, const char *const name)
{
    return parse->given[M_FindNamed(parse, name)];
}

static const char *M_RuleLabel(
    const M_PARSE *const parse, const char *const name)
{
    return M_Label(parse->entries[M_FindNamed(parse, name)].option);
}

// Fails when more than one option of rule was given.
static RESULT M_CheckExclusive(
    const M_PARSE *const parse, const ARG_RULE *const rule, const size_t count)
{
    const char *first = nullptr;
    for (size_t i = 0; i < count; i++) {
        if (!M_Given(parse, rule->options[i])) {
            continue;
        }
        if (first != nullptr) {
            return Args_Fail(
                parse->schema, "%s cannot go with %s",
                M_RuleLabel(parse, first),
                M_RuleLabel(parse, rule->options[i]));
        }
        first = rule->options[i];
    }
    return OK;
}

// Writes the labels of the options of rule from first on into names, as
// "a, b or c".
static void M_ListNames(
    const M_PARSE *const parse, const ARG_RULE *const rule, const size_t first,
    const size_t count, char *const names, const size_t size)
{
    names[0] = '\0';
    for (size_t i = first; i < count; i++) {
        const size_t length = strlen(names);
        snprintf(
            names + length, size - length, "%s%s",
            i == first //
                ? ""
                : i + 1 == count //
                    ? " or "
                    : ", ",
            M_RuleLabel(parse, rule->options[i]));
    }
}

static bool M_GivenFrom(
    const M_PARSE *const parse, const ARG_RULE *const rule, const size_t first,
    const size_t count)
{
    for (size_t i = first; i < count; i++) {
        if (M_Given(parse, rule->options[i])) {
            return true;
        }
    }
    return false;
}

static RESULT M_CheckOneOf(
    const M_PARSE *const parse, const ARG_RULE *const rule, const size_t count)
{
    MUST(M_CheckExclusive(parse, rule, count));
    if (M_GivenFrom(parse, rule, 0, count)) {
        return OK;
    }
    char names[256];
    M_ListNames(parse, rule, 0, count, names, sizeof(names));
    return Args_Fail(parse->schema, "give %s", names);
}

// Fails when the first option of rule was given without any other.
static RESULT M_CheckRequiresAny(
    const M_PARSE *const parse, const ARG_RULE *const rule, const size_t count)
{
    if (!M_Given(parse, rule->options[0])
        || M_GivenFrom(parse, rule, 1, count)) {
        return OK;
    }
    char names[256];
    M_ListNames(parse, rule, 1, count, names, sizeof(names));
    return Args_Fail(
        parse->schema, "%s needs %s", M_RuleLabel(parse, rule->options[0]),
        names);
}

static RESULT M_CheckRequires(
    const M_PARSE *const parse, const ARG_RULE *const rule, const size_t count)
{
    for (size_t i = 1; i < count; i++) {
        if (M_Given(parse, rule->options[0])
            && !M_Given(parse, rule->options[i])) {
            return Args_Fail(
                parse->schema, "%s needs %s",
                M_RuleLabel(parse, rule->options[0]),
                M_RuleLabel(parse, rule->options[i]));
        }
    }
    return OK;
}

// Checks the required options and the rules. Every name of every rule is
// looked up, also when the check passes, so that a wrong name is fatal on
// every command line that gets this far.
static RESULT M_Check(const M_PARSE *const parse)
{
    const ARG_SCHEMA *const schema = parse->schema;
    for (size_t i = 0; i < parse->rule_count; i++) {
        const ARG_RULE *const rule = parse->rules[i];
        const size_t count = M_RuleSize(rule);
        for (size_t j = 0; j < count; j++) {
            M_FindNamed(parse, rule->options[j]);
        }
    }
    for (size_t i = 0; i < parse->count; i++) {
        const ARG_OPTION *const option = parse->entries[i].option;
        if (option->required && !parse->given[i]) {
            return Args_Fail(schema, "%s is required", M_Label(option));
        }
    }
    for (size_t i = 0; i < parse->rule_count; i++) {
        const ARG_RULE *const rule = parse->rules[i];
        const size_t count = M_RuleSize(rule);
        switch (rule->type) {
        case ARG_ONE_OF:
            MUST(M_CheckOneOf(parse, rule, count));
            break;
        case ARG_EXCLUSIVE:
            MUST(M_CheckExclusive(parse, rule, count));
            break;
        case ARG_REQUIRES:
            MUST(M_CheckRequires(parse, rule, count));
            break;
        case ARG_REQUIRES_ANY:
            MUST(M_CheckRequiresAny(parse, rule, count));
            break;
        }
    }
    return OK;
}

// Starts a word of length bytes: indents a new line, wraps a full one,
// or puts a space after the previous word.
static void M_StartWord(M_LINE *const line, const size_t length)
{
    if (line->column == 0) {
        fprintf(line->out, "%*s", (int)line->indent, "");
        line->column = line->indent;
    } else if (line->column > line->indent) {
        if (line->column + 1 + length > M_WIDTH) {
            fprintf(line->out, "\n%*s", (int)line->indent, "");
            line->column = line->indent;
        } else {
            fputc(' ', line->out);
            line->column++;
        }
    }
    line->column += length;
}

// Prints text word by word, wrapped to M_WIDTH, and ends the line.
static void M_Text(M_LINE *const line, const char *text)
{
    while (*text != '\0') {
        if (*text == ' ') {
            text++;
            continue;
        }
        if (*text == '\n') {
            fputc('\n', line->out);
            line->column = 0;
            text++;
            continue;
        }
        const size_t length = strcspn(text, " \n");
        M_StartWord(line, length);
        fwrite(text, 1, length, line->out);
        text += length;
    }
    fputc('\n', line->out);
}

// Returns the length of the label that M_PrintLabel prints.
static size_t M_LabelLength(
    const ARG_OPTION *const option, const bool with_short_name)
{
    if (M_IsPositional(option)) {
        return strlen(M_Metavar(option));
    }
    size_t length = strlen(option->name);
    if (with_short_name && option->short_name != nullptr) {
        length += strlen(option->short_name) + strlen(", ");
    }
    if (M_TakesValue(option)) {
        length += 1 + strlen(M_Metavar(option));
    }
    return length;
}

// Prints "-s, --name <value>", or the metavar of a positional argument.
static void M_PrintLabel(
    FILE *const out, const ARG_OPTION *const option, const bool with_short_name)
{
    if (M_IsPositional(option)) {
        fputs(M_Metavar(option), out);
        return;
    }
    if (with_short_name && option->short_name != nullptr) {
        fprintf(out, "%s, ", option->short_name);
    }
    fputs(option->name, out);
    if (M_TakesValue(option)) {
        fprintf(out, " %s", M_Metavar(option));
    }
}

static void M_UsageWord(M_LINE *const line, const ARG_OPTION *const option)
{
    const bool optional = !option->required;
    const bool list = option->type == ARG_LIST;
    M_StartWord(
        line,
        M_LabelLength(option, false) + (optional ? 2 : 0) + (list ? 3 : 0));
    fputs(optional ? "[" : "", line->out);
    M_PrintLabel(line->out, option, false);
    fputs(optional ? "]" : "", line->out);
    fputs(list ? "..." : "", line->out);
}

static void M_PrintUsage(const M_PARSE *const parse, FILE *const out)
{
    const char *const program = parse->schema->program;
    fprintf(out, "Usage: %s ", program);
    const size_t indent = strlen("Usage: ") + strlen(program) + 1;
    M_LINE line = { .out = out, .column = indent, .indent = indent };
    for (size_t i = 0; i < parse->count; i++) {
        if (!M_IsPositional(parse->entries[i].option)) {
            M_UsageWord(&line, parse->entries[i].option);
        }
    }
    for (size_t i = 0; i < parse->count; i++) {
        if (M_IsPositional(parse->entries[i].option)) {
            M_UsageWord(&line, parse->entries[i].option);
        }
    }
    fputc('\n', out);
}

static void M_PrintEntry(
    FILE *const out, const ARG_OPTION *const option, const size_t column)
{
    fputs("  ", out);
    M_PrintLabel(out, option, true);
    const size_t length = 2 + M_LabelLength(option, true);
    if (length + 2 > column) {
        fprintf(out, "\n%*s", (int)column, "");
    } else {
        fprintf(out, "%*s", (int)(column - length), "");
    }
    M_LINE line = { .out = out, .column = column, .indent = column };
    M_Text(&line, option->help != nullptr ? option->help : "");
}

static bool M_IsHelp(const char *const arg)
{
    return strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0;
}

// Reads argv into parse->out and sets *help, up to the first usage error,
// whose argument *stop gets.
static RESULT M_ParseArgs(
    M_PARSE *const parse, const int argc, char *const argv[], bool *const help,
    int *const stop)
{
    const ARG_SCHEMA *const schema = parse->schema;
    for (int i = 1; i < argc; i++) {
        *stop = i;
        const char *const arg = argv[i];
        if (M_IsHelp(arg)) {
            *help = true;
            continue;
        }
        if (arg[0] == '-' && arg[1] != '\0') {
            const int index = M_FindOption(parse, arg);
            if (index < 0) {
                return Args_Fail(schema, "unknown option %s", arg);
            }
            const ARG_OPTION *const option = parse->entries[index].option;
            const char *text = nullptr;
            if (option->type != ARG_FLAG) {
                if (i + 1 >= argc) {
                    return Args_Fail(schema, "%s needs a value", option->name);
                }
                text = argv[++i];
            }
            MUST(M_SetValue(parse, (size_t)index, text));
            continue;
        }
        const int index = M_FindPositional(parse);
        if (index < 0) {
            return Args_Fail(schema, "unexpected argument %s", arg);
        }
        MUST(M_SetValue(parse, (size_t)index, arg));
    }
    return OK;
}

// Returns whether a standalone option was given.
static bool M_GivenStandalone(const M_PARSE *const parse)
{
    for (size_t i = 0; i < parse->count; i++) {
        if (parse->given[i] && parse->entries[i].option->standalone) {
            return true;
        }
    }
    return false;
}

RESULT Args_Parse(
    const ARG_SCHEMA *const schema, const int argc, char *const argv[],
    void *const out, bool *const help)
{
    *help = false;
    M_PARSE parse;
    M_Collect(&parse, schema, out, true);
    M_SetFallbacks(&parse);
    int stop = argc;
    RESULT result = M_ParseArgs(&parse, argc, argv, help, &stop);
    if (!IS_OK(result)) {
        // --help wins over a usage error before or after it.
        for (int i = stop + 1; i < argc && !*help; i++) {
            *help = M_IsHelp(argv[i]);
        }
        if (*help) {
            Result_Ignore(result);
            result = OK;
        }
    } else if (!*help && !M_GivenStandalone(&parse)) {
        result = M_Check(&parse);
    }
    M_Free(&parse);
    return result;
}

RESULT Args_Fail(const ARG_SCHEMA *const schema, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    char *const message = Str_FormatV(format, args);
    va_end(args);
    const RESULT result = FAIL("%s: %s (see --help)", schema->program, message);
    Mem_Free(message);
    return result;
}

void Args_PrintHelp(const ARG_SCHEMA *const schema, FILE *const out)
{
    M_PARSE parse;
    M_Collect(&parse, schema, nullptr, false);
    M_PrintUsage(&parse, out);
    if (schema->summary != nullptr) {
        fputc('\n', out);
        M_LINE line = { .out = out };
        M_Text(&line, schema->summary);
    }
    size_t column = 2 + M_LabelLength(&m_HelpOption, true) + 2;
    for (size_t i = 0; i < parse.count; i++) {
        const size_t width =
            2 + M_LabelLength(parse.entries[i].option, true) + 2;
        if (width <= M_HELP_COLUMN_MAX) {
            column = MAX(column, width);
        }
    }
    fputs("\nOptions:\n", out);
    for (size_t i = 0; i < parse.count; i++) {
        M_PrintEntry(out, parse.entries[i].option, column);
    }
    M_PrintEntry(out, &m_HelpOption, column);
    M_Free(&parse);
}
