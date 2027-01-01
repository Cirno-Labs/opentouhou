#include "midi/system_backend.h"

#include <dlfcn.h>
#include <stddef.h>
#include <string.h>

// Sends through the ALSA sequencer, loaded with dlopen so that the game
// runs without libasound. Each message is scheduled in real time on a queue
// of our own, so the sequencer plays it at its stamp. The declarations
// below follow alsa/seq.h, alsa/seq_event.h and alsa/seq_midi_event.h.

typedef struct snd_seq snd_seq_t;
typedef struct snd_seq_client_info snd_seq_client_info_t;
typedef struct snd_seq_port_info snd_seq_port_info_t;
typedef struct snd_seq_queue_status snd_seq_queue_status_t;
typedef struct snd_midi_event snd_midi_event_t;

typedef struct {
    uint32_t tv_sec;
    uint32_t tv_nsec;
} M_REAL_TIME;

typedef struct {
    uint8_t client;
    uint8_t port;
} M_ADDRESS;

typedef struct {
    uint8_t type;
    uint8_t flags;
    uint8_t tag;
    uint8_t queue;
    M_REAL_TIME time;
    M_ADDRESS source;
    M_ADDRESS dest;
    // Holds the event's data, whose union in alsa/seq_event.h takes 12
    // bytes.
    uint32_t data[3];
} M_EVENT;

static_assert(sizeof(M_EVENT) == 28);

#define M_OPEN_OUTPUT 1
#define M_CAP_READ (1 << 0)
#define M_CAP_WRITE (1 << 1)
#define M_CAP_SUBS_READ (1 << 5)
#define M_CAP_SUBS_WRITE (1 << 6)
#define M_TYPE_MIDI_GENERIC (1 << 1)
#define M_TYPE_APPLICATION (1 << 20)
#define M_EVENT_START 30
#define M_TIME_STAMP_REAL 1
#define M_TIME_MASK 3
#define M_ADDRESS_SUBSCRIBERS 254
#define M_ADDRESS_UNKNOWN 253
#define M_CLIENT_SYSTEM 0
#define M_CLIENT_THROUGH 14

// Is the longest SysEx message that the encoder takes in one event.
#define M_ENCODE_BUFFER 512

typedef struct {
    int (*open)(snd_seq_t **, const char *, int, int);
    int (*close)(snd_seq_t *);
    int (*set_client_name)(snd_seq_t *, const char *);
    int (*create_simple_port)(snd_seq_t *, const char *, unsigned, unsigned);
    int (*alloc_queue)(snd_seq_t *);
    int (*control_queue)(snd_seq_t *, int, int, int, M_EVENT *);
    int (*connect_to)(snd_seq_t *, int, int, int);
    int (*event_output)(snd_seq_t *, M_EVENT *);
    int (*drain_output)(snd_seq_t *);
    int (*client_info_malloc)(snd_seq_client_info_t **);
    void (*client_info_free)(snd_seq_client_info_t *);
    void (*client_info_set_client)(snd_seq_client_info_t *, int);
    int (*client_info_get_client)(const snd_seq_client_info_t *);
    const char *(*client_info_get_name)(snd_seq_client_info_t *);
    int (*query_next_client)(snd_seq_t *, snd_seq_client_info_t *);
    int (*port_info_malloc)(snd_seq_port_info_t **);
    void (*port_info_free)(snd_seq_port_info_t *);
    void (*port_info_set_client)(snd_seq_port_info_t *, int);
    void (*port_info_set_port)(snd_seq_port_info_t *, int);
    int (*port_info_get_port)(const snd_seq_port_info_t *);
    unsigned (*port_info_get_capability)(const snd_seq_port_info_t *);
    const char *(*port_info_get_name)(const snd_seq_port_info_t *);
    int (*query_next_port)(snd_seq_t *, snd_seq_port_info_t *);
    int (*queue_status_malloc)(snd_seq_queue_status_t **);
    void (*queue_status_free)(snd_seq_queue_status_t *);
    int (*get_queue_status)(snd_seq_t *, int, snd_seq_queue_status_t *);
    const M_REAL_TIME *(*queue_status_get_real_time)(
        const snd_seq_queue_status_t *);
    int (*midi_event_new)(size_t, snd_midi_event_t **);
    void (*midi_event_free)(snd_midi_event_t *);
    void (*midi_event_reset_encode)(snd_midi_event_t *);
    long (*midi_event_encode)(
        snd_midi_event_t *, const unsigned char *, long, M_EVENT *);
} M_ASOUND;

