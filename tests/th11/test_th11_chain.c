#include "tests/test.h"
#include "th11/chain.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

typedef struct {
    char text[128];
    int32_t length;
    int32_t calc_ends;
} LOG;

typedef struct {
    LOG *log;
    CHAIN_ELEM *self;
    char tag;
    CHAIN_STATUS status;
    CHAIN_STATUS final;
    int32_t repeats;
    CHAIN_ELEM *remove;
    CHAIN_ELEM *add;
    int16_t add_priority;
    bool disable_on_again;
    bool pause_on_again;
    bool remove_on_deleted;
    bool log_deleted;
    bool free_deleted;
    int32_t added_calls;
    int32_t deleted_calls;
    int32_t auxiliary_calls;
    bool added_unlinked;
    RESULT added_result;
} ARG;

typedef struct {
    LOG log;
    CHAIN_ELEM elems[4];
    ARG args[4];
} FIXTURE;

typedef struct {
    CHAIN_STATUS status;
    CHAIN_RUN run;
    const char *calc_log;
    const char *draw_log;
    int32_t deleted;
} STATUS_CASE;

static const STATUS_CASE m_StatusCases[] = {
    { CHAIN_REMOVE, CHAIN_RUN_CONTINUE, "AB", "AB", 1 },
    { CHAIN_CONTINUE, CHAIN_RUN_CONTINUE, "AB", "AB", 0 },
    { CHAIN_STOP, CHAIN_RUN_CONTINUE, "A", "A", 0 },
    { CHAIN_QUIT, CHAIN_RUN_QUIT, "A", "A", 0 },
    { CHAIN_RESET, CHAIN_RUN_RESET, "A", "A", 0 },
    { CHAIN_AUXILIARY, CHAIN_RUN_CONTINUE, "AxAB", "AB", 0 },
    { (CHAIN_STATUS)8, CHAIN_RUN_QUIT, "A", "AB", 0 },
    { (CHAIN_STATUS)9, CHAIN_RUN_CONTINUE, "AB", "AB", 0 },
};

static void M_Log(LOG *const log, const char tag)
{
    CHECK((size_t)log->length + 1 < sizeof(log->text));
    log->text[log->length++] = tag;
    log->text[log->length] = '\0';
}

static void M_Remove(ARG *const arg)
{
    if (arg->remove != nullptr) {
        CHAIN_ELEM *const remove = arg->remove;
        arg->remove = nullptr;
        Chain_Remove(remove);
    }
}

static CHAIN_STATUS M_Callback(void *const opaque)
{
    ARG *const arg = opaque;
    M_Log(arg->log, arg->tag);
    if (!arg->remove_on_deleted) {
        M_Remove(arg);
    }
    if (arg->add != nullptr) {
        CHAIN_ELEM *const add = arg->add;
        arg->add = nullptr;
        CHECK(Result_Ignore(Chain_AddCalc(add, arg->add_priority)));
    }
    const CHAIN_STATUS status = arg->repeats-- > 0 ? arg->status : arg->final;
    if (status == CHAIN_AGAIN) {
        if (arg->disable_on_again) {
            arg->self->disabled = true;
        }
        if (arg->pause_on_again) {
            Chain_SetPaused(true);
        }
    }
    return status;
}

static RESULT M_Added(void *const opaque)
{
    ARG *const arg = opaque;
    arg->added_calls++;
    arg->added_unlinked = arg->self->prev == nullptr
        && arg->self->next == nullptr && arg->self->added == nullptr;
    if (arg->add != nullptr) {
        CHECK(Result_Ignore(Chain_AddCalc(arg->add, arg->add_priority)));
        arg->add = nullptr;
    }
    return arg->added_result;
}

static void M_Deleted(void *const opaque)
{
    ARG *const arg = opaque;
    arg->deleted_calls++;
    if (arg->log_deleted) {
        M_Log(arg->log, '-');
        M_Log(arg->log, arg->tag);
    }
    M_Remove(arg);
    if (arg->free_deleted) {
        Mem_Free(arg->self);
        arg->self = nullptr;
    }
}

