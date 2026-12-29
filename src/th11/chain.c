#include "th11/chain.h"

#include "core/base/assert.h"
#include "core/base/hook.h"

#include <string.h>

typedef enum {
    M_QUIT_STATUS = 8,
} M_STATUS;

typedef struct M_ITERATION {
    CHAIN_ELEM *current;
    CHAIN_ELEM *next;
    struct M_ITERATION *previous;
} M_ITERATION;

static struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    M_ITERATION *iteration;
    bool paused;
} m_Chain;

static RESULT M_CallAdded(CHAIN_ELEM *const elem)
{
    RESULT (*const added)(void *) = elem->added;
    elem->added = nullptr;
    return added != nullptr ? added(elem->arg) : OK;
}

static RESULT M_Add(
    CHAIN_ELEM *const head, CHAIN_ELEM *const elem, const int16_t priority)
{
    ASSERT(priority >= 0);
    const RESULT result = M_CallAdded(elem);
    elem->priority = priority;
    CHAIN_ELEM *cur = head;
    while (cur->next != nullptr && cur->next->priority < priority) {
        cur = cur->next;
    }
    elem->prev = cur;
    elem->next = cur->next;
    if (cur->next != nullptr) {
        cur->next->prev = elem;
    }
    cur->next = elem;
    return result;
}

static void M_CallAuxiliary(CHAIN_ELEM *const elem)
{
    if (elem->auxiliary != nullptr) {
        elem->auxiliary(elem->arg);
    }
}

static CHAIN_STATUS M_Run(
    CHAIN_ELEM *elem, const bool calc, int32_t *const count)
{
    M_ITERATION iteration = { .previous = m_Chain.iteration };
    m_Chain.iteration = &iteration;
    *count = 0;
    CHAIN_STATUS status = CHAIN_CONTINUE;
    while (elem != nullptr) {
        iteration.current = elem;
        iteration.next = elem->next;
        if (elem->callback == nullptr) {
            elem = iteration.next;
            continue;
        }
        do {
            if (elem->disabled) {
                break;
            }
            if (calc && m_Chain.paused) {
                M_CallAuxiliary(elem);
                break;
            }
            status = elem->callback(elem->arg);
            if (calc && (int32_t)status == M_QUIT_STATUS) {
                status = CHAIN_QUIT;
            }
            if (calc && status == CHAIN_AUXILIARY
                && iteration.current != nullptr) {
                M_CallAuxiliary(elem);
            }
        } while (status == CHAIN_AGAIN && iteration.current != nullptr);
        if (status == CHAIN_STOP || status == CHAIN_QUIT
            || status == CHAIN_RESET || (calc && status == CHAIN_RESTART)) {
            break;
        }
        (*count)++;
        if (status == CHAIN_REMOVE && iteration.current != nullptr) {
            Chain_Remove(elem);
        }
        elem = iteration.next;
        status = CHAIN_CONTINUE;
    }
    m_Chain.iteration = iteration.previous;
    return status;
}

void Chain_Init(void)
{
    memset(&m_Chain, 0, sizeof(m_Chain));
}

void Chain_InitElem(
    CHAIN_ELEM *const elem, CHAIN_STATUS (*const callback)(void *),
    void *const arg)
{
    memset(elem, 0, sizeof(*elem));
    elem->callback = callback;
    elem->arg = arg;
}

RESULT Chain_AddCalc(CHAIN_ELEM *const elem, const int16_t priority)
{
    return M_Add(&m_Chain.calc, elem, priority);
}

RESULT Chain_AddDraw(CHAIN_ELEM *const elem, const int16_t priority)
{
    return M_Add(&m_Chain.draw, elem, priority);
}

void Chain_Remove(CHAIN_ELEM *const elem)
{
    if (elem->prev == nullptr) {
        return;
    }
    for (M_ITERATION *iteration = m_Chain.iteration; iteration != nullptr;
         iteration = iteration->previous) {
        if (iteration->next == elem) {
            iteration->next = nullptr;
        }
        if (iteration->current == elem) {
            iteration->current = nullptr;
        }
    }
    elem->callback = nullptr;
    elem->prev->next = elem->next;
    if (elem->next != nullptr) {
        elem->next->prev = elem->prev;
    }
    elem->prev = nullptr;
    elem->next = nullptr;
    void (*const deleted)(void *) = elem->deleted;
    elem->deleted = nullptr;
    if (deleted != nullptr) {
        deleted(elem->arg);
    }
}

void Chain_SetPaused(const bool paused)
{
    m_Chain.paused = paused;
}

CHAIN_RUN Chain_RunCalc(void)
{
    int32_t count;
    CHAIN_STATUS status;
    do {
        status = M_Run(m_Chain.calc.next, true, &count);
        Hook_Call(CHAIN_EVENT_CALC_END, nullptr);
    } while (status == CHAIN_RESTART);
    if (status == CHAIN_QUIT || (status == CHAIN_CONTINUE && count == 0)) {
        return CHAIN_RUN_QUIT;
    }
    return status == CHAIN_RESET ? CHAIN_RUN_RESET : CHAIN_RUN_CONTINUE;
}

void Chain_RunDraw(void)
{
    int32_t count;
    M_Run(m_Chain.draw.next, false, &count);
}

void Chain_Shutdown(void)
{
    Chain_SetPaused(true);
    Chain_RunCalc();
    while (m_Chain.calc.next != nullptr) {
        Chain_Remove(m_Chain.calc.next);
    }
    while (m_Chain.draw.next != nullptr) {
        Chain_Remove(m_Chain.draw.next);
    }
}
