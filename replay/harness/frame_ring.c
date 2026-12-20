#ifndef _WIN32
    // Declares clock_gettime, nanosleep and ftruncate under -std=c23.
    #define _POSIX_C_SOURCE 200809L
#endif

#include "replay/harness/frame_ring.h"

#include "core/base/memory.h"

#include <stdatomic.h>
#include <string.h>

#ifdef _WIN32
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <sys/mman.h>
    #include <sys/stat.h>
    #include <time.h>
    #include <unistd.h>
#endif

#define M_MAGIC 0x5048544fu // "OTHP"
#define M_SLOTS 16u
#define M_SPINS 2000

// The state of each side in the file.
enum {
    M_ABSENT,
    M_RUNNING,
    M_DONE,
    M_FAILED,
};

// Starts the file, at offset 0, with fixed-size fields only: a 32-bit
// Windows run and a 64-bit Linux run map it together. The slots follow,
// width * height * 4 bytes each.
typedef struct {
    uint32_t magic;
    uint32_t width;
    uint32_t height;
    uint32_t slots;
    // Counts the frames that the writer wrote and the reader freed.
    _Atomic uint32_t published;
    _Atomic uint32_t consumed;
    // Holds the state of each side, indexed by FRAME_RING_ROLE.
    _Atomic uint32_t state[2];
    // Holds, by slot, the calcs that the writer skipped before its frame.
    uint32_t skipped_calcs[M_SLOTS];
    // Counts the frames that each side ran, indexed by FRAME_RING_ROLE.
    _Atomic uint32_t ran[2];
    uint32_t reserved[6];
} M_HEADER;

struct FRAME_RING {
    FRAME_RING_ROLE role;
    FRAME_RING_LIMITS limits;
    M_HEADER *header;
    uint8_t *slots;
    size_t frame_size;
    size_t size;
    int32_t width;
    int32_t height;
#ifdef _WIN32
    HANDLE file;
    HANDLE mapping;
#endif
};

#ifdef _WIN32
static uint64_t M_NowMs(void)
{
    return GetTickCount64();
}

static void M_Sleep(void)
{
    Sleep(1);
}