static void M_Auxiliary(void *const opaque)
{
    ARG *const arg = opaque;
    arg->auxiliary_calls++;
    M_Log(arg->log, 'x');
    M_Log(arg->log, arg->tag);
    M_Remove(arg);
}

static void M_CalcEnd(void *const opaque, void *const data)
{
    LOG *const log = opaque;
    CHECK(data == nullptr);
    log->calc_ends++;
}

static void M_Setup(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    Chain_Init();
    Hook_Clear();
    CHECK(Result_Ignore(
        Hook_Subscribe(CHAIN_EVENT_CALC_END, M_CalcEnd, &fixture->log)));
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(fixture->elems); i++) {
        ARG *const arg = &fixture->args[i];
        arg->log = &fixture->log;
        arg->tag = (char)('A' + i);
        arg->self = &fixture->elems[i];
        arg->final = CHAIN_CONTINUE;
        arg->added_result = OK;
        Chain_InitElem(arg->self, M_Callback, arg);
        arg->self->deleted = M_Deleted;
        arg->self->auxiliary = M_Auxiliary;
    }
}

static void M_Add(FIXTURE *const fixture, const bool draw, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        RESULT result;
        if (draw) {
            result = Chain_AddDraw(&fixture->elems[i], (int16_t)i);
        } else {
            result = Chain_AddCalc(&fixture->elems[i], (int16_t)i);
        }
        CHECK(Result_Ignore(result));
    }
}

TEST(init_elem_enables_and_clears_the_element)
{
    CHAIN_ELEM elem;
    memset(&elem, 0xff, sizeof(elem));
    Chain_InitElem(&elem, M_Callback, &elem);
    CHECK(elem.callback == M_Callback);
    CHECK(elem.arg == &elem);
    CHECK(!elem.disabled);
    CHECK(elem.added == nullptr);
    CHECK(elem.deleted == nullptr);
    CHECK(elem.auxiliary == nullptr);
    CHECK(elem.prev == nullptr);
    CHECK(elem.next == nullptr);
    CHECK_EQ_INT(elem.priority, 0);
}

TEST(priority_is_ascending_and_equal_priorities_add_ahead)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    CHECK(Result_Ignore(Chain_AddCalc(&fixture.elems[0], 5)));
    CHECK(Result_Ignore(Chain_AddCalc(&fixture.elems[1], 0)));
    CHECK(Result_Ignore(Chain_AddCalc(&fixture.elems[2], 5)));
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "BCA");
    Chain_Shutdown();
}

TEST(draw_uses_the_same_priority_order)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    CHECK(Result_Ignore(Chain_AddDraw(&fixture.elems[0], 5)));
    CHECK(Result_Ignore(Chain_AddDraw(&fixture.elems[1], 0)));
    CHECK(Result_Ignore(Chain_AddDraw(&fixture.elems[2], 5)));
    Chain_RunDraw();
    CHECK_EQ_STR(fixture.log.text, "BCA");
    CHECK_EQ_INT(fixture.log.calc_ends, 0);
    Chain_Shutdown();
}

TEST(each_status_controls_the_calc_and_draw_runs)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_StatusCases); i++) {
        const STATUS_CASE *const test = &m_StatusCases[i];
        FIXTURE fixture;
        M_Setup(&fixture);
        M_Add(&fixture, false, 2);
        fixture.args[0].final = test->status;
        CHECK(Chain_RunCalc() == test->run);
        CHECK_EQ_STR(fixture.log.text, test->calc_log);
        CHECK_EQ_INT(fixture.args[0].deleted_calls, test->deleted);
        CHECK_EQ_INT(fixture.log.calc_ends, 1);
        Chain_Shutdown();
        M_Setup(&fixture);
        M_Add(&fixture, true, 2);
        fixture.args[0].final = test->status;
        Chain_RunDraw();
        CHECK_EQ_STR(fixture.log.text, test->draw_log);
        CHECK_EQ_INT(fixture.args[0].deleted_calls, test->deleted);
        CHECK_EQ_INT(fixture.args[0].auxiliary_calls, 0);
        CHECK_EQ_INT(fixture.log.calc_ends, 0);
        Chain_Shutdown();
    }
}

