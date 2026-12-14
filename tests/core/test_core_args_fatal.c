#include "core/args.h"

#include <string.h>

// Parses an empty command line against the broken schema that argv[1]
// names, which must stop with a fatal error.

typedef struct {
    bool fast;
    bool quick;
} M_ARGS;

static const ARG_OPTION m_Options[] = {
    ARG_FLAG_OF(M_ARGS, "--fast", fast, "run fast", ARG_SHORT("-f")),
};

static const ARG_OPTION m_SameShort[] = {
    ARG_FLAG_OF(M_ARGS, "--quick", quick, "run quick", ARG_SHORT("-f")),
};

static const ARG_OPTION m_SameName[] = {
    ARG_FLAG_OF(M_ARGS, "--fast", quick, "run quick"),
};

static const ARG_OPTION m_HelpShort[] = {
    ARG_FLAG_OF(M_ARGS, "--hint", quick, "give a hint", ARG_SHORT("-h")),
};

static const ARG_OPTION m_HelpName[] = {
    ARG_FLAG_OF(M_ARGS, "--help", quick, "print help"),
};

static M_ARGS m_More;

static const struct {
    const char *name;
    ARG_TABLE table;
} m_Cases[] = {
    { "same_short", ARG_TABLE_OF(m_SameShort, &m_More) },
    { "same_name", ARG_TABLE_OF(m_SameName, &m_More) },
    { "help_short", ARG_TABLE_OF(m_HelpShort, &m_More) },
    { "help_name", ARG_TABLE_OF(m_HelpName, &m_More) },
    { "no_out", ARG_TABLE_OF(m_SameShort, nullptr) },
};

static const ARG_RULE m_Rules[] = {
    { ARG_EXCLUSIVE, { "--fast", "-f" } },
};

static const ARG_TABLE m_Tables[] = {
    ARG_TABLE_OF(m_SameShort, &m_More),
};

// Schemas whose pointers and counts disagree, as a bare array leaves them.
static const struct {
    const char *name;
    ARG_SCHEMA schema;
} m_SchemaCases[] = {
    // A bare array in place of ARG_RULES fills .rules alone.
    { "bare_rules", ARG_SCHEMA_OF("tool", nullptr, m_Options, m_Rules) },
    {
        "bare_table_rules",
        {
            .program = "tool",
            .tables =
                (const ARG_TABLE[]) {
                    { .rules = m_Rules },
                },
            .table_count = 1,
        },
    },
    { "tables_no_count", { .program = "tool", .tables = m_Tables } },
    { "options_no_count", { .program = "tool", .options = m_Options } },
    {
        "table_options_no_count",
        {
            .program = "tool",
            .tables =
                (const ARG_TABLE[]) {
                    { .options = m_SameShort, .out = &m_More },
                },
            .table_count = 1,
        },
    },
};

int main(const int argc, char **const argv)
{
    char *args_argv[] = { "tool" };
    M_ARGS args;
    bool help;
    for (size_t i = 0; argc == 2 && i < ARRAY_SIZE(m_Cases); i++) {
        if (strcmp(argv[1], m_Cases[i].name) != 0) {
            continue;
        }
        const ARG_TABLE tables[] = { m_Cases[i].table };
        const ARG_SCHEMA schema =
            ARG_SCHEMA_OF("tool", nullptr, m_Options, ARG_TABLES(tables));
        Result_Ignore(Args_Parse(&schema, 1, args_argv, &args, &help));
        return 0;
    }
    for (size_t i = 0; argc == 2 && i < ARRAY_SIZE(m_SchemaCases); i++) {
        if (strcmp(argv[1], m_SchemaCases[i].name) == 0) {
            const ARG_SCHEMA *const schema = &m_SchemaCases[i].schema;
            Result_Ignore(Args_Parse(schema, 1, args_argv, &args, &help));
            return 0;
        }
    }
    return 2;
}
