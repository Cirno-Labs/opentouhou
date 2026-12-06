#pragma once

#include "core/base/result.h"
#include "stg/chain.h"

#include <stddef.h>

// Reaches the head of a chain through the links of a probe element that is
// added at priority 0 and removed again. The head is the only element with
// no predecessor.
static inline const CHAIN_ELEM *ChainProbe_GetHead(
    RESULT (*const add)(CHAIN_ELEM *, int16_t))
{
    CHAIN_ELEM probe;
    Chain_InitElem(&probe, nullptr, nullptr);
    Result_Ignore(add(&probe, 0));
    const CHAIN_ELEM *head = probe.prev;
    while (head->prev != nullptr) {
        head = head->prev;
    }
    Chain_Remove(&probe);
    return head;
}

// Returns the head of the update chain; its next is the first element.
static inline const CHAIN_ELEM *ChainProbe_GetCalc(void)
{
    return ChainProbe_GetHead(Chain_AddCalc);
}

// Returns the head of the draw chain; its next is the first element.
static inline const CHAIN_ELEM *ChainProbe_GetDraw(void)
{
    return ChainProbe_GetHead(Chain_AddDraw);
}
