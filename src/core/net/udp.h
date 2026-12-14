#pragma once

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Sends and receives datagrams over UDP without blocking, to one peer
// that the caller sets. IPv4 only. The web build has no UDP; there
// Udp_Open fails.

typedef struct UDP_SOCKET UDP_SOCKET;

// Holds an IPv4 address and port, both in host byte order.
typedef struct {
    uint32_t ip;
    uint16_t port;
} NET_ADDRESS;

// Opens a socket bound to port on every address, or to a free port when
// port is 0.
RESULT Udp_Open(UDP_SOCKET **socket, uint16_t port);

// Returns the port that socket is bound to.
uint16_t Udp_GetPort(const UDP_SOCKET *socket);

// Sends to host, a name or an IPv4 address, on port from now on. Resolves
// host once, here.
RESULT Udp_SetPeer(UDP_SOCKET *socket, const char *host, uint16_t port);

// Sends to address from now on, as a datagram's sender that Udp_Receive
// gave.
void Udp_SetPeerAddress(UDP_SOCKET *socket, NET_ADDRESS address);

// Returns whether socket has a peer.
bool Udp_HasPeer(const UDP_SOCKET *socket);

// Sends size bytes of data to the peer. Fails without a peer.
RESULT Udp_Send(UDP_SOCKET *socket, const void *data, size_t size);

// Takes the next datagram into data, at most capacity bytes, sets *size
// to its length, or to 0 when none waits, and *from to its sender. With a
// peer, datagrams from other addresses are dropped; without, any is taken.
RESULT Udp_Receive(
    UDP_SOCKET *socket, void *data, size_t capacity, size_t *size,
    NET_ADDRESS *from);

// Closes socket; nullptr is ignored.
void Udp_Close(UDP_SOCKET *socket);
