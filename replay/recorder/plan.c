#include "replay/recorder/plan.h"

#include "replay/recorder.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/path.h"
#include "core/io/reader.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_MAX_TOKENS 32
// Counts the expansions that may nest in each other.
#define M_MAX_DEPTH 8

typedef struct {
    const char *name;
    RECORDER_GOAL_TYPE type;
    bool valued;
} M_GOAL_NAME;

static const M_GOAL_NAME m_Goals[] = {
    { "stage", RECORDER_GOAL_STAGE, true },
    { "frame", RECORDER_GOAL_FRAME, true },
    { "score", RECORDER_GOAL_SCORE, true },
    { "scene", RECORDER_GOAL_SCENE, true },
};

static RESULT M_ParseNumber(const char *const text, int32_t *const out)
{
    char *end = nullptr;
    errno = 0;
    const long value = strtol(text, &end, 10);
    FAIL_IF(
        end == text || *end != '\0' || errno != 0 || value < INT32_MIN + 1
            || value > INT32_MAX,
        "%s is not a number", text);
    *out = (int32_t)value;
    return OK;
}

// Finds value among names, ignoring case and skipping gaps, or reads it as
// a number when names is null.
static RESULT M_ParseSlot(
    const char *const what, const char *const *const names, const int32_t count,
    const char *const value, int32_t *const out)
{
    if (names == nullptr) {
        return Result_Prefix(M_ParseNumber(value, out), "%s", what);
    }
    for (int32_t i = 0; i < count; i++) {
        if (names[i] != nullptr && Str_EqualIgnoreCase(names[i], value)) {
            *out = i;
            return OK;
        }
    }
    return FAIL("%s has no %s", what, value);
}

// Splits line at spaces and tabs into tokens, which it ends in place.
static size_t M_Split(char *const line, char **const tokens)
{
    size_t count = 0;
    char *at = line;
    while (count < M_MAX_TOKENS) {
        at += strspn(at, " \t\r");
        if (*at == '\0') {
            break;
        }
        tokens[count++] = at;
        at += strcspn(at, " \t\r");
        if (*at != '\0') {
            *at++ = '\0';
        }
    }
    return count;
}

static RESULT M_ParseHeader(
    char *const *const tokens, const size_t count,
    const RECORDER_GAME *const game)
{
    FAIL_IF(
        count != 2 || strcmp(tokens[0], "game") != 0,
        "the plan starts with game NAME");
    const char *const program = game->program;
    const size_t name_size = strlen(tokens[1]);
    FAIL_IF(
        strncmp(program, tokens[1], name_size) != 0
            || strcmp(program + name_size, "record") != 0,
        "the plan is for %s, not %s", tokens[1], program);
    return OK;
}

// Reads the goal at tokens[0] and returns the tokens that it takes.
static RESULT M_ParseGoal(
    char *const *const tokens, const size_t count,
    const RECORDER_GAME *const game, RECORDER_GOAL *const out,
    size_t *const used)
{
    FAIL_IF(count == 0, "until lacks its goal");
    for (size_t i = 0; i < ARRAY_SIZE(m_Goals); i++) {
        const M_GOAL_NAME *const goal = &m_Goals[i];
        if (strcmp(goal->name, tokens[0]) != 0) {
            continue;
        }
        out->type = goal->type;
        *used = goal->valued ? 2 : 1;
        if (!goal->valued) {
            return OK;
        }
        FAIL_IF(count < 2, "until %s lacks its value", goal->name);
        if (goal->type == RECORDER_GOAL_STAGE) {
            return M_ParseSlot(
                "the stage table", game->stages, game->stage_count, tokens[1],
                &out->value);
        }
        if (goal->type == RECORDER_GOAL_SCENE) {
            FAIL_IF(
                game->scenes == nullptr, "%s names no scenes", game->program);
            return M_ParseSlot(
                "the scene table", game->scenes, game->scene_count, tokens[1],
                &out->value);
        }
        return M_ParseNumber(tokens[1], &out->value);
    }
    return FAIL("there is no goal %s", tokens[0]);
}

