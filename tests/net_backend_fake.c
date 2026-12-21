#include "core/base/memory.h"
#include "core/net/backend.h"

#include <string.h>

#define M_SOCKET_COUNT 8
#define M_LOOPBACK 0x7f000001

typedef struct M_DATAGRAM {
    struct M_DATAGRAM *next;
    NET_ADDRESS from;
    size_t size;
    uint8_t data[];
} M_DATAGRAM;

typedef struct {
    uint16_t port;
    M_DATAGRAM *head;
    M_DATAGRAM *tail;
} M_SOCKET;

static M_SOCKET m_Sockets[M_SOCKET_COUNT];

static M_SOCKET *M_FindPort(const uint16_t port)
{
    if (port == 0) {
        return nullptr;
    }
    for (size_t i = 0; i < M_SOCKET_COUNT; i++) {
        if (m_Sockets[i].port == port) {
            return &m_Sockets[i];
        }
    }
    return nullptr;
}

RESULT NetBackend_Open(intptr_t *const handle, const uint16_t port)
{
    FAIL_IF(port != 0 && M_FindPort(port) != nullptr, "Port is in use");
    for (size_t i = 0; i < M_SOCKET_COUNT; i++) {
        M_SOCKET *const socket = &m_Sockets[i];
        if (socket->port != 0) {
            continue;
        }
        uint16_t chosen = port;
        if (chosen == 0) {
            chosen = 10000;
            while (M_FindPort(chosen) != nullptr) {
                chosen++;
            }
        }
        socket->port = chosen;
        *handle = (intptr_t)socket;
        return OK;
    }
    return FAIL("No free socket");
}

uint16_t NetBackend_GetPort(const intptr_t handle)
{
    return ((M_SOCKET *)handle)->port;
}

RESULT NetBackend_Resolve(
    const char *const host, const uint16_t port, NET_ADDRESS *const out)
{
    FAIL_IF(
        strcmp(host, "127.0.0.1") != 0 && strcmp(host, "localhost") != 0,
        "Not a loopback host");
    *out = (NET_ADDRESS) { M_LOOPBACK, port };
    return OK;
}

RESULT NetBackend_SendTo(
    const intptr_t handle, const NET_ADDRESS to, const void *const data,
    const size_t size)
{
    M_SOCKET *const target = M_FindPort(to.port);
    if (to.ip != M_LOOPBACK || target == nullptr) {
        return OK;
    }
    const M_SOCKET *const socket = (M_SOCKET *)handle;
    M_DATAGRAM *const packet = Mem_AllocZ(sizeof(M_DATAGRAM) + size);
    packet->from = (NET_ADDRESS) { M_LOOPBACK, socket->port };
    packet->size = size;
    memcpy(packet->data, data, size);
    if (target->tail == nullptr) {
        target->head = packet;
    } else {
        target->tail->next = packet;
    }
    target->tail = packet;
    return OK;
}

RESULT NetBackend_ReceiveFrom(
    const intptr_t handle, void *const data, const size_t capacity,
    size_t *const size, NET_ADDRESS *const from)
{
    *size = 0;
    *from = (NET_ADDRESS) {};
    M_SOCKET *const socket = (M_SOCKET *)handle;
    M_DATAGRAM *const packet = socket->head;
    if (packet == nullptr) {
        return OK;
    }
    *size = packet->size < capacity ? packet->size : capacity;
    *from = packet->from;
    memcpy(data, packet->data, *size);
    socket->head = packet->next;
    if (socket->head == nullptr) {
        socket->tail = nullptr;
    }
    Mem_Free(packet);
    return OK;
}

void NetBackend_Close(const intptr_t handle)
{
    M_SOCKET *const socket = (M_SOCKET *)handle;
    while (socket->head != nullptr) {
        M_DATAGRAM *const packet = socket->head;
        socket->head = packet->next;
        Mem_Free(packet);
    }
    memset(socket, 0, sizeof(M_SOCKET));
}