TEST(again_repeats_until_the_callback_continues)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 2);
    fixture.args[0].status = CHAIN_AGAIN;
    fixture.args[0].repeats = 2;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "AAAB");
    Chain_Shutdown();
}

TEST(again_rechecks_enabled_before_running_again)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 1);
    fixture.args[0].status = CHAIN_AGAIN;
    fixture.args[0].repeats = 2;
    fixture.args[0].disable_on_again = true;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "A");
    Chain_Shutdown();
}

TEST(again_rechecks_pause_and_uses_auxiliary)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 2);
    fixture.args[0].status = CHAIN_AGAIN;
    fixture.args[0].repeats = 2;
    fixture.args[0].pause_on_again = true;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "AxAxB");
    CHECK_EQ_INT(fixture.args[0].auxiliary_calls, 1);
    Chain_Shutdown();
}

TEST(draw_again_rechecks_enabled)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, true, 2);
    fixture.args[0].status = CHAIN_AGAIN;
    fixture.args[0].repeats = 2;
    fixture.args[0].disable_on_again = true;
    Chain_RunDraw();
    CHECK_EQ_STR(fixture.log.text, "AB");
    Chain_Shutdown();
}

TEST(restart_repeats_the_update_list_and_raises_each_calc_end)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 2);
    fixture.args[1].status = CHAIN_RESTART;
    fixture.args[1].repeats = 1;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "ABAB");
    CHECK_EQ_INT(fixture.log.calc_ends, 2);
    Chain_Shutdown();
}

TEST(draw_treats_restart_as_continue)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, true, 2);
    fixture.args[0].final = CHAIN_RESTART;
    Chain_RunDraw();
    CHECK_EQ_STR(fixture.log.text, "AB");
    Chain_Shutdown();
}

TEST(empty_and_null_callback_lists_quit)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    M_Add(&fixture, false, 1);
    fixture.elems[0].callback = nullptr;
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    CHECK_EQ_STR(fixture.log.text, "");
    Chain_Shutdown();
}

TEST(disabled_callbacks_count_without_running_either_callback)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 1);
    fixture.elems[0].disabled = true;
    Chain_SetPaused(true);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "");
    CHECK_EQ_INT(fixture.args[0].auxiliary_calls, 0);
    Chain_Shutdown();
}

TEST(paused_updates_use_auxiliary_but_draw_ignores_pause)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 2);
    CHECK(Result_Ignore(Chain_AddDraw(&fixture.elems[2], 0)));
    fixture.elems[1].auxiliary = nullptr;
    Chain_SetPaused(true);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    Chain_RunDraw();
    CHECK_EQ_STR(fixture.log.text, "xAC");
    Chain_SetPaused(false);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "xACAB");
    Chain_Shutdown();
}

TEST(init_resumes_normal_callbacks)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    Chain_SetPaused(true);
    Chain_Init();
    M_Add(&fixture, false, 1);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "A");
    Chain_Shutdown();
}

TEST(added_runs_unlinked_once_and_failure_does_not_cancel_insertion)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    fixture.elems[0].added = M_Added;
    fixture.args[0].added_result = FAIL("initialization failed");
    CHECK(!Result_Ignore(Chain_AddCalc(&fixture.elems[0], 0)));
    CHECK_EQ_INT(fixture.args[0].added_calls, 1);
    CHECK(fixture.args[0].added_unlinked);
    CHECK(fixture.elems[0].added == nullptr);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "A");
    Chain_Shutdown();
}

