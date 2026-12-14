#pragma once

// Plays a match over the network in lockstep, as the original's Network:
// both programs step each frame on both sides' input, a few frames late.
// Our own protocol over UDP; not the original's DirectPlay.

#include "th09/settings.h"
#include "th09/side.h"

#include "core/args.h"
#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Holds the frames of input that each input packet repeats, so that a lost
// packet costs nothing while a later one arrives.
#define NETWORK_REDUNDANCY 8

// Holds the most bytes that a packet takes.
#define NETWORK_PACKET_MAX (4 + 4 + 1 + NETWORK_REDUNDANCY * 2)

// Holds the frames between two checks of the game state.
#define NETWORK_CHECK_PERIOD 60

// Holds the polls without a packet from the other side after which the
// match ends: ten seconds.
#define NETWORK_TIMEOUT 600

typedef enum {
    NETWORK_PACKET_HELLO, // the guest asks to join
    NETWORK_PACKET_SETUP, // the host answers with the match's setup
    NETWORK_PACKET_READY, // the guest has the setup
    NETWORK_PACKET_INPUT, // inputs of frame and the frames before it
    NETWORK_PACKET_CHECK, // the game state's checksum at frame
    NETWORK_PACKET_BYE, // the sender leaves
    NETWORK_PACKET_COUNT,
} NETWORK_PACKET_TYPE;

// Holds a packet decoded. HELLO carries charge; SETUP seed, sync_frames,
// side (the host's) and charge; INPUT frame, count and inputs, newest
// first; CHECK frame and checksum.
typedef struct {
    NETWORK_PACKET_TYPE type;
    uint16_t seed;
    uint8_t sync_frames;
    SIDE_ID side;
    int32_t charge;
    int32_t frame;
    int32_t count;
    uint16_t inputs[NETWORK_REDUNDANCY];
    uint32_t checksum;
} NETWORK_PACKET;

// Holds the command line's network options: --host, and --join with
// HOST[:PORT]. They override [netplay] for this run only.
typedef struct {
    bool host;
    const char *join;
} NETWORK_ARGS;

// Lists --host and --join, which cannot go together, to fill g_NetworkArgs.
extern const ARG_TABLE g_NetworkOptions;

// Holds the values of g_NetworkOptions, which the host fills before init.
extern NETWORK_ARGS g_NetworkArgs;

// Holds what Network_Open plays with: [netplay] with the command line over
// it.
typedef struct {
    bool hosting;
    char host[CONFIG_STRING_SIZE];
    uint16_t port;
    int32_t sync;
    int32_t side;
} NETWORK_CONFIG;

// Puts the command line's args over netplay into *out. Fails on a --join
// whose port is not a number from 1 to 65535.
RESULT Network_GetConfig(
    const SETTINGS_NETPLAY *netplay, const NETWORK_ARGS *args,
    NETWORK_CONFIG *out);

// Returns the sync's frames per second, as the original's IP.txt sets
// them, and the frames that each input waits: 60 / sync_frames - 1.
int32_t Network_GetSyncFrames(int32_t sync);
int32_t Network_GetDelay(int32_t sync_frames);

// Writes packet into out, NETWORK_PACKET_MAX bytes at most, field by field
// in little-endian order, and returns its size.
size_t Network_EncodePacket(const NETWORK_PACKET *packet, uint8_t *out);

// Reads a packet that Network_EncodePacket wrote. Fails on anything else.
RESULT Network_DecodePacket(
    const uint8_t *data, size_t size, NETWORK_PACKET *out);

// Returns whether this build can play over the network at all; the
// browser's cannot.
bool Network_IsAvailable(void);

// Starts hosting or joining as config says. Network_Poll then sets up the
// match with the other side.
RESULT Network_Open(const NETWORK_CONFIG *config);

// Tells the other side and closes the connection. Does nothing when closed.
void Network_Close(void);

// Handles the packets that arrived and sends what the setup needs. Each
// tick calls it while the network is open. The host plays the sender of
// the first valid HELLO and ignores everyone else.
void Network_Poll(void);

bool Network_IsOpen(void);

// Returns whether the setup has been exchanged, so that a match can start.
bool Network_IsReady(void);

// Returns whether the match has failed: a desync, or the other side left
// or stopped answering. The log says which.
bool Network_HasFailed(void);

// Returns the side that this program plays, the seed that the match starts
// with and the charge setting of each side, once ready.
SIDE_ID Network_GetLocalSide(void);
uint16_t Network_GetSeed(void);
const int32_t *Network_GetCharges(void);

// Starts the lockstep at frame 0; its first delay frames have no input.
void Network_Start(void);

// Returns whether the lockstep runs.
bool Network_IsRunning(void);

// Queues the local side's buttons for frame and sends them, with the
// frames before it, to the other side.
void Network_SendInput(int32_t frame, uint16_t buttons);

// Puts both sides' buttons of frame in buttons, indexed by SIDE_P1 and
// SIDE_P2. Returns false while the other side's have not arrived; the game
// then waits that frame.
bool Network_ReceiveInput(int32_t frame, uint16_t *buttons);

// Runs the lockstep for one tick on local, the buttons held here: sends
// them for the frame delay frames ahead, checks the game state each
// NETWORK_CHECK_PERIOD frames and puts this frame's buttons in buttons.
// Returns false when the frame must wait.
bool Network_Step(uint16_t local, uint16_t *buttons);

// Returns the checksum of the game state that the sides compare: the
// random state and, per side, the player's position, lives, charge and
// gauge, the score and the bullets and enemies in play.
uint32_t Network_Checksum(void);
