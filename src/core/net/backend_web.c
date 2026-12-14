#include "core/net/backend.h"

// The browser has no UDP sockets, so every call fails or does nothing.

RESULT NetBackend_Open(intptr_t *const handle, const uint16_t port)
{
    *handle = 0;
    return FAIL("UDP is not available in the browser");
}

uint16_t NetBackend_GetPort(const intptr_t handle)
{
    return 0;
}

RESULT NetBackend_Resolve(
    const char *const host, const uint16_t port, NET_ADDRESS *const out)
{
    *out = (NET_ADDRESS) {};
    return FAIL("UDP is not available in the browser");
}

RESULT NetBackend_SendTo(
    const intptr_t handle, const NET_ADDRESS to, const void *const data,
    const size_t size)
{
    return FAIL("UDP is not available in the browser");
}

RESULT NetBackend_ReceiveFrom(
    const intptr_t handle, void *const data, const size_t capacity,
    size_t *const size, NET_ADDRESS *const from)
{
    *size = 0;
    return FAIL("UDP is not available in the browser");
}

void NetBackend_Close(const intptr_t handle)
{
}