// Pairs a field of M_ASOUND with the name of its function in libasound.
typedef struct {
    size_t offset;
    const char *name;
} M_SYMBOL;

#define M_SYMBOL_OF(field_, name_) { offsetof(M_ASOUND, field_), (name_) }

static const M_SYMBOL m_Symbols[] = {
    M_SYMBOL_OF(open, "snd_seq_open"),
    M_SYMBOL_OF(close, "snd_seq_close"),
    M_SYMBOL_OF(set_client_name, "snd_seq_set_client_name"),
    M_SYMBOL_OF(create_simple_port, "snd_seq_create_simple_port"),
    M_SYMBOL_OF(alloc_queue, "snd_seq_alloc_queue"),
    M_SYMBOL_OF(control_queue, "snd_seq_control_queue"),
    M_SYMBOL_OF(connect_to, "snd_seq_connect_to"),
    M_SYMBOL_OF(event_output, "snd_seq_event_output"),
    M_SYMBOL_OF(drain_output, "snd_seq_drain_output"),
    M_SYMBOL_OF(client_info_malloc, "snd_seq_client_info_malloc"),
    M_SYMBOL_OF(client_info_free, "snd_seq_client_info_free"),
    M_SYMBOL_OF(client_info_set_client, "snd_seq_client_info_set_client"),
    M_SYMBOL_OF(client_info_get_client, "snd_seq_client_info_get_client"),
    M_SYMBOL_OF(client_info_get_name, "snd_seq_client_info_get_name"),
    M_SYMBOL_OF(query_next_client, "snd_seq_query_next_client"),
    M_SYMBOL_OF(port_info_malloc, "snd_seq_port_info_malloc"),
    M_SYMBOL_OF(port_info_free, "snd_seq_port_info_free"),
    M_SYMBOL_OF(port_info_set_client, "snd_seq_port_info_set_client"),
    M_SYMBOL_OF(port_info_set_port, "snd_seq_port_info_set_port"),
    M_SYMBOL_OF(port_info_get_port, "snd_seq_port_info_get_port"),
    M_SYMBOL_OF(port_info_get_capability, "snd_seq_port_info_get_capability"),
    M_SYMBOL_OF(port_info_get_name, "snd_seq_port_info_get_name"),
    M_SYMBOL_OF(query_next_port, "snd_seq_query_next_port"),
    M_SYMBOL_OF(queue_status_malloc, "snd_seq_queue_status_malloc"),
    M_SYMBOL_OF(queue_status_free, "snd_seq_queue_status_free"),
    M_SYMBOL_OF(get_queue_status, "snd_seq_get_queue_status"),
    M_SYMBOL_OF(
        queue_status_get_real_time, "snd_seq_queue_status_get_real_time"),
    M_SYMBOL_OF(midi_event_new, "snd_midi_event_new"),
    M_SYMBOL_OF(midi_event_free, "snd_midi_event_free"),
    M_SYMBOL_OF(midi_event_reset_encode, "snd_midi_event_reset_encode"),
    M_SYMBOL_OF(midi_event_encode, "snd_midi_event_encode"),
};

struct MIDI_SYSTEM_BACKEND {
    const ALLOCATOR *allocator;
    void *library;
    M_ASOUND asound;
    snd_seq_t *seq;
    snd_seq_queue_status_t *status;
    snd_midi_event_t *encoder;
    int port;
    int queue;
};