static RESULT M_Map(FRAME_RING *const ring, const char *const path)
{
    ring->file = CreateFileA(
        path, GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    FAIL_IF(
        ring->file == INVALID_HANDLE_VALUE, "cannot open %s: error %lu", path,
        GetLastError());
    const uint64_t size = ring->size;
    ring->mapping = CreateFileMappingA(
        ring->file, nullptr, PAGE_READWRITE, (DWORD)(size >> 32), (DWORD)size,
        nullptr);
    if (ring->mapping == nullptr) {
        const DWORD error = GetLastError();
        CloseHandle(ring->file);
        return FAIL("cannot map %s: error %lu", path, error);
    }
    void *const view =
        MapViewOfFile(ring->mapping, FILE_MAP_ALL_ACCESS, 0, 0, ring->size);
    if (view == nullptr) {
        const DWORD error = GetLastError();
        CloseHandle(ring->mapping);
        CloseHandle(ring->file);
        return FAIL("cannot map %s: error %lu", path, error);
    }
    ring->header = view;
    return OK;
}

static void M_Unmap(FRAME_RING *const ring)
{
    UnmapViewOfFile(ring->header);
    CloseHandle(ring->mapping);
    CloseHandle(ring->file);
}
#else
static uint64_t M_NowMs(void)
{
    struct timespec now = {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}

static void M_Sleep(void)
{
    const struct timespec delay = { .tv_nsec = 1000000 };
    nanosleep(&delay, nullptr);
}

static RESULT M_Map(FRAME_RING *const ring, const char *const path)
{
    const int fd = open(path, O_RDWR | O_CREAT, 0644);
    FAIL_IF(fd < 0, "cannot open %s", path);
    struct stat info = {};
    if (fstat(fd, &info) != 0
        || ((size_t)info.st_size < ring->size
            && ftruncate(fd, (off_t)ring->size) != 0)) {
        close(fd);
        return FAIL("cannot size %s", path);
    }
    void *const view =
        mmap(nullptr, ring->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    FAIL_IF(view == MAP_FAILED, "cannot map %s", path);
    ring->header = view;
    return OK;
}

static void M_Unmap(FRAME_RING *const ring)
{
    munmap(ring->header, ring->size);
}
#endif

static const char *M_RoleName(const FRAME_RING_ROLE role)
{
    return role == FRAME_RING_WRITER ? "writing" : "reading";
}

// Fills the header of a new file, or checks that of a file the other side
// opened first. Both sides write the same values, so the order is free.
static RESULT M_Join(FRAME_RING *const ring, const char *const path)
{
    M_HEADER *const header = ring->header;
    if (header->magic == 0) {
        header->width = (uint32_t)ring->width;
        header->height = (uint32_t)ring->height;
        header->slots = M_SLOTS;
        header->magic = M_MAGIC;
    }
    FAIL_IF(
        header->magic != M_MAGIC || header->width != (uint32_t)ring->width
            || header->height != (uint32_t)ring->height
            || header->slots != M_SLOTS,
        "%s holds frames of %ux%u, not %dx%d", path, header->width,
        header->height, ring->width, ring->height);
    const uint32_t mine =
        atomic_load_explicit(&header->state[ring->role], memory_order_acquire);
    FAIL_IF(
        mine != M_ABSENT, "%s already has a %s run", path,
        M_RoleName(ring->role));
    atomic_store_explicit(
        &header->state[ring->role], M_RUNNING, memory_order_release);
    return OK;
}

RESULT FrameRing_Open(
    const char *const path, const FRAME_RING_ROLE role, const int32_t width,
    const int32_t height, const FRAME_RING_LIMITS limits,
    FRAME_RING **const out)
{
    FAIL_IF(width <= 0 || height <= 0, "bad frame size %dx%d", width, height);
    FRAME_RING *const ring = Mem_AllocZ(sizeof(*ring));
    ring->role = role;
    ring->limits = limits;
    ring->width = width;
    ring->height = height;
    ring->frame_size = (size_t)width * (size_t)height * 4;
    ring->size = sizeof(M_HEADER) + ring->frame_size * M_SLOTS;
    const RESULT mapped = M_Map(ring, path);
    if (!IS_OK(mapped)) {
        Mem_Free(ring);
        return mapped;
    }
    ring->slots = (uint8_t *)ring->header + sizeof(M_HEADER);
    const RESULT joined = M_Join(ring, path);
    if (!IS_OK(joined)) {
        M_Unmap(ring);
        Mem_Free(ring);
        return joined;
    }
    *out = ring;
    return OK;
}

// Tells how a wait ended: ready, or with the other side closed.
typedef enum {
    M_WAIT_READY,
    M_WAIT_ENDED,
} M_WAIT;

// Returns the progress of the other side: progress, its counter of
// frames handed over or freed, plus the frames that it ran.
static uint32_t M_Progress(
    const FRAME_RING *const ring, _Atomic uint32_t *const progress)
{
    const FRAME_RING_ROLE other =
        ring->role == FRAME_RING_WRITER ? FRAME_RING_READER : FRAME_RING_WRITER;
    const uint32_t moved = atomic_load_explicit(progress, memory_order_acquire);
    const uint32_t ran =
        atomic_load_explicit(&ring->header->ran[other], memory_order_relaxed);
    return moved + ran;
}

// Waits until ready(ring) holds. The other side's counter and the frames
// that it ran tell its progress; the wait fails when the other side
// failed, or made no progress for the limit, and ends when it closed
// after a completed run.
static RESULT M_Wait(
    FRAME_RING *const ring, bool (*const ready)(const FRAME_RING *ring),
    _Atomic uint32_t *const progress, M_WAIT *const out)
{
    M_HEADER *const header = ring->header;
    const FRAME_RING_ROLE other =
        ring->role == FRAME_RING_WRITER ? FRAME_RING_READER : FRAME_RING_WRITER;
    uint32_t seen = M_Progress(ring, progress);
    uint64_t since = M_NowMs();
    for (int32_t spin = 0;; spin++) {
        if (ready(ring)) {
            *out = M_WAIT_READY;
            return OK;
        }
        const uint32_t state =
            atomic_load_explicit(&header->state[other], memory_order_acquire);
        FAIL_IF(state == M_FAILED, "the %s run failed", M_RoleName(other));
        if (state == M_DONE) {
            // Looks once more: the other side may have moved before it
            // closed.
            *out = ready(ring) ? M_WAIT_READY : M_WAIT_ENDED;
            return OK;
        }
        const uint32_t now = M_Progress(ring, progress);
        const uint64_t ms = M_NowMs();
        if (now != seen) {
            seen = now;
            since = ms;
        }
        const uint32_t limit =
            now == 0 ? ring->limits.start_ms : ring->limits.stall_ms;
        FAIL_IF(
            ms - since > limit, "the %s run made no progress for %u ms",
            M_RoleName(other), limit);
        if (spin >= M_SPINS) {
            M_Sleep();
        }
    }
}

static bool M_SlotFree(const FRAME_RING *const ring)
{
    M_HEADER *const header = ring->header;
    const uint32_t published =
        atomic_load_explicit(&header->published, memory_order_relaxed);
    const uint32_t consumed =
        atomic_load_explicit(&header->consumed, memory_order_acquire);
    return published - consumed < M_SLOTS;
}

static bool M_FrameReady(const FRAME_RING *const ring)
{
    M_HEADER *const header = ring->header;
    const uint32_t published =
        atomic_load_explicit(&header->published, memory_order_acquire);
    const uint32_t consumed =
        atomic_load_explicit(&header->consumed, memory_order_relaxed);
    return published != consumed;
}

RESULT FrameRing_Reserve(
    FRAME_RING *const ring, IMAGE *const out, bool *const ended)
{
    *out = (IMAGE) {};
    M_HEADER *const header = ring->header;
    M_WAIT wait = M_WAIT_READY;
    MUST(M_Wait(ring, M_SlotFree, &header->consumed, &wait));
    *ended = wait == M_WAIT_ENDED;
    if (*ended) {
        return OK;
    }
    const uint32_t frame =
        atomic_load_explicit(&header->published, memory_order_relaxed);
    const uint32_t slot = frame % M_SLOTS;
    *out = (IMAGE) {
        .width = ring->width,
        .height = ring->height,
        .pixels = ring->slots + slot * ring->frame_size,
    };
    return OK;
}

RESULT FrameRing_Publish(
    FRAME_RING *const ring, const IMAGE *const screen,
    const uint32_t skipped_calcs, bool *const ended)
{
    FAIL_IF(
        screen->width != ring->width || screen->height != ring->height,
        "the screen is %dx%d, not %dx%d", screen->width, screen->height,
        ring->width, ring->height);
    M_HEADER *const header = ring->header;
    M_WAIT wait = M_WAIT_READY;
    MUST(M_Wait(ring, M_SlotFree, &header->consumed, &wait));
    *ended = wait == M_WAIT_ENDED;
    if (*ended) {
        return OK;
    }
    const uint32_t frame =
        atomic_load_explicit(&header->published, memory_order_relaxed);
    const uint32_t slot = frame % M_SLOTS;
    uint8_t *const pixels = ring->slots + slot * ring->frame_size;
    if (screen->pixels != pixels) {
        memcpy(pixels, screen->pixels, ring->frame_size);
    }
    header->skipped_calcs[slot] = skipped_calcs;
    atomic_store_explicit(&header->published, frame + 1, memory_order_release);
    return OK;
}

RESULT FrameRing_Receive(
    FRAME_RING *const ring, IMAGE *const out, uint32_t *const skipped_calcs,
    bool *const ended)
{
    M_HEADER *const header = ring->header;
    M_WAIT wait = M_WAIT_READY;
    MUST(M_Wait(ring, M_FrameReady, &header->published, &wait));
    *ended = wait == M_WAIT_ENDED;
    if (*ended) {
        return OK;
    }
    const uint32_t frame =
        atomic_load_explicit(&header->consumed, memory_order_relaxed);
    const uint32_t slot = frame % M_SLOTS;
    *out = (IMAGE) {
        .width = ring->width,
        .height = ring->height,
        .pixels = ring->slots + slot * ring->frame_size,
    };
    *skipped_calcs = header->skipped_calcs[slot];
    return OK;
}

void FrameRing_Release(FRAME_RING *const ring)
{
    M_HEADER *const header = ring->header;
    const uint32_t frame =
        atomic_load_explicit(&header->consumed, memory_order_relaxed);
    atomic_store_explicit(&header->consumed, frame + 1, memory_order_release);
}

void FrameRing_CountFrame(FRAME_RING *const ring)
{
    atomic_fetch_add_explicit(
        &ring->header->ran[ring->role], 1, memory_order_relaxed);
}

void FrameRing_Close(FRAME_RING *const ring, const bool completed)
{
    atomic_store_explicit(
        &ring->header->state[ring->role], completed ? M_DONE : M_FAILED,
        memory_order_release);
    M_Unmap(ring);
    Mem_Free(ring);
}
