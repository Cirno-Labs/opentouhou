#include "core/net/udp.h"

#include "core/base/memory.h"
#include "core/net/backend.h"

struct UDP_SOCKET {
    intptr_t handle;
    NET_ADDRESS peer;
    bool has_peer;
};

RESULT Udp_Open(UDP_SOCKET **const socket, const uint16_t port)
{
    *socket = nullptr;
    intptr_t handle = 0;
    MUST(NetBackend_Open(&handle, port), "UDP port %u", port);
    UDP_SOCKET *const opened = Mem_AllocZ(sizeof(UDP_SOCKET));
    opened->handle = handle;
    *socket = opened;
    return OK;
}

uint16_t Udp_GetPort(const UDP_SOCKET *const socket)
{
    return NetBackend_GetPort(socket->handle);
}

void Udp_SetPeerAddress(UDP_SOCKET *const socket, const NET_ADDRESS address)
{
    socket->peer = address;
    socket->has_peer = true;
}

RESULT Udp_SetPeer(
    UDP_SOCKET *const socket, const char *const host, const uint16_t port)
{
    NET_ADDRESS peer = {};
    MUST(NetBackend_Resolve(host, port, &peer), "%s", host);
    Udp_SetPeerAddress(socket, peer);
    return OK;
}

bool Udp_HasPeer(const UDP_SOCKET *const socket)
{
    return socket->has_peer;
}

RESULT Udp_Send(
    UDP_SOCKET *const socket, const void *const data, const size_t size)
{
    FAIL_IF(!socket->has_peer, "the UDP socket has no peer");
    return NetBackend_SendTo(socket->handle, socket->peer, data, size);
}

RESULT Udp_Receive(
    UDP_SOCKET *const socket, void *const data, const size_t capacity,
    size_t *const size, NET_ADDRESS *const from)
{
    *size = 0;
    *from = (NET_ADDRESS) {};
    while (true) {
        size_t received = 0;
        NET_ADDRESS sender = {};
        MUST(NetBackend_ReceiveFrom(
            socket->handle, data, capacity, &received, &sender));
        if (received == 0) {
            return OK;
        }
        const bool from_peer =
            sender.ip == socket->peer.ip && sender.port == socket->peer.port;
        if (!socket->has_peer || from_peer) {
            *size = received;
            *from = sender;
            return OK;
        }
    }
}

void Udp_Close(UDP_SOCKET *const socket)
{
    if (socket == nullptr) {
        return;
    }
    NetBackend_Close(socket->handle);
    Mem_Free(socket);
}
