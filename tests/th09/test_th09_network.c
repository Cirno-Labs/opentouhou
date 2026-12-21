#include "tests/test.h"
#include "th09/bullet_pool.h"
#include "th09/network.h"
#include "th09/session.h"

#include "core/args.h"
#include "core/net.h"

#include <string.h>

// The other side, played by the test on a socket of its own.
static UDP_SOCKET *m_Other;
// The port that M_Host hosts on.
static uint16_t m_HostPort;

static NETWORK_PACKET M_RoundTrip(const NETWORK_PACKET *const packet)
{
    uint8_t data[NETWORK_PACKET_MAX];
    const size_t size = Network_EncodePacket(packet, data);
    NETWORK_PACKET decoded;
    CHECK(Result_Log(
        Network_DecodePacket(data, size, &decoded), LOG_LEVEL_ERROR));
    return decoded;
}

static void M_SendFrom(
    UDP_SOCKET *const socket, const NETWORK_PACKET *const packet)
{
    uint8_t data[NETWORK_PACKET_MAX];
    const size_t size = Network_EncodePacket(packet, data);
    CHECK(Result_Log(Udp_Send(socket, data, size), LOG_LEVEL_ERROR));
}

static void M_SendOther(const NETWORK_PACKET *const packet)
{
    M_SendFrom(m_Other, packet);
}

static void M_SendInput(const int32_t frame, const uint16_t buttons)
{
    M_SendOther(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_INPUT,
        .frame = frame,
        .count = 1,
        .inputs = { buttons },
    });
}

static void M_Poll(const int32_t polls)
{
    for (int32_t i = 0; i < polls; i++) {
        Network_Poll();
    }
}

// Polls the network until the other side has a packet of type, and returns
// it; the loopback delivers soon, but not within the send. The other side
// answers the sender of the first packet it takes.
static NETWORK_PACKET M_ReceiveOther(const NETWORK_PACKET_TYPE type)
{
    for (int32_t i = 0; i < 100000; i++) {
        Network_Poll();
        uint8_t data[NETWORK_PACKET_MAX];
        size_t size = 0;
        NET_ADDRESS from = {};
        const RESULT received =
            Udp_Receive(m_Other, data, sizeof(data), &size, &from);
        CHECK(Result_Log(received, LOG_LEVEL_ERROR));
        if (size != 0 && !Udp_HasPeer(m_Other)) {
            Udp_SetPeerAddress(m_Other, from);
        }
        NETWORK_PACKET packet;
        if (size != 0
            && Result_Log(
                Network_DecodePacket(data, size, &packet), LOG_LEVEL_ERROR)
            && packet.type == type) {
            return packet;
        }
    }
    CHECK(false);
    return (NETWORK_PACKET) {};
}

// Polls until the network has taken what the other side sent.
static void M_PollUntil(bool (*const done)(void))
{
    for (int32_t i = 0; i < 100000 && !done(); i++) {
        Network_Poll();
    }
    CHECK(done());
}

// Polls until the lockstep can play its next frame with local held here,
// which waits on the other side's input for it, and plays it into buttons.
static void M_StepUntilReady(const uint16_t local, uint16_t *const buttons)
{
    for (int32_t i = 0; i < 100000; i++) {
        if (Network_Step(local, buttons)) {
            return;
        }
        Network_Poll();
    }
    CHECK(false);
}

// Opens the network as a guest of the test's side, with sync low: one
// frame of delay. The guest sends its first HELLO.
static void M_OpenGuest(void)
{
    CHECK(Result_Log(Udp_Open(&m_Other, 0), LOG_LEVEL_ERROR));
    NETWORK_CONFIG config = {
        .port = Udp_GetPort(m_Other),
        .sync = SETTINGS_SYNC_LOW,
        .side = SETTINGS_SIDE_AUTO,
    };
    strcpy(config.host, "127.0.0.1");
    CHECK(Result_Log(Network_Open(&config), LOG_LEVEL_ERROR));
    const NETWORK_PACKET hello = M_ReceiveOther(NETWORK_PACKET_HELLO);
    CHECK_EQ_INT(hello.charge, g_Settings->charges[0]);
}

// Joins the test's side as the guest, which takes P2.
static void M_Join(void)
{
    M_OpenGuest();
    M_SendOther(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_SETUP,
        .seed = 0x1234,
        .sync_frames = 30,
        .side = SIDE_P1,
        .charge = 1,
    });
    M_ReceiveOther(NETWORK_PACKET_READY);
    CHECK(Network_IsReady());
}

