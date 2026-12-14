#include "tests/test.h"

#include "core/net.h"

#include <string.h>

// Opens two sockets on free loopback ports: host waits for a peer, guest
// sends to host.
static void M_OpenPair(UDP_SOCKET **const host, UDP_SOCKET **const guest)
{
    CHECK(Result_Log(Udp_Open(host, 0), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Udp_Open(guest, 0), LOG_LEVEL_ERROR));
    CHECK(Udp_GetPort(*host) != 0);
    const RESULT set = Udp_SetPeer(*guest, "127.0.0.1", Udp_GetPort(*host));
    CHECK(Result_Log(set, LOG_LEVEL_ERROR));
}

// Receives into data until a datagram comes, polling a bounded number of
// times, as loopback delivers at once but not within the send call. Puts
// its sender in *from.
static size_t M_ReceiveSoon(
    UDP_SOCKET *const socket, void *const data, const size_t capacity,
    NET_ADDRESS *const from)
{
    size_t size = 0;
    for (int32_t i = 0; i < 100000 && size == 0; i++) {
        const RESULT received =
            Udp_Receive(socket, data, capacity, &size, from);
        CHECK(Result_Log(received, LOG_LEVEL_ERROR));
    }
    return size;
}

TEST(nothing_waiting_receives_zero_bytes)
{
    UDP_SOCKET *socket = nullptr;
    CHECK(Result_Log(Udp_Open(&socket, 0), LOG_LEVEL_ERROR));
    char data[8];
    size_t size = 1;
    NET_ADDRESS from = {};
    const RESULT received =
        Udp_Receive(socket, data, sizeof(data), &size, &from);
    CHECK(Result_Log(received, LOG_LEVEL_ERROR));
    CHECK_EQ_INT((int32_t)size, 0);
    CHECK(!Udp_HasPeer(socket));
    Udp_Close(socket);
}

TEST(sending_without_a_peer_fails)
{
    UDP_SOCKET *socket = nullptr;
    CHECK(Result_Log(Udp_Open(&socket, 0), LOG_LEVEL_ERROR));
    CHECK(!Result_Log(Udp_Send(socket, "x", 1), LOG_LEVEL_INFO));
    Udp_Close(socket);
}

TEST(the_host_answers_the_sender_that_it_sets_as_its_peer)
{
    UDP_SOCKET *host = nullptr;
    UDP_SOCKET *guest = nullptr;
    M_OpenPair(&host, &guest);
    CHECK(Result_Log(Udp_Send(guest, "hello", 5), LOG_LEVEL_ERROR));
    char data[16] = {};
    NET_ADDRESS from = {};
    CHECK_EQ_INT((int32_t)M_ReceiveSoon(host, data, sizeof(data), &from), 5);
    CHECK(memcmp(data, "hello", 5) == 0);
    CHECK_EQ_INT(from.port, Udp_GetPort(guest));
    CHECK(!Udp_HasPeer(host));
    Udp_SetPeerAddress(host, from);
    CHECK(Udp_HasPeer(host));
    CHECK(Result_Log(Udp_Send(host, "hi", 2), LOG_LEVEL_ERROR));
    memset(data, 0, sizeof(data));
    CHECK_EQ_INT((int32_t)M_ReceiveSoon(guest, data, sizeof(data), &from), 2);
    CHECK(memcmp(data, "hi", 2) == 0);
    Udp_Close(guest);
    Udp_Close(host);
}

TEST(datagrams_from_another_address_than_the_peer_are_dropped)
{
    UDP_SOCKET *host = nullptr;
    UDP_SOCKET *guest = nullptr;
    M_OpenPair(&host, &guest);
    UDP_SOCKET *stranger = nullptr;
    CHECK(Result_Log(Udp_Open(&stranger, 0), LOG_LEVEL_ERROR));
    const uint16_t port = Udp_GetPort(host);
    CHECK(
        Result_Log(Udp_SetPeer(stranger, "localhost", port), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Udp_Send(guest, "a", 1), LOG_LEVEL_ERROR));
    char data[4] = {};
    NET_ADDRESS from = {};
    CHECK_EQ_INT((int32_t)M_ReceiveSoon(host, data, sizeof(data), &from), 1);
    Udp_SetPeerAddress(host, from);
    CHECK(Result_Log(Udp_Send(stranger, "b", 1), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Udp_Send(guest, "c", 1), LOG_LEVEL_ERROR));
    CHECK_EQ_INT((int32_t)M_ReceiveSoon(host, data, sizeof(data), &from), 1);
    CHECK(data[0] == 'c');
    Udp_Close(stranger);
    Udp_Close(guest);
    Udp_Close(host);
}

TEST(an_unknown_host_name_fails_to_resolve)
{
    UDP_SOCKET *socket = nullptr;
    CHECK(Result_Log(Udp_Open(&socket, 0), LOG_LEVEL_ERROR));
    const RESULT set = Udp_SetPeer(socket, "no-such-host.invalid", 1);
    CHECK(!Result_Log(set, LOG_LEVEL_INFO));
    CHECK(!Udp_HasPeer(socket));
    Udp_Close(socket);
}
