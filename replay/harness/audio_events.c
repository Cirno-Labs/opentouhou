#include "replay/harness/audio_events.h"

#include "replay/harness/script.h"

#include "core/base/array.h"
#include "core/base/log.h"
#include "core/base/string.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_MAX_FIELDS 3

static const char *const m_Kinds[AUDIO_EVENT_KIND_COUNT] = {
    [AUDIO_EVENT_EFFECT] = "effect",
    [AUDIO_EVENT_EFFECT_STOP] = "effect_stop",
    [AUDIO_EVENT_MUSIC_PLAY] = "play",
    [AUDIO_EVENT_MUSIC_STOP] = "stop",
    [AUDIO_EVENT_MUSIC_FADE] = "fade",
    [AUDIO_EVENT_MUSIC_PAUSE] = "pause",
    [AUDIO_EVENT_MUSIC_RESUME] = "resume",
    [AUDIO_EVENT_MUSIC_FADE_IN] = "fade_in",
    [AUDIO_EVENT_MUSIC_FADE_DOWN] = "fade_down",
    [AUDIO_EVENT_MUSIC_FADE_UP] = "fade_up",
};

static bool M_HasArg(const AUDIO_EVENT_KIND kind)
{
    return kind == AUDIO_EVENT_EFFECT || kind == AUDIO_EVENT_EFFECT_STOP
        || kind == AUDIO_EVENT_MUSIC_FADE || kind == AUDIO_EVENT_MUSIC_FADE_IN
        || kind == AUDIO_EVENT_MUSIC_FADE_DOWN
        || kind == AUDIO_EVENT_MUSIC_FADE_UP;
}

static bool M_ParseI32(const char *const text, int32_t *const out)
{
    char *end;
    errno = 0;
    const long value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || errno != 0 || value < INT32_MIN
        || value > INT32_MAX) {
        return false;
    }
    *out = (int32_t)value;
    return true;
}

static RESULT M_ReadLine(char *const line, AUDIO_EVENT *const out)
{
    char *fields[M_MAX_FIELDS];
    size_t count = 0;
    for (char *field = strtok(line, " \t\r"); field != nullptr;
         field = strtok(nullptr, " \t\r")) {
        FAIL_IF(count == M_MAX_FIELDS, "too many fields");
        fields[count++] = field;
    }
    FAIL_IF(count < 2, "expected FRAME KIND [ARG|TRACK]");
    AUDIO_EVENT event = {};
    FAIL_IF(!Str_ParseU32(fields[0], &event.frame), "bad frame %s", fields[0]);
    int32_t kind = 0;
    while (kind < AUDIO_EVENT_KIND_COUNT
           && strcmp(m_Kinds[kind], fields[1]) != 0) {
        kind++;
    }
    FAIL_IF(kind == AUDIO_EVENT_KIND_COUNT, "unknown kind %s", fields[1]);
    event.kind = (AUDIO_EVENT_KIND)kind;
    if (M_HasArg(event.kind)) {
        FAIL_IF(
            count != 3 || !M_ParseI32(fields[2], &event.arg),
            "%s needs a number", fields[1]);
    } else if (event.kind == AUDIO_EVENT_MUSIC_PLAY && count == 3) {
        FAIL_IF(
            strlen(fields[2]) >= AUDIO_TRACK_SIZE, "track %s is too long",
            fields[2]);
        strcpy(event.track, fields[2]);
    } else {
        FAIL_IF(count != 2, "%s takes no argument", fields[1]);
    }
    *out = event;
    return OK;
}

void AudioEvents_TrackName(const char *const path, char out[AUDIO_TRACK_SIZE])
{
    const char *name = path;
    for (const char *c = path; *c != '\0'; c++) {
        if (*c == '/' || *c == '\\') {
            name = c + 1;
        }
    }
    const char *const dot = strrchr(name, '.');
    size_t length = dot != nullptr ? (size_t)(dot - name) : strlen(name);
    if (length >= AUDIO_TRACK_SIZE) {
        length = AUDIO_TRACK_SIZE - 1;
    }
    for (size_t i = 0; i < length; i++) {
        out[i] = (char)tolower((unsigned char)name[i]);
    }
    out[length] = '\0';
}

// Writes "FRAME KIND [ARG|TRACK]": ARG for an effect, its stop and the fades,
// TRACK for a play that has one.
size_t AudioEvents_Format(
    const AUDIO_EVENT *const event, char *const out, const size_t size)
{
    const char *const kind = m_Kinds[event->kind];
    int length;
    if (M_HasArg(event->kind)) {
        length = snprintf(
            out, size, "%" PRIu32 " %s %" PRId32, event->frame, kind,
            event->arg);
    } else if (event->track[0] != '\0') {
        length = snprintf(
            out, size, "%" PRIu32 " %s %s", event->frame, kind, event->track);
    } else {
        length = snprintf(out, size, "%" PRIu32 " %s", event->frame, kind);
    }
    return (size_t)length < size ? (size_t)length : size - 1;
}

void AudioEvents_Write(
    WRITER *const out, const AUDIO_EVENT *const events, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        char line[AUDIO_EVENT_LINE_SIZE];
        const size_t length =
            AudioEvents_Format(&events[i], line, sizeof(line));
        Writer_WriteBytes(out, line, length);
        Writer_WriteU8(out, '\n');
    }
}

RESULT AudioEvents_Read(
    READER *const in, ARENA *const arena, AUDIO_EVENT **const events,
    size_t *const count)
{
    size_t size;
    char *const text = Reader_ReadCString(in, Arena_Allocator(arena), &size);
    if (text == nullptr) {
        return Reader_Result(in);
    }
    ARRAY(AUDIO_EVENT) read;
    Array_Create(&read, Arena_Allocator(arena));
    char *rest = text;
    char *line;
    for (int32_t number = 1; (line = Script_NextLine(&rest)) != nullptr;
         number++) {
        if (line[strspn(line, " \t\r")] == '\0') {
            continue;
        }
        AUDIO_EVENT event;
        MUST(M_ReadLine(line, &event), "%s:%d", Reader_GetName(in), number);
        FAIL_IF(
            read.count > 0 && event.frame < read.items[read.count - 1].frame,
            "%s:%d: frame %" PRIu32 " goes down", Reader_GetName(in), number,
            event.frame);
        Array_Append(&read, event);
    }
    *events = read.items;
    *count = (size_t)read.count;
    return OK;
}

void AudioQueue_Add(
    AUDIO_QUEUE *const queue, const AUDIO_EVENT_KIND kind, const int32_t arg,
    const char *const track)
{
    if (queue->count == AUDIO_QUEUE_SIZE) {
        LOG_WARNING(
            "audio: more than %d events before the driver takes them",
            AUDIO_QUEUE_SIZE);
        return;
    }
    AUDIO_EVENT *const event = &queue->events[queue->count++];
    *event = (AUDIO_EVENT) { .kind = kind, .arg = arg };
    if (track != nullptr) {
        snprintf(event->track, sizeof(event->track), "%s", track);
    }
}

size_t AudioQueue_Take(
    AUDIO_QUEUE *const queue, AUDIO_EVENT *const out, const size_t max)
{
    const size_t count = queue->count < max ? queue->count : max;
    memcpy(out, queue->events, count * sizeof(*out));
    queue->count -= count;
    memmove(queue->events, queue->events + count, queue->count * sizeof(*out));
    return count;
}