TEST(added_can_insert_an_element_before_the_original_is_linked)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    fixture.elems[0].added = M_Added;
    fixture.args[0].add = &fixture.elems[1];
    fixture.args[0].add_priority = 3;
    CHECK(Result_Ignore(Chain_AddCalc(&fixture.elems[0], 3)));
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "AB");
    Chain_Shutdown();
}

TEST(an_insert_after_current_waits_for_the_next_pass)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 2);
    fixture.args[0].add = &fixture.elems[2];
    fixture.args[0].add_priority = 1;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "AB");
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "ABACB");
    Chain_Shutdown();
}

TEST(removing_current_keeps_the_saved_next)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 2);
    fixture.args[0].remove = &fixture.elems[0];
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "AB");
    CHECK_EQ_INT(fixture.args[0].deleted_calls, 1);
    Chain_Shutdown();
}

TEST(removing_the_saved_next_ends_the_pass)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 3);
    fixture.args[0].remove = &fixture.elems[1];
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "A");
    CHECK_EQ_INT(fixture.args[1].deleted_calls, 1);
    Chain_Shutdown();
}

TEST(deleted_can_remove_the_saved_next)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 3);
    fixture.args[0].final = CHAIN_REMOVE;
    fixture.args[0].remove = &fixture.elems[1];
    fixture.args[0].remove_on_deleted = true;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "A");
    CHECK_EQ_INT(fixture.args[0].deleted_calls, 1);
    CHECK_EQ_INT(fixture.args[1].deleted_calls, 1);
    Chain_Shutdown();
}

TEST(auxiliary_can_remove_the_saved_next)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 3);
    fixture.args[0].remove = &fixture.elems[1];
    Chain_SetPaused(true);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(fixture.log.text, "xA");
    Chain_Shutdown();
}

TEST(removed_elements_can_release_their_storage)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    CHAIN_ELEM *const elem = Mem_Alloc(sizeof(*elem));
    fixture.args[0].self = elem;
    fixture.args[0].final = CHAIN_REMOVE;
    fixture.args[0].free_deleted = true;
    Chain_InitElem(elem, M_Callback, &fixture.args[0]);
    elem->deleted = M_Deleted;
    CHECK(Result_Ignore(Chain_AddCalc(elem, 0)));
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK(fixture.args[0].self == nullptr);
    CHECK_EQ_INT(fixture.args[0].deleted_calls, 1);
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    Chain_Shutdown();
}

TEST(removing_the_last_callback_still_counts_the_pass)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 1);
    fixture.args[0].final = CHAIN_REMOVE;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    Chain_Shutdown();
}

TEST(remove_is_idempotent_and_clears_links_before_deleted)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 1);
    Chain_Remove(&fixture.elems[0]);
    Chain_Remove(&fixture.elems[0]);
    CHECK_EQ_INT(fixture.args[0].deleted_calls, 1);
    CHECK(fixture.elems[0].callback == nullptr);
    CHECK(fixture.elems[0].deleted == nullptr);
    CHECK(fixture.elems[0].prev == nullptr);
    CHECK(fixture.elems[0].next == nullptr);
    Chain_Shutdown();
}

TEST(shutdown_runs_paused_cleanup_before_draining_both_lists)
{
    FIXTURE fixture;
    M_Setup(&fixture);
    M_Add(&fixture, false, 2);
    CHECK(Result_Ignore(Chain_AddDraw(&fixture.elems[2], 0)));
    for (int32_t i = 0; i < 3; i++) {
        fixture.args[i].log_deleted = true;
    }
    Chain_Shutdown();
    CHECK_EQ_STR(fixture.log.text, "xAxB-A-B-C");
    CHECK_EQ_INT(fixture.log.calc_ends, 1);
    for (int32_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(fixture.args[i].deleted_calls, 1);
    }
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    Chain_RunDraw();
    CHECK_EQ_STR(fixture.log.text, "xAxB-A-B-C");
}