// Checks a part against what step's kind takes, with given whether the
// step gives it.
static RESULT M_CheckPart(
    const RECORDER_PLAN_STEP *const step, const char *const part,
    const RECORDER_PART takes, const bool given)
{
    const char *const verb = step->kind->verb;
    FAIL_IF(given && takes == RECORDER_PART_NONE, "%s takes no %s", verb, part);
    FAIL_IF(
        !given && takes == RECORDER_PART_REQUIRED, "%s needs its %s", verb,
        part);
    return OK;
}

// Checks step's argument, goal and keys against what its kind takes.
static RESULT M_CheckParts(const RECORDER_PLAN_STEP *const step)
{
    const RECORDER_STEP_KIND *const kind = step->kind;
    MUST(M_CheckPart(step, "argument", kind->arg, step->arg != nullptr));
    const bool goal = step->goal.type != RECORDER_GOAL_NONE;
    MUST(M_CheckPart(step, "goal", kind->goal, goal));
    for (size_t i = 0; i < step->key_count && !kind->any_keys; i++) {
        bool known = false;
        for (size_t j = 0; j < kind->key_count; j++) {
            known = known || strcmp(step->keys[i].key, kind->keys[j]) == 0;
        }
        FAIL_IF(!known, "%s takes no key %s", kind->verb, step->keys[i].key);
    }
    return OK;
}

static RESULT M_ParseStep(
    char *const *const tokens, const size_t count,
    const RECORDER_GAME *const game,
    const RECORDER_STEP_KIND *const *const kinds, const size_t kind_count,
    ARENA *const arena, RECORDER_PLAN_STEP *const out)
{
    for (size_t i = 0; i < kind_count && out->kind == nullptr; i++) {
        if (strcmp(kinds[i]->verb, tokens[0]) == 0) {
            out->kind = kinds[i];
        }
    }
    FAIL_IF(out->kind == nullptr, "there is no verb %s", tokens[0]);
    size_t until = count;
    for (size_t i = 1; i < count && until == count; i++) {
        if (strcmp(tokens[i], "until") == 0) {
            until = i;
        }
    }
    // Takes the token after the verb as the argument when the verb needs
    // one, else when the tokens up to the goal leave one over the keys; a
    // verb that takes none reports the extra token as its argument.
    size_t at = 1;
    bool argued = until < count ? until == 2 : count % 2 == 0;
    if (out->kind->arg == RECORDER_PART_REQUIRED) {
        argued = count > 1 && until != 1;
    }
    if (argued) {
        out->arg = Str_DupWith(Arena_Allocator(arena), tokens[1]);
        at = 2;
    }
    if (until < count) {
        FAIL_IF(until > 2, "the step has more than one argument");
        size_t used = 0;
        MUST(M_ParseGoal(
            tokens + until + 1, count - until - 1, game, &out->goal, &used));
        at = until + 1 + used;
    }
    FAIL_IF((count - at) % 2 != 0, "a key lacks its value");
    out->key_count = (count - at) / 2;
    RECORDER_PLAN_KEY *const keys = Arena_AllocArrZ(
        arena, out->key_count > 0 ? out->key_count : 1,
        sizeof(RECORDER_PLAN_KEY));
    for (size_t i = 0; i < out->key_count; i++) {
        keys[i] = (RECORDER_PLAN_KEY) {
            .key = Str_DupWith(Arena_Allocator(arena), tokens[at + 2 * i]),
            .value =
                Str_DupWith(Arena_Allocator(arena), tokens[at + 2 * i + 1]),
        };
    }
    out->keys = keys;
    MUST(M_CheckParts(out));
    if (out->kind->parse == nullptr) {
        return OK;
    }
    void *args = nullptr;
    MUST(out->kind->parse(out, game, arena, &args));
    out->args = args;
    return OK;
}

