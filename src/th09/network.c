#include "th09/network.h"

#include "th09/bullet_pool.h"
#include "th09/enemy.h"
#include "th09/player.h"
#include "th09/session.h"

#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/hash/crc32.h"
#include "core/net.h"
#include "stg/random.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_MAGIC_0 'o'
#define M_MAGIC_1 '9'
#define M_VERSION 1
#define M_HELLO_PERIOD 30
// Holds the frames of input kept per side; the sides run at most the
// delay and the redundancy apart.
#define M_FRAMES 128
// Holds the checks kept per side: 16 seconds of them, so that a stall
// does not drop one before the other side's arrives.
#define M_CHECKS 16

typedef struct {
    int32_t frame; // -1 while empty
    uint32_t checksum;
} M_CHECK;

typedef struct {
    UDP_SOCKET *socket;
    bool hosting;
    // The setup has been exchanged: the host has sent it, or the guest
    // has taken it. Only then do READY and INPUT count.
    bool set_up;
    bool ready;
    bool running;
    bool failed;
    SIDE_ID local;
    int32_t wish; // a SETTINGS_SIDE
    uint16_t seed;
    uint8_t sync_frames;
    int32_t charges[2];
    int32_t polls; // since the last packet from the other side
    int32_t frame; // the lockstep's next frame
    int32_t sent; // the newest frame of local input sent
    // The frame each slot holds, or -1, and its buttons, by side.
    int32_t frames[2][M_FRAMES];
    uint16_t words[2][M_FRAMES];
    M_CHECK own[M_CHECKS];
    M_CHECK other[M_CHECKS];
} M_NETWORK;

static M_NETWORK m_Network;

static const ARG_OPTION m_Options[] = {
    ARG_FLAG_OF(
        NETWORK_ARGS, "--host", host,
        "host a match over the network on [netplay]'s port"),
    ARG_STRING_OF(
        NETWORK_ARGS, "--join", join, "<host[:port]>",
        "join a match over the network"),
};

static const ARG_RULE m_Rules[] = {
    { ARG_EXCLUSIVE, { "--host", "--join" } },
};

NETWORK_ARGS g_NetworkArgs;

const ARG_TABLE g_NetworkOptions =
    ARG_TABLE_OF(m_Options, &g_NetworkArgs, ARG_RULES(m_Rules));

// Packets