// Hosts on a free port, and opens the test's side as a guest that has not
// said HELLO yet.
static void M_Host(void)
{
    UDP_SOCKET *probe = nullptr;
    CHECK(Result_Log(Udp_Open(&probe, 0), LOG_LEVEL_ERROR));
    m_HostPort = Udp_GetPort(probe);
    Udp_Close(probe);
    const NETWORK_CONFIG config = {
        .hosting = true,
        .port = m_HostPort,
        .sync = SETTINGS_SYNC_LOW,
        .side = SETTINGS_SIDE_AUTO,
    };
    CHECK(Result_Log(Network_Open(&config), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Udp_Open(&m_Other, 0), LOG_LEVEL_ERROR));
    const RESULT set = Udp_SetPeer(m_Other, "127.0.0.1", m_HostPort);
    CHECK(Result_Log(set, LOG_LEVEL_ERROR));
}

// Returns whether socket received anything while the network polled.
static bool M_ReceivesAny(UDP_SOCKET *const socket)
{
    for (int32_t i = 0; i < 1000; i++) {
        Network_Poll();
        uint8_t data[NETWORK_PACKET_MAX];
        size_t size = 0;
        NET_ADDRESS from = {};
        const RESULT received =
            Udp_Receive(socket, data, sizeof(data), &size, &from);
        CHECK(Result_Log(received, LOG_LEVEL_ERROR));
        if (size != 0) {
            return true;
        }
    }
    return false;
}

static void M_Leave(void)
{
    Network_Close();
    Udp_Close(m_Other);
    m_Other = nullptr;
}

static bool M_IsFailed(void)
{
    return Network_HasFailed();
}

TEST(packets_decode_as_they_were_encoded)
{
    const NETWORK_PACKET setup = M_RoundTrip(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_SETUP,
        .seed = 0xbeef,
        .sync_frames = 20,
        .side = SIDE_P2,
        .charge = 1,
    });
    CHECK_EQ_INT(setup.seed, 0xbeef);
    CHECK_EQ_INT(setup.sync_frames, 20);
    CHECK_EQ_INT(setup.side, SIDE_P2);
    CHECK_EQ_INT(setup.charge, 1);
    const NETWORK_PACKET input = M_RoundTrip(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_INPUT,
        .frame = 0x01020304,
        .count = 2,
        .inputs = { 0xa1b2, 0x0011 },
    });
    CHECK_EQ_INT(input.frame, 0x01020304);
    CHECK_EQ_INT(input.count, 2);
    CHECK_EQ_INT(input.inputs[0], 0xa1b2);
    CHECK_EQ_INT(input.inputs[1], 0x0011);
    const NETWORK_PACKET check = M_RoundTrip(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_CHECK,
        .frame = 120,
        .checksum = 0xdeadbeef,
    });
    CHECK(check.checksum == 0xdeadbeef);
}

TEST(packets_are_little_endian_field_by_field)
{
    uint8_t data[NETWORK_PACKET_MAX];
    const NETWORK_PACKET packet = {
        .type = NETWORK_PACKET_CHECK,
        .frame = 0x0102,
        .checksum = 0x0a0b0c0d,
    };
    CHECK_EQ_INT((int32_t)Network_EncodePacket(&packet, data), 12);
    const uint8_t expected[] = {
        'o', '9', 1, NETWORK_PACKET_CHECK, 2, 1, 0, 0, 0xd, 0xc, 0xb, 0xa,
    };
    CHECK(memcmp(data, expected, sizeof(expected)) == 0);
}

TEST(packets_that_are_not_ours_fail_to_decode)
{
    NETWORK_PACKET packet;
    const uint8_t foreign[] = { 'x', '9', 1, 0, 0 };
    CHECK(!Result_Log(
        Network_DecodePacket(foreign, sizeof(foreign), &packet),
        LOG_LEVEL_INFO));
    const uint8_t short_input[] = { 'o', '9', 1, NETWORK_PACKET_INPUT, 0 };
    CHECK(!Result_Log(
        Network_DecodePacket(short_input, sizeof(short_input), &packet),
        LOG_LEVEL_INFO));
    // An input packet that claims 9 inputs, one more than any holds.
    uint8_t too_many[9] = { 'o', '9', 1, NETWORK_PACKET_INPUT };
    too_many[8] = 9;
    CHECK(!Result_Log(
        Network_DecodePacket(too_many, sizeof(too_many), &packet),
        LOG_LEVEL_INFO));
}

