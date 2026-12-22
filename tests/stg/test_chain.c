#include "tests/chain_probe.h"
#include "tests/test.h"

#include "core/base/hook.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <stdint.h>

typedef struct {
    char text[16];
    int length;
} LOG;

// Logs its tag on each call and returns status repeat times, then
// final. With remove set, removes that element on its first call.
typedef struct {
    LOG *log;
    char tag;
    CHAIN_STATUS status;
    int repeat;
    CHAIN_STATUS final;
    CHAIN_ELEM *remove;
    // Points at two consecutive elements, which M_AddTwo adds at the
    // priorities of adds_at.
    CHAIN_ELEM *adds;
    int16_t adds_at[2];
    RESULT added_result;
    int added_calls;
    int deleted_calls;
} ELEM;

typedef struct {
    char tag;
    CHAIN_STATUS status;
    int16_t priority;
} SPEC;

typedef struct {
    LOG log;
    CHAIN_ELEM elems[4];
    ELEM args[4];
    int calc_ends;
} FIXTURE;

static const CHAIN_ORDER m_DefaultOrder = {};
static const CHAIN_ORDER m_AddAhead = { .add_ahead = true };
static const CHAIN_ORDER m_AddedFirst = { .added_first = true };
static const CHAIN_ORDER m_NextFirst = { .next_first = true };

// Points at the order that M_Build sets.
static const CHAIN_ORDER *m_Order = &m_DefaultOrder;

static void M_Log(LOG *const log, const char tag)
{
    log->text[log->length++] = tag;
    log->text[log->length] = '\0';
}

static CHAIN_STATUS M_Callback(void *const arg)
{
    ELEM *const elem = arg;
    M_Log(elem->log, elem->tag);
    if (elem->remove != nullptr) {
        CHAIN_ELEM *const target = elem->remove;
        elem->remove = nullptr;
        Chain_Remove(target);
    }
    return elem->repeat-- > 0 ? elem->status : elem->final;
}

static RESULT M_Added(void *const arg)
{
    ELEM *const elem = arg;
    elem->added_calls++;
    return elem->added_result;
}

static void M_Deleted(void *const arg)
{
    ELEM *const elem = arg;
    elem->deleted_calls++;
}

static void M_LogDeleted(void *const arg)
{
    ELEM *const elem = arg;
    M_Log(elem->log, elem->tag);
}

static void M_CalcEnd(void *const arg, void *const data)
{
    FIXTURE *const fixture = arg;
    fixture->calc_ends++;
}

// Adds one element per spec, in order, to the draw chain when draw is
// set and to the update chain otherwise.
static void M_Build(
    FIXTURE *const fixture, const bool draw, const SPEC *const specs,
    const int count)
{
    *fixture = (FIXTURE) {};
    Chain_Init();
    Chain_SetOrder(m_Order);
    Hook_Clear();
    CHECK(Result_Ignore(
        Hook_Subscribe(CHAIN_EVENT_CALC_END, M_CalcEnd, fixture)));
    for (int i = 0; i < count; i++) {
        ELEM *const arg = &fixture->args[i];
        *arg = (ELEM) {
            .log = &fixture->log,
            .tag = specs[i].tag,
            .final = specs[i].status,
        };
        CHAIN_ELEM *const elem = &fixture->elems[i];
        Chain_InitElem(elem, M_Callback, arg);
        elem->deleted = M_Deleted;
        Result_Ignore(
            draw //
                ? Chain_AddDraw(elem, specs[i].priority)
                : Chain_AddCalc(elem, specs[i].priority));
    }
}

#define BUILD(fixture, draw, ...)                                              \
    M_Build(                                                                   \
        fixture, draw, (const SPEC[]) { __VA_ARGS__ },                         \
        sizeof((const SPEC[]) { __VA_ARGS__ }) / sizeof(SPEC))

