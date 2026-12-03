#include "tests/test.h"

#include "core/base/hook.h"
#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

#define M_EVENT "test/event"

typedef struct {
    char calls[16];
    int count;
} LOG;

static void M_Record(void *const arg, void *const data)
{
    LOG *const log = data;
    log->calls[log->count++] = *(const char *)arg;
}

TEST(subscribers_run_in_subscription_order)
{
    Hook_Clear();
    char a = 'a';
    char b = 'b';
    char c = 'c';
    CHECK(Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &b)));
    CHECK(Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &a)));
    CHECK(Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &c)));
    LOG log = {};
    Hook_Call(M_EVENT, &log);
    CHECK_EQ_STR(log.calls, "bac");
}

TEST(an_event_is_found_by_name_not_by_pointer)
{
    Hook_Clear();
    char a = 'a';
    char name[] = M_EVENT;
    CHECK(Result_Ignore(Hook_Subscribe(name, M_Record, &a)));
    LOG log = {};
    Hook_Call(M_EVENT, &log);
    CHECK_EQ_STR(log.calls, "a");
}

TEST(an_unknown_event_is_a_no_op)
{
    Hook_Clear();
    char a = 'a';
    CHECK(Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &a)));
    LOG log = {};
    Hook_Call("test/other", &log);
    Hook_Unsubscribe("test/other", M_Record, &a);
    CHECK_EQ_INT(log.count, 0);
}

TEST(unsubscribe_removes_only_the_matching_subscription)
{
    Hook_Clear();
    char a = 'a';
    char b = 'b';
    CHECK(Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &a)));
    CHECK(Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &b)));
    CHECK(Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &a)));
    Hook_Unsubscribe(M_EVENT, M_Record, &a);
    LOG log = {};
    Hook_Call(M_EVENT, &log);
    CHECK_EQ_STR(log.calls, "ba");

    Hook_Unsubscribe(M_EVENT, M_Record, &b);
    Hook_Unsubscribe(M_EVENT, M_Record, &a);
    log = (LOG) {};
    Hook_Call(M_EVENT, &log);
    CHECK_EQ_INT(log.count, 0);
}

TEST(a_full_event_fails_and_keeps_its_subscribers)
{
    Hook_Clear();
    char a = 'a';
    int added = 0;
    while (Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &a))) {
        added++;
    }
    CHECK(added > 0);
    LOG log = {};
    Hook_Call(M_EVENT, &log);
    CHECK_EQ_INT(log.count, added);
}

TEST(subscribe_all_adds_every_subscription_in_order)
{
    Hook_Clear();
    char a = 'a';
    char b = 'b';
    char c = 'c';
    const HOOK_SUBSCRIPTION hooks[] = {
        { M_EVENT, M_Record, &b },
        { "test/other", M_Record, &c },
        { M_EVENT, M_Record, &a },
    };
    CHECK(Result_Ignore(Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks))));
    LOG log = {};
    Hook_Call(M_EVENT, &log);
    Hook_Call("test/other", &log);
    CHECK_EQ_STR(log.calls, "bac");
}

TEST(subscribe_all_on_a_full_event_leaves_no_partial_subscriptions)
{
    Hook_Clear();
    char a = 'a';
    char b = 'b';
    int added = 0;
    while (Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &a))) {
        added++;
    }
    const HOOK_SUBSCRIPTION hooks[] = {
        { "test/other", M_Record, &b },
        { M_EVENT, M_Record, &b },
    };
    CHECK(!Result_Ignore(Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks))));
    LOG log = {};
    Hook_Call("test/other", &log);
    CHECK_EQ_INT(log.count, 0);
    Hook_Call(M_EVENT, &log);
    CHECK_EQ_INT(log.count, added);
    CHECK(memchr(log.calls, 'b', (size_t)log.count) == nullptr);
}

TEST(a_full_registry_fails_for_a_new_event)
{
    Hook_Clear();
    static char names[64][16];
    char a = 'a';
    int added = 0;
    for (; added < 64; added++) {
        snprintf(names[added], sizeof(names[added]), "test/%d", added);
        if (!Result_Ignore(Hook_Subscribe(names[added], M_Record, &a))) {
            break;
        }
    }
    CHECK(added > 0 && added < 64);
    CHECK(Result_Ignore(Hook_Subscribe(names[0], M_Record, &a)));
    LOG log = {};
    Hook_Call(names[0], &log);
    CHECK_EQ_INT(log.count, 2);
}

TEST(clear_drops_every_subscription)
{
    Hook_Clear();
    char a = 'a';
    CHECK(Result_Ignore(Hook_Subscribe(M_EVENT, M_Record, &a)));
    CHECK(Result_Ignore(Hook_Subscribe("test/other", M_Record, &a)));
    Hook_Clear();
    LOG log = {};
    Hook_Call(M_EVENT, &log);
    Hook_Call("test/other", &log);
    CHECK_EQ_INT(log.count, 0);
}