TEST(packets_at_negative_frames_fail_to_decode)
{
    const NETWORK_PACKET packets[] = {
        { .type = NETWORK_PACKET_INPUT, .frame = -1, .count = 1 },
        { .type = NETWORK_PACKET_CHECK, .frame = INT32_MIN },
    };
    for (size_t i = 0; i < sizeof(packets) / sizeof(packets[0]); i++) {
        uint8_t data[NETWORK_PACKET_MAX];
        const size_t size = Network_EncodePacket(&packets[i], data);
        NETWORK_PACKET packet;
        CHECK(!Result_Log(
            Network_DecodePacket(data, size, &packet), LOG_LEVEL_INFO));
    }
}

TEST(an_empty_host_in_the_ini_hosts)
{
    const SETTINGS_NETPLAY netplay = { .port = 10800, .sync = 2, .side = 2 };
    NETWORK_CONFIG config;
    CHECK(Result_Log(
        Network_GetConfig(&netplay, &(NETWORK_ARGS) {}, &config),
        LOG_LEVEL_ERROR));
    CHECK(config.hosting);
    CHECK_EQ_INT(config.port, 10800);
    CHECK_EQ_INT(config.sync, 2);
}

TEST(host_overrides_the_ini_host)
{
    const SETTINGS_NETPLAY netplay = { .host = "example.org", .port = 4000 };
    NETWORK_CONFIG config;
    const NETWORK_ARGS args = { .host = true };
    CHECK(Result_Log(
        Network_GetConfig(&netplay, &args, &config), LOG_LEVEL_ERROR));
    CHECK(config.hosting);
    CHECK_EQ_INT(config.port, 4000);
}

TEST(join_takes_an_ipv4_address_and_port)
{
    const SETTINGS_NETPLAY netplay = { .port = 10800 };
    NETWORK_CONFIG config;
    const NETWORK_ARGS args = { .join = "192.168.1.20:4100" };
    CHECK(Result_Log(
        Network_GetConfig(&netplay, &args, &config), LOG_LEVEL_ERROR));
    CHECK(!config.hosting);
    CHECK_EQ_STR(config.host, "192.168.1.20");
    CHECK_EQ_INT(config.port, 4100);
}

TEST(join_takes_a_host_name_with_the_ini_port)
{
    const SETTINGS_NETPLAY netplay = { .host = "old.example", .port = 10801 };
    NETWORK_CONFIG config;
    const NETWORK_ARGS args = { .join = "friend.example.org" };
    CHECK(Result_Log(
        Network_GetConfig(&netplay, &args, &config), LOG_LEVEL_ERROR));
    CHECK(!config.hosting);
    CHECK_EQ_STR(config.host, "friend.example.org");
    CHECK_EQ_INT(config.port, 10801);
}

TEST(join_with_a_bad_port_fails)
{
    const SETTINGS_NETPLAY netplay = { .port = 10800 };
    NETWORK_CONFIG config;
    const char *const bad[] = { "host:", "host:x", "host:0", "host:65536" };
    for (int32_t i = 0; i < 4; i++) {
        const NETWORK_ARGS args = { .join = bad[i] };
        CHECK(!Result_Log(
            Network_GetConfig(&netplay, &args, &config), LOG_LEVEL_INFO));
    }
}

// Parses argv, up to nullptr, against g_NetworkOptions alone.
static RESULT M_ParseOptions(char *argv[])
{
    const ARG_SCHEMA schema = {
        .program = "oth09",
        .tables = &g_NetworkOptions,
        .table_count = 1,
    };
    int argc = 0;
    while (argv[argc] != nullptr) {
        argc++;
    }
    bool help;
    return Args_Parse(&schema, argc, argv, nullptr, &help);
}