TEST(each_status_decides_the_run)
{
    static const struct {
        CHAIN_STATUS status;
        CHAIN_RUN run;
        const char *log;
        int deleted_calls;
    } cases[] = {
        { CHAIN_REMOVE, CHAIN_RUN_CONTINUE, "12", 1 },
        { CHAIN_CONTINUE, CHAIN_RUN_CONTINUE, "12", 0 },
        { CHAIN_STOP, CHAIN_RUN_CONTINUE, "1", 0 },
        { CHAIN_QUIT, CHAIN_RUN_QUIT, "1", 0 },
        { CHAIN_RESET, CHAIN_RUN_RESET, "1", 0 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        FIXTURE fixture;
        BUILD(
            &fixture, false, { '1', cases[i].status, 0 },
            { '2', CHAIN_CONTINUE, 1 });
        CHECK(Chain_RunCalc() == cases[i].run);
        CHECK_EQ_STR(fixture.log.text, cases[i].log);
        CHECK_EQ_INT(fixture.args[0].deleted_calls, cases[i].deleted_calls);
        CHECK_EQ_INT(fixture.calc_ends, 1);
    }
}

TEST(again_calls_the_same_callback_again)
{
    FIXTURE fixture;
    BUILD(&fixture, false, { '1', CHAIN_CONTINUE, 0 });
    fixture.args[0].status = CHAIN_AGAIN;
    fixture.args[0].repeat = 2;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "111");
}

TEST(restart_runs_from_the_start_and_ends_a_calc)
{
    FIXTURE fixture;
    BUILD(
        &fixture, false, { '1', CHAIN_CONTINUE, 0 },
        { '2', CHAIN_CONTINUE, 1 });
    fixture.args[1].status = CHAIN_RESTART;
    fixture.args[1].repeat = 1;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "1212");
    CHECK_EQ_INT(fixture.calc_ends, 2);
}

TEST(restart_runs_again_without_calc_end)
{
    FIXTURE fixture;
    BUILD(
        &fixture, false, { '1', CHAIN_CONTINUE, 0 },
        { '2', CHAIN_CONTINUE, 1 });
    Hook_Clear();
    fixture.args[1].status = CHAIN_RESTART;
    fixture.args[1].repeat = 1;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "1212");
}

TEST(an_empty_run_quits)
{
    FIXTURE fixture;
    BUILD(&fixture, false, { '1', CHAIN_CONTINUE, 0 });
    Chain_Remove(&fixture.elems[0]);
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
}

TEST(priority_orders_and_equal_priorities_keep_insertion_order)
{
    FIXTURE fixture;
    BUILD(
        &fixture, false, { 'c', CHAIN_CONTINUE, 9 }, { 'a', CHAIN_CONTINUE, 0 },
        { 'b', CHAIN_CONTINUE, 5 }, { 'B', CHAIN_CONTINUE, 5 });
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "abBc");
}

TEST(an_element_without_callback_is_skipped_and_not_counted)
{
    FIXTURE fixture;
    BUILD(&fixture, false, { '1', CHAIN_CONTINUE, 0 });
    fixture.elems[0].callback = nullptr;
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    CHECK_EQ_STR(fixture.log.text, "");
}

TEST(removing_every_element_is_not_an_empty_run)
{
    FIXTURE fixture;
    BUILD(&fixture, false, { '1', CHAIN_REMOVE, 0 });
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK(ChainProbe_GetCalc()->next == nullptr);
}

TEST(stopping_on_the_first_callback_is_not_an_empty_run)
{
    FIXTURE fixture;
    BUILD(&fixture, false, { '1', CHAIN_STOP, 0 });
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
}

TEST(removing_the_next_element_skips_it)
{
    FIXTURE fixture;
    BUILD(
        &fixture, false, { '1', CHAIN_CONTINUE, 0 }, { '2', CHAIN_CONTINUE, 1 },
        { '3', CHAIN_CONTINUE, 2 });
    fixture.args[0].remove = &fixture.elems[1];
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "13");
    CHECK_EQ_INT(fixture.args[1].deleted_calls, 1);
}

TEST(removing_itself_ends_the_run)
{
    FIXTURE fixture;
    BUILD(
        &fixture, false, { '1', CHAIN_CONTINUE, 0 },
        { '2', CHAIN_CONTINUE, 1 });
    fixture.args[0].remove = &fixture.elems[0];
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "1");
}