// Is a port of another client that can take our messages.
typedef struct {
    int client;
    int port;
} M_TARGET;

static RESULT M_LoadLibrary(MIDI_SYSTEM_BACKEND *const backend)
{
    backend->library = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
    FAIL_IF(
        backend->library == nullptr, "Cannot load libasound: %s", dlerror());
    for (size_t i = 0; i < ARRAY_SIZE(m_Symbols); i++) {
        void *const symbol = dlsym(backend->library, m_Symbols[i].name);
        FAIL_IF(symbol == nullptr, "libasound has no %s", m_Symbols[i].name);
        void **const field =
            (void **)((char *)&backend->asound + m_Symbols[i].offset);
        *field = symbol;
    }
    return OK;
}

// Tells whether the port of client is the one that name picks: a port or
// client of that name, or any port but the system's and the through port
// when name is empty.
static bool M_Matches(
    const char *const name, const int client, const char *const client_name,
    const char *const port_name)
{
    if (name[0] != '\0') {
        return strcmp(name, port_name) == 0 || strcmp(name, client_name) == 0;
    }
    return client != M_CLIENT_SYSTEM && client != M_CLIENT_THROUGH;
}

// Finds the port that name picks among the ports that take subscriptions.
static bool M_FindTarget(
    MIDI_SYSTEM_BACKEND *const backend, const char *const name,
    snd_seq_client_info_t *const client_info,
    snd_seq_port_info_t *const port_info, M_TARGET *const out)
{
    const M_ASOUND *const asound = &backend->asound;
    const unsigned wanted = M_CAP_WRITE | M_CAP_SUBS_WRITE;
    asound->client_info_set_client(client_info, -1);
    while (asound->query_next_client(backend->seq, client_info) >= 0) {
        const int client = asound->client_info_get_client(client_info);
        const char *const client_name =
            asound->client_info_get_name(client_info);
        asound->port_info_set_client(port_info, client);
        asound->port_info_set_port(port_info, -1);
        while (asound->query_next_port(backend->seq, port_info) >= 0) {
            const unsigned caps = asound->port_info_get_capability(port_info);
            const char *const port_name = asound->port_info_get_name(port_info);
            if ((caps & wanted) == wanted
                && M_Matches(name, client, client_name, port_name)) {
                out->client = client;
                out->port = asound->port_info_get_port(port_info);
                return true;
            }
        }
    }
    return false;
}

static RESULT M_Connect(
    MIDI_SYSTEM_BACKEND *const backend, const char *const name)
{
    const M_ASOUND *const asound = &backend->asound;
    snd_seq_client_info_t *client_info = nullptr;
    snd_seq_port_info_t *port_info = nullptr;
    M_TARGET target = {};
    bool found = false;
    if (asound->client_info_malloc(&client_info) >= 0
        && asound->port_info_malloc(&port_info) >= 0) {
        found = M_FindTarget(backend, name, client_info, port_info, &target);
    }
    asound->port_info_free(port_info);
    asound->client_info_free(client_info);
    FAIL_IF(!found, "No ALSA MIDI out port named \"%s\"", name);
    const int connected = asound->connect_to(
        backend->seq, backend->port, target.client, target.port);
    FAIL_IF(
        connected < 0, "Cannot connect to ALSA MIDI port %d:%d", target.client,
        target.port);
    return OK;
}