TEST(host_and_join_cannot_go_together)
{
    char *host[] = { "oth09", "--host", nullptr };
    CHECK(Result_Log(M_ParseOptions(host), LOG_LEVEL_ERROR));
    CHECK(g_NetworkArgs.host);
    char *join[] = { "oth09", "--join", "friend:10801", nullptr };
    CHECK(Result_Log(M_ParseOptions(join), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(g_NetworkArgs.join, "friend:10801");
    char *both[] = { "oth09", "--host", "--join", "friend", nullptr };
    const RESULT result = M_ParseOptions(both);
    CHECK(!IS_OK(result));
    if (!IS_OK(result)) {
        CHECK_EQ_STR(
            result.message, "oth09: --host cannot go with --join (see --help)");
    }
    Result_Ignore(result);
}

TEST(syncs_wait_as_the_original)
{
    CHECK_EQ_INT(Network_GetSyncFrames(SETTINGS_SYNC_LAN), 60);
    CHECK_EQ_INT(Network_GetSyncFrames(SETTINGS_SYNC_HIGH), 60);
    CHECK_EQ_INT(Network_GetSyncFrames(SETTINGS_SYNC_LOW), 30);
    CHECK_EQ_INT(Network_GetSyncFrames(SETTINGS_SYNC_BAD), 20);
    CHECK_EQ_INT(Network_GetDelay(60), 0);
    CHECK_EQ_INT(Network_GetDelay(30), 1);
    CHECK_EQ_INT(Network_GetDelay(20), 2);
}

TEST(joining_takes_the_hosts_setup_and_the_other_side)
{
    M_Join();
    CHECK_EQ_INT(Network_GetLocalSide(), SIDE_P2);
    CHECK_EQ_INT(Network_GetSeed(), 0x1234);
    CHECK_EQ_INT(Network_GetCharges()[SIDE_P1], 1);
    M_Leave();
}

TEST(inputs_wait_their_delay_and_a_lost_packet_is_recovered)
{
    M_Join();
    Network_Start();
    uint16_t buttons[2] = { 0xffff, 0xffff };
    // Frame 0 is within the delay: nobody's input.
    CHECK(Network_Step(0x10, buttons));
    CHECK_EQ_INT(buttons[SIDE_P1], 0);
    CHECK_EQ_INT(buttons[SIDE_P2], 0);
    const NETWORK_PACKET sent = M_ReceiveOther(NETWORK_PACKET_INPUT);
    CHECK_EQ_INT(sent.frame, 1);
    CHECK_EQ_INT(sent.inputs[0], 0x10);
    // Frame 1 waits for the other side's.
    CHECK(!Network_Step(0x20, buttons));
    // Its packet for frame 1 is lost; the one for frame 2 repeats it.
    M_SendOther(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_INPUT,
        .frame = 2,
        .count = 3,
        .inputs = { 0x2, 0x1, 0 },
    });
    M_StepUntilReady(0x20, buttons);
    CHECK_EQ_INT(buttons[SIDE_P1], 0x1);
    CHECK_EQ_INT(buttons[SIDE_P2], 0x10);
    CHECK(Network_Step(0x30, buttons));
    CHECK_EQ_INT(buttons[SIDE_P1], 0x2);
    CHECK_EQ_INT(buttons[SIDE_P2], 0x20);
    M_Leave();
}

TEST(a_check_that_differs_is_a_desync)
{
    M_Join();
    Network_Start();
    uint16_t buttons[2];
    CHECK(Network_Step(0, buttons));
    const NETWORK_PACKET check = M_ReceiveOther(NETWORK_PACKET_CHECK);
    CHECK_EQ_INT(check.frame, 0);
    CHECK(check.checksum == Network_Checksum());
    M_SendOther(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_CHECK,
        .frame = 0,
        .checksum = check.checksum,
    });
    for (int32_t i = 0; i < 100; i++) {
        Network_Poll();
    }
    CHECK(!Network_HasFailed());
    M_SendOther(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_CHECK,
        .frame = 0,
        .checksum = check.checksum + 1,
    });
    M_PollUntil(M_IsFailed);
    CHECK(!Network_Step(0, buttons));
    M_Leave();
}

TEST(the_other_side_leaving_ends_the_match)
{
    M_Join();
    M_SendOther(&(NETWORK_PACKET) { .type = NETWORK_PACKET_BYE });
    M_PollUntil(M_IsFailed);
    M_Leave();
}

TEST(input_and_ready_before_the_setup_are_ignored)
{
    M_OpenGuest();
    M_SendInput(0, 0x1);
    M_SendOther(&(NETWORK_PACKET) { .type = NETWORK_PACKET_READY });
    M_Poll(100);
    CHECK(!Network_IsReady());
    M_SendOther(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_SETUP,
        .seed = 0x1234,
        .sync_frames = 30,
        .side = SIDE_P1,
    });
    M_PollUntil(Network_IsReady);
    M_Leave();
}