// Splits the line at start, up to its newline or end, into tokens without
// its comment. Returns the start of the next line, or nullptr.
static char *M_SplitLine(
    char *const start, char **const tokens, size_t *const count)
{
    char *next = strchr(start, '\n');
    if (next != nullptr) {
        *next++ = '\0';
    }
    char *const comment = strchr(start, '#');
    if (comment != nullptr) {
        *comment = '\0';
    }
    *count = M_Split(start, tokens);
    return next;
}

// Holds what parsing a plan needs as it goes: the game, the verbs, the
// steps so far and the expansions that it expands, outermost first.
typedef struct {
    const RECORDER_GAME *game;
    const RECORDER_PLAN_FILES *files;
    const RECORDER_STEP_KIND *const *kinds;
    size_t kind_count;
    ARENA *arena;
    RECORDER_PLAN_STEP *steps;
    size_t step_count;
    size_t capacity;
    const RECORDER_EXPANSION *chain[M_MAX_DEPTH];
    int32_t depth;
} M_PARSER;

// Finds the expansion named name, or returns nullptr.
static const RECORDER_EXPANSION *M_FindExpansion(
    const RECORDER_GAME *const game, const char *const name)
{
    for (int32_t i = 0; i < game->expansion_count; i++) {
        if (strcmp(game->expansions[i].name, name) == 0) {
            return &game->expansions[i];
        }
    }
    return nullptr;
}

// Replaces token, $PARAM, by what args, the expansion's arguments, give
// for it.
static RESULT M_Substitute(
    const RECORDER_EXPANSION *const expansion, char *const *const args,
    ARENA *const arena, char **const token)
{
    const char *const name = *token + 1;
    for (int32_t i = 0; i < expansion->param_count; i++) {
        const RECORDER_PARAM *const param = &expansion->params[i];
        if (strcmp(param->name, name) != 0) {
            continue;
        }
        if (param->values == nullptr) {
            *token = args[i];
            return OK;
        }
        for (int32_t j = 0; j < param->value_count; j++) {
            const RECORDER_VALUE *const value = &param->values[j];
            if (Str_EqualIgnoreCase(value->name, args[i])) {
                *token = Arena_Alloc(arena, 12);
                snprintf(*token, 12, "%d", (int)value->number);
                return OK;
            }
        }
        return FAIL("%s has no %s", param->name, args[i]);
    }
    return FAIL("there is no parameter %s", name);
}

static RESULT M_ParseLine(
    M_PARSER *parser, char *const *tokens, size_t count, int32_t line);

// Parses the lines of expansion's body with args, its step's arguments, as
// steps of line.
static RESULT M_Expand(
    M_PARSER *const parser, const RECORDER_EXPANSION *const expansion,
    char *const *const args, const size_t arg_count, const int32_t line)
{
    FAIL_IF(
        arg_count != (size_t)expansion->param_count, "%s takes %d arguments",
        expansion->name, expansion->param_count);
    for (int32_t i = 0; i < parser->depth; i++) {
        FAIL_IF(parser->chain[i] == expansion, "the expansions loop");
    }
    FAIL_IF(
        parser->depth == M_MAX_DEPTH, "the expansions nest deeper than %d",
        M_MAX_DEPTH);
    parser->chain[parser->depth++] = expansion;
    char *next = Str_DupWith(Arena_Allocator(parser->arena), expansion->body);
    while (next != nullptr) {
        char *tokens[M_MAX_TOKENS] = {};
        size_t count = 0;
        next = M_SplitLine(next, tokens, &count);
        for (size_t i = 0; i < count; i++) {
            if (tokens[i][0] == '$') {
                MUST(M_Substitute(expansion, args, parser->arena, &tokens[i]));
            }
        }
        MUST(M_ParseLine(parser, tokens, count, line));
    }
    parser->depth--;
    return OK;
}