TEST(each_status_decides_the_draw_run)
{
    static const struct {
        CHAIN_STATUS status;
        const char *log;
        int deleted_calls;
    } cases[] = {
        { CHAIN_REMOVE, "12", 1 }, { CHAIN_CONTINUE, "12", 0 },
        { CHAIN_STOP, "1", 0 },    { CHAIN_QUIT, "1", 0 },
        { CHAIN_RESET, "1", 0 },   { CHAIN_RESTART, "12", 0 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        FIXTURE fixture;
        BUILD(
            &fixture, true, { '1', cases[i].status, 0 },
            { '2', CHAIN_CONTINUE, 1 });
        Chain_RunDraw();
        CHECK_EQ_STR(fixture.log.text, cases[i].log);
        CHECK_EQ_INT(fixture.args[0].deleted_calls, cases[i].deleted_calls);
    }
}

TEST(draw_calls_the_same_callback_again)
{
    FIXTURE fixture;
    BUILD(&fixture, true, { '1', CHAIN_CONTINUE, 0 });
    fixture.args[0].status = CHAIN_AGAIN;
    fixture.args[0].repeat = 2;
    Chain_RunDraw();
    CHECK_EQ_STR(fixture.log.text, "111");
}

TEST(draw_treats_restart_as_continue)
{
    FIXTURE fixture;
    BUILD(
        &fixture, true, { '1', CHAIN_RESTART, 0 }, { '2', CHAIN_CONTINUE, 1 });
    Chain_RunDraw();
    CHECK_EQ_STR(fixture.log.text, "12");
    CHECK_EQ_INT(fixture.calc_ends, 0);
}

TEST(draw_priority_orders_and_equal_priorities_keep_insertion_order)
{
    FIXTURE fixture;
    BUILD(
        &fixture, true, { 'b', CHAIN_CONTINUE, 5 }, { 'a', CHAIN_CONTINUE, 0 },
        { 'B', CHAIN_CONTINUE, 5 }, { 'A', CHAIN_CONTINUE, 0 });
    Chain_RunDraw();
    CHECK_EQ_STR(fixture.log.text, "aAbB");
}

TEST(added_runs_once_and_its_failure_is_returned)
{
    Chain_Init();
    ELEM arg = { .added_result = FAIL("broken") };
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_Callback, &arg);
    elem.added = M_Added;
    const RESULT result = Chain_AddCalc(&elem, 0);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK_EQ_INT(arg.added_calls, 1);
    CHECK(elem.added == nullptr);
}

static RESULT M_AddTwo(void *const arg)
{
    const ELEM *const elem = arg;
    MUST(Chain_AddCalc(&elem->adds[0], elem->adds_at[0]));
    return Chain_AddCalc(&elem->adds[1], elem->adds_at[1]);
}

// Adds elem as a chain that calls added before inserting it.
static RESULT M_AddCalcAddedFirst(
    CHAIN_ELEM *const elem, const int16_t priority)
{
    RESULT (*const added)(void *) = elem->added;
    elem->added = nullptr;
    MUST(added(elem->arg));
    return Chain_AddCalc(elem, priority);
}

// Runs a chain of x at 4 and then p at 4, whose added adds c at low and C
// at 5, with p added by add, and returns the order the calc ran them in.
static const char *M_RunAddedAdds(
    FIXTURE *const fixture, RESULT (*const add)(CHAIN_ELEM *, int16_t),
    const int16_t low)
{
    BUILD(fixture, false, { 'x', CHAIN_CONTINUE, 4 });
    const char tags[] = { 'p', 'c', 'C' };
    for (int i = 1; i < 4; i++) {
        fixture->args[i] = (ELEM) {
            .log = &fixture->log,
            .tag = tags[i - 1],
            .final = CHAIN_CONTINUE,
        };
        Chain_InitElem(&fixture->elems[i], M_Callback, &fixture->args[i]);
    }
    fixture->args[1].adds = &fixture->elems[2];
    fixture->args[1].adds_at[0] = low;
    fixture->args[1].adds_at[1] = 5;
    fixture->elems[1].added = M_AddTwo;
    CHECK(Result_Log(add(&fixture->elems[1], 4), LOG_LEVEL_ERROR));
    CHECK(fixture->elems[1].added == nullptr);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    return fixture->log.text;
}

// An added that adds elements at priorities other than its own element's
// gives the same order whether added runs after the insert or before it.
TEST(adds_from_added_keep_their_order_before_or_after_the_insert)
{
    FIXTURE after;
    CHECK_EQ_STR(M_RunAddedAdds(&after, Chain_AddCalc, 3), "cxpC");
    FIXTURE before;
    CHECK_EQ_STR(M_RunAddedAdds(&before, M_AddCalcAddedFirst, 3), "cxpC");
}

