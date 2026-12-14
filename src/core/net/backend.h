#pragma once

#include "core/base/result.h"
#include "core/net/udp.h"

#include <stddef.h>
#include <stdint.h>

// Holds the parts of core/net that differ between platforms: the socket
// calls. udp.c keeps the peer and calls through here.

// Opens a non-blocking UDP socket bound to port on every address, or to a
// free port when port is 0, into *handle.
RESULT NetBackend_Open(intptr_t *handle, uint16_t port);

// Returns the port that handle is bound to, or 0 when it cannot tell.
uint16_t NetBackend_GetPort(intptr_t handle);

// Resolves host, a name or an IPv4 address, to its first IPv4 address.
RESULT NetBackend_Resolve(const char *host, uint16_t port, NET_ADDRESS *out);

RESULT NetBackend_SendTo(
    intptr_t handle, NET_ADDRESS to, const void *data, size_t size);

// Takes the next datagram, or sets *size to 0 when none waits.
RESULT NetBackend_ReceiveFrom(
    intptr_t handle, void *data, size_t capacity, size_t *size,
    NET_ADDRESS *from);

void NetBackend_Close(intptr_t handle);