// Parses tokens, a line without its comment, as a step or the steps of an
// expansion, all of line.
static RESULT M_ParseLine(
    M_PARSER *const parser, char *const *const tokens, const size_t count,
    const int32_t line)
{
    if (count == 0) {
        return OK;
    }
    const RECORDER_EXPANSION *const expansion =
        M_FindExpansion(parser->game, tokens[0]);
    if (expansion != nullptr) {
        return Result_Prefix(
            M_Expand(parser, expansion, tokens + 1, count - 1, line), "%s",
            expansion->name);
    }
    if (parser->step_count == parser->capacity) {
        parser->capacity = parser->capacity > 0 ? parser->capacity * 2 : 64;
        parser->steps = Mem_ReallocArr(
            parser->steps, parser->capacity, sizeof(RECORDER_PLAN_STEP));
    }
    RECORDER_PLAN_STEP *const step = &parser->steps[parser->step_count++];
    *step = (RECORDER_PLAN_STEP) { .line = line, .files = parser->files };
    return M_ParseStep(
        tokens, count, parser->game, parser->kinds, parser->kind_count,
        parser->arena, step);
}

static RESULT M_Parse(M_PARSER *const parser, char *next)
{
    bool header = false;
    for (int32_t line = 1; next != nullptr; line++) {
        char *tokens[M_MAX_TOKENS] = {};
        size_t count = 0;
        next = M_SplitLine(next, tokens, &count);
        if (count == 0) {
            continue;
        }
        FAIL_IF(count == M_MAX_TOKENS, "line %d: the line is too long", line);
        if (!header) {
            MUST(M_ParseHeader(tokens, count, parser->game), "line %d", line);
            header = true;
            continue;
        }
        MUST(M_ParseLine(parser, tokens, count, line), "line %d", line);
    }
    FAIL_IF(!header, "the plan is empty");
    return OK;
}

RESULT RecorderPlan_Parse(
    const char *const text, const RECORDER_GAME *const game,
    const RECORDER_PLAN_FILES *const files,
    const RECORDER_STEP_KIND *const *const kinds, const size_t kind_count,
    ARENA *const arena, RECORDER_PLAN *const out)
{
    static const RECORDER_PLAN_FILES none = {};
    M_PARSER parser = {
        .game = game,
        .files = files != nullptr ? files : &none,
        .kinds = kinds,
        .kind_count = kind_count,
        .arena = arena,
    };
    const RESULT result =
        M_Parse(&parser, Str_DupWith(Arena_Allocator(arena), text));
    if (IS_OK(result)) {
        const size_t size = parser.step_count * sizeof(RECORDER_PLAN_STEP);
        RECORDER_PLAN_STEP *const steps =
            Arena_Alloc(arena, size > 0 ? size : 1);
        if (size > 0) {
            memcpy(steps, parser.steps, size);
        }
        *out = (RECORDER_PLAN) {
            .steps = steps,
            .step_count = parser.step_count,
        };
    }
    Mem_Free(parser.steps);
    return result;
}

RESULT RecorderPlan_ReadFile(
    const RECORDER_PLAN_STEP *const step, const char *const name,
    ARENA *const arena, const void **const data, size_t *const size)
{
    const RECORDER_PLAN_FILES *const files = step->files;
    for (size_t i = 0; i < files->attachment_count; i++) {
        if (strcmp(files->attachments[i].name, name) == 0) {
            *data = files->attachments[i].data;
            *size = files->attachments[i].size;
            return OK;
        }
    }
    // An absolute name stays as it is; a relative one is beside the plan.
    char *const path = files->dir != nullptr && !Path_IsAbsolute(name)
        ? Path_Join(Arena_Allocator(arena), files->dir, name)
        : Str_DupWith(Arena_Allocator(arena), name);
    READER reader;
    MUST(Reader_OpenFile(&reader, path));
    *data = Reader_ReadCString(&reader, Arena_Allocator(arena), size);
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    return Result_Prefix(result, "%s", name);
}

const char *RecorderPlan_GetKey(
    const RECORDER_PLAN_STEP *const step, const char *const key)
{
    for (size_t i = 0; i < step->key_count; i++) {
        if (strcmp(step->keys[i].key, key) == 0) {
            return step->keys[i].value;
        }
    }
    return nullptr;
}