static RESULT M_OpenSequencer(
    MIDI_SYSTEM_BACKEND *const backend, const char *const port)
{
    const M_ASOUND *const asound = &backend->asound;
    const unsigned caps = M_CAP_READ | M_CAP_SUBS_READ;
    const unsigned type = M_TYPE_MIDI_GENERIC | M_TYPE_APPLICATION;
    const int opened = asound->open(&backend->seq, "default", M_OPEN_OUTPUT, 0);
    FAIL_IF(opened < 0, "Cannot open the ALSA sequencer");
    asound->set_client_name(backend->seq, "OpenTouhou");
    backend->port =
        asound->create_simple_port(backend->seq, "MIDI out", caps, type);
    FAIL_IF(backend->port < 0, "Cannot create an ALSA MIDI port");
    MUST(M_Connect(backend, port));
    backend->queue = asound->alloc_queue(backend->seq);
    FAIL_IF(backend->queue < 0, "Cannot allocate an ALSA queue");
    const int status = asound->queue_status_malloc(&backend->status);
    FAIL_IF(status < 0, "Out of memory for ALSA MIDI out");
    const int encoder =
        asound->midi_event_new(M_ENCODE_BUFFER, &backend->encoder);
    FAIL_IF(encoder < 0, "Out of memory for ALSA MIDI out");
    asound->control_queue(
        backend->seq, backend->queue, M_EVENT_START, 0, nullptr);
    asound->drain_output(backend->seq);
    return OK;
}

RESULT MidiSystemBackend_Open(
    const char *const port, const ALLOCATOR *const allocator,
    MIDI_SYSTEM_BACKEND **const out)
{
    *out = nullptr;
    MIDI_SYSTEM_BACKEND *const backend =
        Allocator_AllocZ(allocator, sizeof(*backend));
    FAIL_IF(backend == nullptr, "Out of memory for ALSA MIDI out");
    backend->allocator = allocator;
    RESULT result = M_LoadLibrary(backend);
    if (IS_OK(result)) {
        result = M_OpenSequencer(backend, port);
    }
    if (!IS_OK(result)) {
        MidiSystemBackend_Close(backend);
        return result;
    }
    *out = backend;
    return OK;
}

double MidiSystemBackend_GetTime(MIDI_SYSTEM_BACKEND *const backend)
{
    const M_ASOUND *const asound = &backend->asound;
    const int got =
        asound->get_queue_status(backend->seq, backend->queue, backend->status);
    if (got < 0) {
        return 0.0;
    }
    const M_REAL_TIME *const time =
        asound->queue_status_get_real_time(backend->status);
    return time->tv_sec + time->tv_nsec / 1e9;
}

void MidiSystemBackend_Send(
    MIDI_SYSTEM_BACKEND *const backend, const uint8_t *const data,
    const uint32_t size, const double at)
{
    const M_ASOUND *const asound = &backend->asound;
    M_EVENT event = {};
    asound->midi_event_reset_encode(backend->encoder);
    asound->midi_event_encode(backend->encoder, data, size, &event);
    if (event.type == 0) {
        return;
    }
    const double seconds = at < 0.0 ? 0.0 : at;
    event.flags = (uint8_t)((event.flags & ~M_TIME_MASK) | M_TIME_STAMP_REAL);
    event.time.tv_sec = (uint32_t)seconds;
    event.time.tv_nsec = (uint32_t)((seconds - event.time.tv_sec) * 1e9);
    event.queue = (uint8_t)backend->queue;
    event.source.port = (uint8_t)backend->port;
    event.dest.client = M_ADDRESS_SUBSCRIBERS;
    event.dest.port = M_ADDRESS_UNKNOWN;
    asound->event_output(backend->seq, &event);
    asound->drain_output(backend->seq);
}

void MidiSystemBackend_Close(MIDI_SYSTEM_BACKEND *const backend)
{
    if (backend == nullptr) {
        return;
    }
    const M_ASOUND *const asound = &backend->asound;
    if (backend->encoder != nullptr) {
        asound->midi_event_free(backend->encoder);
    }
    if (backend->status != nullptr) {
        asound->queue_status_free(backend->status);
    }
    if (backend->seq != nullptr) {
        asound->close(backend->seq);
    }
    if (backend->library != nullptr) {
        dlclose(backend->library);
    }
    Allocator_Free(backend->allocator, backend, sizeof(*backend));
}