static void M_PutU16(uint8_t *const out, const uint16_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

static void M_PutU32(uint8_t *const out, const uint32_t value)
{
    M_PutU16(out, (uint16_t)value);
    M_PutU16(out + 2, (uint16_t)(value >> 16));
}

static uint16_t M_GetU16(const uint8_t *const data)
{
    return (uint16_t)(data[0] | data[1] << 8);
}

static uint32_t M_GetU32(const uint8_t *const data)
{
    return M_GetU16(data) | (uint32_t)M_GetU16(data + 2) << 16;
}

// Returns the bytes of a packet of type after its header, with count
// inputs.
static size_t M_BodySize(const NETWORK_PACKET_TYPE type, const int32_t count)
{
    switch (type) {
    case NETWORK_PACKET_HELLO:
        return 1;
    case NETWORK_PACKET_SETUP:
        return 5;
    case NETWORK_PACKET_INPUT:
        return 5 + (size_t)count * 2;
    case NETWORK_PACKET_CHECK:
        return 8;
    default:
        return 0;
    }
}

size_t Network_EncodePacket(
    const NETWORK_PACKET *const packet, uint8_t *const out)
{
    out[0] = M_MAGIC_0;
    out[1] = M_MAGIC_1;
    out[2] = M_VERSION;
    out[3] = (uint8_t)packet->type;
    uint8_t *const body = out + 4;
    switch (packet->type) {
    case NETWORK_PACKET_HELLO:
        body[0] = (uint8_t)packet->charge;
        break;
    case NETWORK_PACKET_SETUP:
        M_PutU16(body, packet->seed);
        body[2] = packet->sync_frames;
        body[3] = (uint8_t)packet->side;
        body[4] = (uint8_t)packet->charge;
        break;
    case NETWORK_PACKET_INPUT:
        M_PutU32(body, (uint32_t)packet->frame);
        body[4] = (uint8_t)packet->count;
        for (int32_t i = 0; i < packet->count; i++) {
            M_PutU16(body + 5 + i * 2, packet->inputs[i]);
        }
        break;
    case NETWORK_PACKET_CHECK:
        M_PutU32(body, (uint32_t)packet->frame);
        M_PutU32(body + 4, packet->checksum);
        break;
    default:
        break;
    }
    return 4 + M_BodySize(packet->type, packet->count);
}

RESULT Network_DecodePacket(
    const uint8_t *const data, const size_t size, NETWORK_PACKET *const out)
{
    *out = (NETWORK_PACKET) {};
    FAIL_IF(size < 4, "packet of %zu bytes is too short", size);
    FAIL_IF(
        data[0] != M_MAGIC_0 || data[1] != M_MAGIC_1 || data[2] != M_VERSION,
        "packet is not ours");
    FAIL_IF(data[3] >= NETWORK_PACKET_COUNT, "packet type %u", data[3]);
    out->type = (NETWORK_PACKET_TYPE)data[3];
    const uint8_t *const body = data + 4;
    if (out->type == NETWORK_PACKET_INPUT) {
        FAIL_IF(size < 9, "input packet is too short");
        out->count = body[4];
        FAIL_IF(
            out->count < 1 || out->count > NETWORK_REDUNDANCY,
            "input packet holds %d inputs", out->count);
    }
    FAIL_IF(
        size != 4 + M_BodySize(out->type, out->count),
        "packet type %d has %zu bytes", out->type, size);
    switch (out->type) {
    case NETWORK_PACKET_HELLO:
        out->charge = body[0];
        break;
    case NETWORK_PACKET_SETUP:
        out->seed = M_GetU16(body);
        out->sync_frames = body[2];
        out->side = body[3] == SIDE_P2 ? SIDE_P2 : SIDE_P1;
        out->charge = body[4];
        FAIL_IF(
            out->sync_frames == 0 || out->sync_frames > 60, "setup has sync %u",
            out->sync_frames);
        break;
    case NETWORK_PACKET_INPUT:
        out->frame = (int32_t)M_GetU32(body);
        FAIL_IF(out->frame < 0, "input packet at frame %d", out->frame);
        for (int32_t i = 0; i < out->count; i++) {
            out->inputs[i] = M_GetU16(body + 5 + i * 2);
        }
        break;
    case NETWORK_PACKET_CHECK:
        out->frame = (int32_t)M_GetU32(body);
        out->checksum = M_GetU32(body + 4);
        FAIL_IF(out->frame < 0, "check packet at frame %d", out->frame);
        break;
    default:
        break;
    }
    return OK;
}

// Settings

RESULT Network_GetConfig(
    const SETTINGS_NETPLAY *const netplay, const NETWORK_ARGS *const args,
    NETWORK_CONFIG *const out)
{
    *out = (NETWORK_CONFIG) {
        .port = (uint16_t)netplay->port,
        .sync = netplay->sync,
        .side = netplay->side,
    };
    const char *host = netplay->host;
    if (args->host) {
        host = "";
    } else if (args->join != nullptr) {
        host = args->join;
    }
    snprintf(out->host, sizeof(out->host), "%s", host);
    char *const colon = strrchr(out->host, ':');
    if (args->join != nullptr && colon != nullptr) {
        char *end = nullptr;
        const long port = strtol(colon + 1, &end, 10);
        FAIL_IF(
            colon[1] == '\0' || *end != '\0' || port < 1 || port > 65535,
            "--join %s: the port must be a number from 1 to 65535", args->join);
        out->port = (uint16_t)port;
        *colon = '\0';
    }
    out->hosting = out->host[0] == '\0';
    return OK;
}

int32_t Network_GetSyncFrames(const int32_t sync)
{
    static const int32_t frames[] = { 60, 60, 30, 20 };
    return sync >= 0 && sync < (int32_t)ARRAY_SIZE(frames) ? frames[sync] : 30;
}

int32_t Network_GetDelay(const int32_t sync_frames)
{
    return 60 / sync_frames - 1;
}

// Connection

static void M_Send(const NETWORK_PACKET *const packet)
{
    uint8_t data[NETWORK_PACKET_MAX];
    const size_t size = Network_EncodePacket(packet, data);
    if (Udp_HasPeer(m_Network.socket)) {
        // UDP loses datagrams anyway; the protocol resends what matters.
        Result_Log(Udp_Send(m_Network.socket, data, size), LOG_LEVEL_WARNING);
    }
}

static void M_Fail(const char *const reason)
{
    if (!m_Network.failed) {
        LOG_ERROR("network play: %s", reason);
    }
    m_Network.failed = true;
}

bool Network_IsAvailable(void)
{
    static int32_t available = -1;
    if (available < 0) {
        UDP_SOCKET *socket = nullptr;
        available = Result_Log(Udp_Open(&socket, 0), LOG_LEVEL_INFO) ? 1 : 0;
        Udp_Close(socket);
    }
    return available != 0;
}

RESULT Network_Open(const NETWORK_CONFIG *const config)
{
    Network_Close();
    memset(&m_Network, 0, sizeof(m_Network));
    m_Network.hosting = config->hosting;
    m_Network.wish = config->side;
    m_Network.sync_frames = (uint8_t)Network_GetSyncFrames(config->sync);
    m_Network.local = config->side == SETTINGS_SIDE_2P ? SIDE_P2 : SIDE_P1;
    m_Network.charges[m_Network.local] = g_Settings->charges[0];
    m_Network.seed = g_Random->seed;
    const uint16_t port = config->hosting ? config->port : 0;
    UDP_SOCKET *socket = nullptr;
    MUST(Udp_Open(&socket, port), "network play");
    if (!config->hosting) {
        const RESULT set = Udp_SetPeer(socket, config->host, config->port);
        if (!IS_OK(set)) {
            Udp_Close(socket);
            return Result_Prefix(set, "network play");
        }
    }
    m_Network.socket = socket;
    LOG_INFO(
        "network play: %s %s port %u", config->hosting ? "hosting" : "joining",
        config->host, config->port);
    return OK;
}

void Network_Close(void)
{
    if (m_Network.socket == nullptr) {
        return;
    }
    M_Send(&(NETWORK_PACKET) { .type = NETWORK_PACKET_BYE });
    Udp_Close(m_Network.socket);
    memset(&m_Network, 0, sizeof(m_Network));
}

// Takes the setup as the guest: the other side of the host's.
static void M_TakeSetup(const NETWORK_PACKET *const packet)
{
    const SIDE_ID local = packet->side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    if (!m_Network.ready) {
        if (m_Network.wish != SETTINGS_SIDE_AUTO && local != m_Network.local) {
            LOG_WARNING(
                "network play: the host plays our side; we play the other");
        }
        m_Network.charges[packet->side] = packet->charge;
        m_Network.charges[local] = g_Settings->charges[0];
        m_Network.local = local;
        m_Network.seed = packet->seed;
        m_Network.sync_frames = packet->sync_frames;
        m_Network.set_up = true;
        m_Network.ready = true;
    }
    M_Send(&(NETWORK_PACKET) { .type = NETWORK_PACKET_READY });
}

static void M_TakeInput(const NETWORK_PACKET *const packet)
{
    const SIDE_ID other = m_Network.local == SIDE_P1 ? SIDE_P2 : SIDE_P1;
    for (int32_t i = 0; i < packet->count; i++) {
        const int32_t frame = packet->frame - i;
        if (frame < m_Network.frame) {
            break;
        }
        // Would take the slot of a nearer frame.
        if (frame >= m_Network.frame + M_FRAMES) {
            continue;
        }
        m_Network.frames[other][frame % M_FRAMES] = frame;
        m_Network.words[other][frame % M_FRAMES] = packet->inputs[i];
    }
}

// Compares a check with the other side's of the same frame, once both are
// in.
static void M_CompareChecks(void)
{
    for (int32_t i = 0; i < M_CHECKS; i++) {
        const M_CHECK *const own = &m_Network.own[i];
        for (int32_t j = 0; j < M_CHECKS; j++) {
            const M_CHECK *const other = &m_Network.other[j];
            if (own->frame >= 0 && own->frame == other->frame
                && own->checksum != other->checksum) {
                LOG_ERROR(
                    "network play: desync at frame %d: %08x here, %08x there",
                    own->frame, own->checksum, other->checksum);
                M_Fail("the two games no longer match");
            }
        }
    }
}

static void M_Take(const NETWORK_PACKET *const packet)
{
    switch (packet->type) {
    case NETWORK_PACKET_HELLO:
        if (m_Network.hosting) {
            const SIDE_ID other =
                m_Network.local == SIDE_P1 ? SIDE_P2 : SIDE_P1;
            m_Network.charges[other] = packet->charge;
            m_Network.set_up = true;
            M_Send(&(NETWORK_PACKET) {
                .type = NETWORK_PACKET_SETUP,
                .seed = m_Network.seed,
                .sync_frames = m_Network.sync_frames,
                .side = m_Network.local,
                .charge = m_Network.charges[m_Network.local],
            });
        }
        break;
    case NETWORK_PACKET_SETUP:
        if (!m_Network.hosting) {
            M_TakeSetup(packet);
        }
        break;
    case NETWORK_PACKET_READY:
        m_Network.ready = m_Network.ready || m_Network.set_up;
        break;
    case NETWORK_PACKET_INPUT:
        // Stands for a READY that was lost.
        if (m_Network.set_up) {
            m_Network.ready = true;
            M_TakeInput(packet);
        }
        break;
    case NETWORK_PACKET_CHECK: {
        M_CHECK *const slot =
            &m_Network.other[packet->frame / NETWORK_CHECK_PERIOD % M_CHECKS];
        *slot = (M_CHECK) { packet->frame, packet->checksum };
        M_CompareChecks();
        break;
    }
    case NETWORK_PACKET_BYE:
        M_Fail("the other side left");
        break;
    default:
        break;
    }
}

void Network_Poll(void)
{
    if (m_Network.socket == nullptr) {
        return;
    }
    m_Network.polls++;
    while (true) {
        uint8_t data[NETWORK_PACKET_MAX];
        size_t size = 0;
        NET_ADDRESS from = {};
        const RESULT received =
            Udp_Receive(m_Network.socket, data, sizeof(data), &size, &from);
        // A failed receive is a lost datagram, which UDP allows for.
        if (!Result_Log(received, LOG_LEVEL_WARNING) || size == 0) {
            break;
        }
        NETWORK_PACKET packet;
        const RESULT decoded = Network_DecodePacket(data, size, &packet);
        if (!Result_Log(decoded, LOG_LEVEL_WARNING)) {
            continue;
        }
        // The host plays whoever sends the first valid HELLO.
        if (!Udp_HasPeer(m_Network.socket)) {
            if (packet.type != NETWORK_PACKET_HELLO) {
                continue;
            }
            Udp_SetPeerAddress(m_Network.socket, from);
        }
        m_Network.polls = 0;
        M_Take(&packet);
    }
    if (!m_Network.hosting && !m_Network.ready
        && m_Network.polls % M_HELLO_PERIOD == 1) {
        M_Send(&(NETWORK_PACKET) {
            .type = NETWORK_PACKET_HELLO,
            .charge = g_Settings->charges[0],
        });
    }
    const bool waiting = m_Network.hosting && !m_Network.ready;
    if (!waiting && m_Network.polls >= NETWORK_TIMEOUT) {
        M_Fail("the other side stopped answering");
    }
}

bool Network_IsOpen(void)
{
    return m_Network.socket != nullptr;
}

bool Network_IsReady(void)
{
    return m_Network.ready;
}

bool Network_HasFailed(void)
{
    return m_Network.failed;
}

SIDE_ID Network_GetLocalSide(void)
{
    return m_Network.local;
}

uint16_t Network_GetSeed(void)
{
    return m_Network.seed;
}

const int32_t *Network_GetCharges(void)
{
    return m_Network.charges;
}

// Lockstep

void Network_Start(void)
{
    m_Network.running = true;
    m_Network.frame = 0;
    m_Network.sent = -1;
    for (int32_t side = 0; side < 2; side++) {
        for (int32_t i = 0; i < M_FRAMES; i++) {
            m_Network.frames[side][i] = -1;
        }
    }
    for (int32_t i = 0; i < M_CHECKS; i++) {
        m_Network.own[i].frame = -1;
        m_Network.other[i].frame = -1;
    }
    const int32_t delay = Network_GetDelay(m_Network.sync_frames);
    for (int32_t frame = 0; frame < delay; frame++) {
        for (int32_t side = 0; side < 2; side++) {
            m_Network.frames[side][frame] = frame;
            m_Network.words[side][frame] = 0;
        }
    }
}

bool Network_IsRunning(void)
{
    return m_Network.running;
}

void Network_SendInput(const int32_t frame, const uint16_t buttons)
{
    const SIDE_ID local = m_Network.local;
    if (frame > m_Network.sent) {
        m_Network.frames[local][frame % M_FRAMES] = frame;
        m_Network.words[local][frame % M_FRAMES] = buttons;
        m_Network.sent = frame;
    }
    NETWORK_PACKET packet = {
        .type = NETWORK_PACKET_INPUT,
        .frame = m_Network.sent,
    };
    while (packet.count < NETWORK_REDUNDANCY
           && m_Network.sent - packet.count >= 0) {
        const int32_t slot = (m_Network.sent - packet.count) % M_FRAMES;
        packet.inputs[packet.count++] = m_Network.words[local][slot];
    }
    M_Send(&packet);
}

bool Network_ReceiveInput(const int32_t frame, uint16_t *const buttons)
{
    const int32_t slot = frame % M_FRAMES;
    for (int32_t side = 0; side < 2; side++) {
        if (m_Network.frames[side][slot] != frame) {
            return false;
        }
    }
    buttons[SIDE_P1] = m_Network.words[SIDE_P1][slot];
    buttons[SIDE_P2] = m_Network.words[SIDE_P2][slot];
    return true;
}

bool Network_Step(const uint16_t local, uint16_t *const buttons)
{
    const int32_t frame = m_Network.frame;
    const int32_t delay = Network_GetDelay(m_Network.sync_frames);
    // Sends again while waiting, in case the last packet was lost.
    Network_SendInput(frame + delay, local);
    if (m_Network.failed || !Network_ReceiveInput(frame, buttons)) {
        return false;
    }
    if (frame % NETWORK_CHECK_PERIOD == 0) {
        const M_CHECK check = { frame, Network_Checksum() };
        m_Network.own[frame / NETWORK_CHECK_PERIOD % M_CHECKS] = check;
        M_Send(&(NETWORK_PACKET) {
            .type = NETWORK_PACKET_CHECK,
            .frame = check.frame,
            .checksum = check.checksum,
        });
        M_CompareChecks();
    }
    m_Network.frame++;
    return true;
}

static uint32_t M_Bits(const float value)
{
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

uint32_t Network_Checksum(void)
{
    const uint32_t random[] = {
        g_Random->seed,
        (uint32_t)g_Random->generated,
    };
    uint32_t sum = Crc32_Compute(random, sizeof(random));
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const PLAYER *const player = &g_Players[side];
        const uint32_t state[] = {
            M_Bits(player->pos.x),
            M_Bits(player->pos.y),
            g_Session->sides[side].score.value,
            (uint32_t)player->state.lives,
            M_Bits(player->shots.charge),
            M_Bits(player->shots.gauge),
            (uint32_t)g_BulletPools[side].count,
            (uint32_t)g_EnemyPools[side].active_count,
        };
        sum = Crc32_Update(sum, state, sizeof(state));
    }
    return sum;
}