TEST(a_third_party_cannot_take_over_the_host)
{
    M_Host();
    UDP_SOCKET *stranger = nullptr;
    CHECK(Result_Log(Udp_Open(&stranger, 0), LOG_LEVEL_ERROR));
    const RESULT set = Udp_SetPeer(stranger, "127.0.0.1", m_HostPort);
    CHECK(Result_Log(set, LOG_LEVEL_ERROR));
    // Junk and anything but a HELLO leave the host without a guest.
    const RESULT junk = Udp_Send(stranger, "junk", 4);
    CHECK(Result_Log(junk, LOG_LEVEL_ERROR));
    M_SendFrom(stranger, &(NETWORK_PACKET) { .type = NETWORK_PACKET_READY });
    M_SendFrom(stranger, &(NETWORK_PACKET) { .type = NETWORK_PACKET_BYE });
    CHECK(!M_ReceivesAny(stranger));
    CHECK(!Network_IsReady());
    CHECK(!Network_HasFailed());
    // The first HELLO picks the guest; a later one from elsewhere gets no
    // answer and its packets do nothing.
    M_SendOther(&(NETWORK_PACKET) { .type = NETWORK_PACKET_HELLO });
    const NETWORK_PACKET setup = M_ReceiveOther(NETWORK_PACKET_SETUP);
    CHECK_EQ_INT(setup.side, SIDE_P1);
    M_SendFrom(stranger, &(NETWORK_PACKET) { .type = NETWORK_PACKET_HELLO });
    M_SendFrom(stranger, &(NETWORK_PACKET) { .type = NETWORK_PACKET_BYE });
    CHECK(!M_ReceivesAny(stranger));
    CHECK(!Network_HasFailed());
    M_SendOther(&(NETWORK_PACKET) { .type = NETWORK_PACKET_READY });
    M_PollUntil(Network_IsReady);
    Udp_Close(stranger);
    M_Leave();
}

TEST(duplicate_and_reordered_inputs_count_once)
{
    M_Join();
    Network_Start();
    uint16_t buttons[2] = {};
    CHECK(Network_Step(0, buttons));
    M_SendInput(2, 0x2);
    M_SendInput(1, 0x1);
    M_SendInput(2, 0x2);
    M_SendInput(1, 0x1);
    M_StepUntilReady(0, buttons);
    CHECK_EQ_INT(buttons[SIDE_P1], 0x1);
    M_StepUntilReady(0, buttons);
    CHECK_EQ_INT(buttons[SIDE_P1], 0x2);
    // A late copy of a frame already played changes nothing.
    M_SendInput(2, 0x9);
    M_SendInput(3, 0x3);
    M_StepUntilReady(0, buttons);
    CHECK_EQ_INT(buttons[SIDE_P1], 0x3);
    M_Leave();
}

TEST(inputs_too_far_ahead_are_dropped)
{
    M_Join();
    Network_Start();
    uint16_t buttons[2] = {};
    CHECK(Network_Step(0, buttons));
    // Frame 129 shares frame 1's slot.
    M_SendInput(1, 0x1);
    M_SendInput(129, 0x7);
    M_StepUntilReady(0, buttons);
    CHECK_EQ_INT(buttons[SIDE_P1], 0x1);
    M_Leave();
}

TEST(a_silent_other_side_times_out)
{
    M_Join();
    M_Poll(NETWORK_TIMEOUT);
    CHECK(Network_HasFailed());
    M_Leave();
}

TEST(a_host_waits_for_its_guest_without_timing_out)
{
    M_Host();
    M_Poll(NETWORK_TIMEOUT * 2);
    CHECK(!Network_HasFailed());
    M_Leave();
}

TEST(silence_expires_on_the_six_hundredth_poll)
{
    CHECK_EQ_INT(NETWORK_TIMEOUT, 600);
    M_Join();
    M_Poll(NETWORK_TIMEOUT - 1);
    CHECK(!Network_HasFailed());
    Network_Poll();
    CHECK(Network_HasFailed());
    M_Leave();
}

// Joins and plays frame 0, whose check this side sends, and answers it
// with the check of a game state that differs as change makes it.
static void M_DesyncBy(void (*const change)(int32_t delta))
{
    M_Join();
    Network_Start();
    uint16_t buttons[2] = {};
    CHECK(Network_Step(0, buttons));
    change(1);
    const uint32_t checksum = Network_Checksum();
    change(-1);
    M_SendOther(&(NETWORK_PACKET) {
        .type = NETWORK_PACKET_CHECK,
        .frame = 0,
        .checksum = checksum,
    });
    M_PollUntil(M_IsFailed);
    M_Leave();
}

static void M_ChangeScore(const int32_t delta)
{
    SESSION *const session = (SESSION *)g_Session;
    session->sides[SIDE_P2].score.value += (uint32_t)delta;
}

static void M_ChangeBullets(const int32_t delta)
{
    ((BULLET_POOL *)&g_BulletPools[SIDE_P1])->count += delta;
}

TEST(a_score_or_bullet_count_that_differs_is_a_desync)
{
    M_DesyncBy(M_ChangeScore);
    M_DesyncBy(M_ChangeBullets);
}
