#include "core/base/hook.h"

#include <string.h>

#define M_MAX_EVENTS 16
#define M_MAX_SUBSCRIBERS 8

typedef struct {
    HOOK_FN fn;
    void *arg;
} M_SUBSCRIBER;

typedef struct {
    const char *name;
    int count;
    M_SUBSCRIBER subscribers[M_MAX_SUBSCRIBERS];
} M_EVENT;

static M_EVENT m_Events[M_MAX_EVENTS];
static int m_EventCount;

static M_EVENT *M_Find(const char *const name)
{
    for (int i = 0; i < m_EventCount; i++) {
        if (strcmp(m_Events[i].name, name) == 0) {
            return &m_Events[i];
        }
    }
    return nullptr;
}

RESULT Hook_Subscribe(
    const char *const event, const HOOK_FN fn, void *const arg)
{
    M_EVENT *found = M_Find(event);
    if (found == nullptr) {
        FAIL_IF(
            m_EventCount == M_MAX_EVENTS, "%s: too many hook events", event);
        found = &m_Events[m_EventCount++];
        *found = (M_EVENT) { .name = event };
    }
    FAIL_IF(
        found->count == M_MAX_SUBSCRIBERS, "%s: too many subscribers", event);
    found->subscribers[found->count++] = (M_SUBSCRIBER) { fn, arg };
    return OK;
}

RESULT Hook_SubscribeAll(
    const HOOK_SUBSCRIPTION *const subscriptions, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        const HOOK_SUBSCRIPTION *const sub = &subscriptions[i];
        const RESULT result = Hook_Subscribe(sub->event, sub->fn, sub->arg);
        if (!IS_OK(result)) {
            while (i-- > 0) {
                Hook_Unsubscribe(
                    subscriptions[i].event, subscriptions[i].fn,
                    subscriptions[i].arg);
            }
            return result;
        }
    }
    return OK;
}

void Hook_Unsubscribe(
    const char *const event, const HOOK_FN fn, void *const arg)
{
    M_EVENT *const found = M_Find(event);
    if (found == nullptr) {
        return;
    }
    for (int i = 0; i < found->count; i++) {
        if (found->subscribers[i].fn == fn
            && found->subscribers[i].arg == arg) {
            found->count--;
            memmove(
                &found->subscribers[i], &found->subscribers[i + 1],
                (size_t)(found->count - i) * sizeof(M_SUBSCRIBER));
            break;
        }
    }
    if (found->count == 0) {
        *found = m_Events[--m_EventCount];
    }
}

void Hook_Call(const char *const event, void *const data)
{
    const M_EVENT *const found = M_Find(event);
    if (found == nullptr) {
        return;
    }
    for (int i = 0; i < found->count; i++) {
        found->subscribers[i].fn(found->subscribers[i].arg, data);
    }
}

void Hook_Clear(void)
{
    m_EventCount = 0;
}