// An add at the element's own priority runs after the element, as it was
// inserted first. th08 never adds at an element's own priority from added.
TEST(an_add_from_added_at_the_same_priority_runs_after_the_element)
{
    FIXTURE fixture;
    CHECK_EQ_STR(M_RunAddedAdds(&fixture, Chain_AddCalc, 4), "xpcC");
}

TEST(remove_calls_deleted_once_and_clears_the_callback)
{
    FIXTURE fixture;
    BUILD(&fixture, false, { '1', CHAIN_CONTINUE, 0 });
    Chain_Remove(&fixture.elems[0]);
    Chain_Remove(&fixture.elems[0]);
    CHECK_EQ_INT(fixture.args[0].deleted_calls, 1);
    CHECK(fixture.elems[0].callback == nullptr);
}

TEST(release_removes_the_update_chain_first_in_order)
{
    FIXTURE fixture;
    BUILD(
        &fixture, false, { '1', CHAIN_CONTINUE, 0 },
        { '2', CHAIN_CONTINUE, 1 });
    Chain_InitElem(&fixture.elems[2], M_Callback, &fixture.args[2]);
    fixture.args[2] = (ELEM) { .log = &fixture.log, .tag = '3' };
    Result_Ignore(Chain_AddDraw(&fixture.elems[2], 0));
    for (int i = 0; i < 3; i++) {
        fixture.elems[i].deleted = M_LogDeleted;
    }
    Chain_Shutdown();
    CHECK_EQ_STR(fixture.log.text, "123");
    CHECK(ChainProbe_GetCalc()->next == nullptr);
    CHECK(ChainProbe_GetDraw()->next == nullptr);
}

TEST(add_ahead_puts_equal_priorities_newest_first)
{
    m_Order = &m_AddAhead;
    FIXTURE fixture;
    BUILD(
        &fixture, false, { 'c', CHAIN_CONTINUE, 9 }, { 'a', CHAIN_CONTINUE, 0 },
        { 'b', CHAIN_CONTINUE, 5 }, { 'B', CHAIN_CONTINUE, 5 });
    m_Order = &m_DefaultOrder;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "aBbc");
}

// An add from added at the element's own priority runs before the element,
// as added_first inserts it first.
TEST(added_first_calls_added_before_linking)
{
    m_Order = &m_AddedFirst;
    FIXTURE fixture;
    const char *const text = M_RunAddedAdds(&fixture, Chain_AddCalc, 4);
    m_Order = &m_DefaultOrder;
    CHECK_EQ_STR(text, "xcpC");
}

TEST(next_first_ends_the_run_at_a_removed_next_element)
{
    m_Order = &m_NextFirst;
    FIXTURE fixture;
    BUILD(
        &fixture, false, { '1', CHAIN_CONTINUE, 0 }, { '2', CHAIN_CONTINUE, 1 },
        { '3', CHAIN_CONTINUE, 2 });
    m_Order = &m_DefaultOrder;
    fixture.args[0].remove = &fixture.elems[1];
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "1");
}

TEST(next_first_goes_on_past_an_element_that_removes_itself)
{
    m_Order = &m_NextFirst;
    FIXTURE fixture;
    BUILD(
        &fixture, false, { '1', CHAIN_CONTINUE, 0 },
        { '2', CHAIN_CONTINUE, 1 });
    m_Order = &m_DefaultOrder;
    fixture.args[0].remove = &fixture.elems[0];
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "12");
}

TEST(init_restores_the_default_order)
{
    FIXTURE fixture = {};
    Chain_SetOrder(&m_AddAhead);
    Chain_Init();
    for (int i = 0; i < 2; i++) {
        fixture.args[i] = (ELEM) {
            .log = &fixture.log,
            .tag = (char)('1' + i),
            .final = CHAIN_CONTINUE,
        };
        Chain_InitElem(&fixture.elems[i], M_Callback, &fixture.args[i]);
        CHECK(Result_Ignore(Chain_AddCalc(&fixture.elems[i], 5)));
    }
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "12");
}
