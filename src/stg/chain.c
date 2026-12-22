#include "stg/chain.h"

#include "core/base/assert.h"
#include "core/base/hook.h"

#include <string.h>

static struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    // While a run removes an element: the element it goes on to, which
    // Chain_Remove clears when a deleted callback removes it too.
    CHAIN_ELEM **next;
    CHAIN_ORDER order;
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
    elem->priority = priority;
    const bool ahead = m_Chain.order.add_ahead;
    RESULT result = m_Chain.order.added_first ? M_CallAdded(elem) : OK;
    CHAIN_ELEM *cur = head;
    while (cur->next != nullptr
           && (cur->next->priority < priority
               || (!ahead && cur->next->priority == priority))) {
        cur = cur->next;
    }
    elem->prev = cur;
    elem->next = cur->next;
    if (cur->next != nullptr) {
        cur->next->prev = elem;
    }
    cur->next = elem;
    if (!m_Chain.order.added_first) {
        result = M_CallAdded(elem);
    }
    return result;
}

// Returns the status that ended the run, or CHAIN_CONTINUE at the end of
// the list. count is the number of callbacks that ran. CHAIN_RESTART ends
// the run only when restart is set.
static CHAIN_STATUS M_Run(
    CHAIN_ELEM *elem, const bool restart, int *const count)
{
    *count = 0;
    while (elem != nullptr) {
        if (elem->callback == nullptr) {
            elem = elem->next;
            continue;
        }
        CHAIN_ELEM *next = m_Chain.order.next_first ? elem->next : nullptr;
        CHAIN_STATUS status;
        do {
            status = elem->callback(elem->arg);
        } while (status == CHAIN_AGAIN);
        if (status == CHAIN_STOP || status == CHAIN_QUIT
            || status == CHAIN_RESET || (status == CHAIN_RESTART && restart)) {
            return status;
        }
        (*count)++;
        // In the default order, the original also reads the next element
        // before the removal. When a deleted callback removes and frees that
        // element too, as ending a recorded game frees the replay, the original
        // reads the freed element, whose callback and links the removal
        // cleared, and the run ends there. This run ends there without the
        // read. A callback that removes elements itself does so before next is
        // read, and runs never nest: only the frame loops start them.
        if (!m_Chain.order.next_first) {
            next = elem->next;
        }
        if (status == CHAIN_REMOVE) {
            ASSERT(m_Chain.next == nullptr);
            m_Chain.next = &next;
            Chain_Remove(elem);
            m_Chain.next = nullptr;
        }
        elem = next;
    }
    return CHAIN_CONTINUE;
}

void Chain_Init(void)
{
    Chain_InitElem(&m_Chain.calc, nullptr, nullptr);
    Chain_InitElem(&m_Chain.draw, nullptr, nullptr);
    memset(&m_Chain.order, 0, sizeof(m_Chain.order));
}

void Chain_SetOrder(const CHAIN_ORDER *const order)
{
    m_Chain.order = *order;
}

void Chain_InitElem(
    CHAIN_ELEM *const elem, CHAIN_STATUS (*const callback)(void *),
    void *const arg)
{
    *elem = (CHAIN_ELEM) { .callback = callback, .arg = arg };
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
    if (m_Chain.next != nullptr && *m_Chain.next == elem) {
        *m_Chain.next = nullptr;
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

CHAIN_RUN Chain_RunCalc(void)
{
    int count;
    CHAIN_STATUS status;
    do {
        status = M_Run(&m_Chain.calc, true, &count);
        Hook_Call(CHAIN_EVENT_CALC_END, nullptr);
    } while (status == CHAIN_RESTART);
    if (status == CHAIN_QUIT || (status == CHAIN_CONTINUE && count == 0)) {
        return CHAIN_RUN_QUIT;
    }
    return status == CHAIN_RESET ? CHAIN_RUN_RESET : CHAIN_RUN_CONTINUE;
}

void Chain_RunDraw(void)
{
    int count;
    M_Run(&m_Chain.draw, false, &count);
}

void Chain_Shutdown(void)
{
    while (m_Chain.calc.next != nullptr) {
        Chain_Remove(m_Chain.calc.next);
    }
    while (m_Chain.draw.next != nullptr) {
        Chain_Remove(m_Chain.draw.next);
    }
}
