#include "core/base/utils.h"
#include "midi/system_backend.h"

#include <emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>
#include <string.h>

// Sends through Web MIDI, which plays each message at its timestamp, so a
// throttled tab does not delay it. Web MIDI exists only on the page's main
// thread and the audio renders on a worker, so each message is proxied to
// the main thread. Stamps count from the epoch, as the two threads'
// performance.now() start at different times.

struct MIDI_SYSTEM_BACKEND {
    const ALLOCATOR *allocator;
};

// Asks the browser for MIDI access and picks the output named port, or the
// first one when port is empty. Access arrives later; messages sent before
// then wait for it.
EM_JS(bool, M_Request, (const char *port), {
    if (!navigator.requestMIDIAccess) {
        return false;
    }
    const name = UTF8ToString(port);
    const midi = { output : null, waiting : [], bytes : [] };
    midi.send = (data, at) =>
    {
        const time = at * 1000 - performance.timeOrigin;
        if (midi.output) {
            midi.output.send(data, time);
        } else if (midi.waiting) {
            midi.waiting.push([ data, time ]);
        }
    };
    Module['opentouhouMidi'] = midi;
    navigator.requestMIDIAccess({ sysex: true }).then((access) => {
        for (const output of access.outputs.values()) {
            if (name.length === 0 || output.name === name) {
                midi.output = output;
                break;
            }
        }
        if (!midi.output) {
            console.warn("No MIDI out port named " + JSON.stringify(name));
        }
        for (const [data, time] of midi.waiting) {
            midi.output?.send(data, time);
        }
        midi.waiting = null;
    }, (error) => {
        console.warn("No MIDI access: " + error);
        midi.waiting = null;
    });
    return true;
})

EM_JS(double, M_Now, (), {
    return (performance.timeOrigin + performance.now()) / 1000;
})

RESULT MidiSystemBackend_Open(
    const char *const port, const ALLOCATOR *const allocator,
    MIDI_SYSTEM_BACKEND **const out)
{
    *out = nullptr;
    FAIL_IF(!M_Request(port), "This browser has no Web MIDI");
    MIDI_SYSTEM_BACKEND *const backend =
        Allocator_AllocZ(allocator, sizeof(*backend));
    FAIL_IF(backend == nullptr, "Out of memory for Web MIDI out");
    backend->allocator = allocator;
    *out = backend;
    return OK;
}

double MidiSystemBackend_GetTime(MIDI_SYSTEM_BACKEND *const)
{
    return M_Now();
}

EM_JS(void, M_SendOnMain, (const uint8_t *data, uint32_t size, double at), {
    Module['opentouhouMidi'].send(HEAPU8.slice(data, data + size), at);
})

// Is one message on its way to the main thread.
typedef struct {
    const ALLOCATOR *allocator;
    double at;
    uint32_t size;
    uint8_t data[];
} M_MESSAGE;

// Sends message on the main thread and releases it.
static void M_Deliver(void *const user)
{
    M_MESSAGE *const message = user;
    M_SendOnMain(message->data, message->size, message->at);
    const size_t size = sizeof(*message) + message->size;
    Allocator_Free(message->allocator, message, size);
}

void MidiSystemBackend_Send(
    MIDI_SYSTEM_BACKEND *const backend, const uint8_t *const data,
    const uint32_t size, const double at)
{
    const size_t bytes = sizeof(M_MESSAGE) + size;
    M_MESSAGE *const message = Allocator_Alloc(backend->allocator, bytes);
    if (message == nullptr) {
        return;
    }
    message->allocator = backend->allocator;
    message->at = at;
    message->size = size;
    memcpy(message->data, data, size);
    em_proxying_queue *const queue = emscripten_proxy_get_system_queue();
    const pthread_t main = emscripten_main_runtime_thread_id();
    if (!emscripten_proxy_async(queue, main, M_Deliver, message)) {
        Allocator_Free(backend->allocator, message, bytes);
    }
}

void MidiSystemBackend_Close(MIDI_SYSTEM_BACKEND *const backend)
{
    if (backend == nullptr) {
        return;
    }
    Allocator_Free(backend->allocator, backend, sizeof(*backend));
}
