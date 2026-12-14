// getaddrinfo is POSIX, which strict C23 hides.
#ifndef _WIN32
    #define _POSIX_C_SOURCE 200809L
#endif

#include "core/net/backend.h"

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
#else
    #include <arpa/inet.h>
    #include <errno.h>
    #include <fcntl.h>
    #include <netdb.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <unistd.h>
#endif

#include <string.h>

// The BSD socket calls, which POSIX and Winsock share apart from their
// start, their errors and how they close a socket or stop it blocking.

#ifdef _WIN32
typedef SOCKET M_SOCKET;
    #define M_INVALID_SOCKET INVALID_SOCKET
#else
typedef int M_SOCKET;
    #define M_INVALID_SOCKET (-1)
#endif

#ifdef _WIN32
static bool m_Started;
#endif

static RESULT M_Start(void)
{
#ifdef _WIN32
    if (!m_Started) {
        WSADATA data;
        const int error = WSAStartup(MAKEWORD(2, 2), &data);
        FAIL_IF(error != 0, "WSAStartup failed: %d", error);
        m_Started = true;
    }
#endif
    return OK;
}

static int M_GetError(void)
{
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

static bool M_WouldBlock(const int error)
{
#ifdef _WIN32
    return error == WSAEWOULDBLOCK;
#else
    return error == EAGAIN || error == EWOULDBLOCK;
#endif
}

// Returns whether error reports the ICMP port unreachable of an earlier
// datagram: the peer is not listening yet, which later datagrams retry.
static bool M_WasRefused(const int error)
{
#ifdef _WIN32
    return error == WSAECONNRESET;
#else
    return error == ECONNREFUSED;
#endif
}

static void M_CloseSocket(const M_SOCKET handle)
{
#ifdef _WIN32
    closesocket(handle);
#else
    close(handle);
#endif
}

static bool M_SetNonBlocking(const M_SOCKET handle)
{
#ifdef _WIN32
    u_long on = 1;
    return ioctlsocket(handle, FIONBIO, &on) == 0;
#else
    const int flags = fcntl(handle, F_GETFL, 0);
    return flags >= 0 && fcntl(handle, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

static struct sockaddr_in M_ToSockaddr(const NET_ADDRESS address)
{
    struct sockaddr_in out;
    memset(&out, 0, sizeof(out));
    out.sin_family = AF_INET;
    out.sin_addr.s_addr = htonl(address.ip);
    out.sin_port = htons(address.port);
    return out;
}

RESULT NetBackend_Open(intptr_t *const handle, const uint16_t port)
{
    MUST(M_Start());
    const M_SOCKET opened = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    FAIL_IF(
        opened == M_INVALID_SOCKET, "cannot open a socket: %d", M_GetError());
    const struct sockaddr_in any = M_ToSockaddr((NET_ADDRESS) { 0, port });
    if (bind(opened, (const struct sockaddr *)&any, sizeof(any)) != 0) {
        const int error = M_GetError();
        M_CloseSocket(opened);
        return FAIL("cannot bind the socket: %d", error);
    }
    if (!M_SetNonBlocking(opened)) {
        const int error = M_GetError();
        M_CloseSocket(opened);
        return FAIL("cannot stop the socket blocking: %d", error);
    }
    *handle = (intptr_t)opened;
    return OK;
}

uint16_t NetBackend_GetPort(const intptr_t handle)
{
    struct sockaddr_in bound;
    memset(&bound, 0, sizeof(bound));
    socklen_t size = sizeof(bound);
    const M_SOCKET fd = (M_SOCKET)handle;
    if (getsockname(fd, (struct sockaddr *)&bound, &size) != 0) {
        return 0;
    }
    return ntohs(bound.sin_port);
}

RESULT NetBackend_Resolve(
    const char *const host, const uint16_t port, NET_ADDRESS *const out)
{
    MUST(M_Start());
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    struct addrinfo *found = nullptr;
    const int error = getaddrinfo(host, nullptr, &hints, &found);
    FAIL_IF(error != 0 || found == nullptr, "cannot resolve: %d", error);
    const struct sockaddr_in *const address =
        (const struct sockaddr_in *)found->ai_addr;
    *out = (NET_ADDRESS) { ntohl(address->sin_addr.s_addr), port };
    freeaddrinfo(found);
    return OK;
}

RESULT NetBackend_SendTo(
    const intptr_t handle, const NET_ADDRESS to, const void *const data,
    const size_t size)
{
    const struct sockaddr_in address = M_ToSockaddr(to);
    const M_SOCKET fd = (M_SOCKET)handle;
    const int sent = (int)sendto(
        fd, data, (int)size, 0, (const struct sockaddr *)&address,
        sizeof(address));
    if (sent >= 0) {
        return OK;
    }
    const int error = M_GetError();
    FAIL_IF(
        !M_WouldBlock(error) && !M_WasRefused(error), "cannot send: %d", error);
    return OK;
}

RESULT NetBackend_ReceiveFrom(
    const intptr_t handle, void *const data, const size_t capacity,
    size_t *const size, NET_ADDRESS *const from)
{
    *size = 0;
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    socklen_t address_size = sizeof(address);
    const M_SOCKET fd = (M_SOCKET)handle;
    while (true) {
        const int received = (int)recvfrom(
            fd, data, (int)capacity, 0, (struct sockaddr *)&address,
            &address_size);
        if (received >= 0) {
            *size = (size_t)received;
            *from = (NET_ADDRESS) {
                ntohl(address.sin_addr.s_addr),
                ntohs(address.sin_port),
            };
            return OK;
        }
        const int error = M_GetError();
        if (M_WouldBlock(error)) {
            return OK;
        }
        FAIL_IF(!M_WasRefused(error), "cannot receive: %d", error);
    }
}

void NetBackend_Close(const intptr_t handle)
{
    M_CloseSocket((M_SOCKET)handle);
}
