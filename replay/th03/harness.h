#pragma once

// Describes TH03's program state and original keyboard groups to the
// shared replay driver. Keyboard P1 and P2 can be held independently.

#include "replay/harness/backend.h"
#include "replay/th03/fields.h"
#include "th03/session.h"

#define M_COLUMN(name, kind) TH03_COLUMN_##name,
enum { TH03_COLUMNS(M_COLUMN) TH03_COLUMN_COUNT };
#undef M_COLUMN

#define M_START(name, kind) TH03_START_##name,
enum { TH03_START_FIELDS(M_START) TH03_START_COUNT };
#undef M_START

#define TH03_BUTTONS(X, A)                                                     \
    X(up, 0x1u)                                                                \
    X(down, 0x2u)                                                              \
    X(left, 0x4u)                                                              \
    X(right, 0x8u)                                                             \
    A(space, alt_shot, 0x10u)                                                  \
    X(cancel, 0x20u)                                                           \
    X(ok, 0x40u)                                                               \
    A(q, quit, 0x80u)                                                          \
    X(shot, 0x100u)                                                            \
    X(bomb, 0x200u)                                                            \
    X(p1_up, 0x400u)                                                           \
    X(p1_down, 0x800u)                                                         \
    X(p1_left, 0x1000u)                                                        \
    X(p1_right, 0x2000u)                                                       \
    X(p1_up_left, 0x4000u)                                                     \
    X(p1_up_right, 0x8000u)                                                    \
    X(p1_down_left, 0x10000u)                                                  \
    X(p1_down_right, 0x20000u)                                                 \
    X(p2_up, 0x40000u)                                                         \
    X(p2_down, 0x80000u)                                                       \
    X(p2_left, 0x100000u)                                                      \
    X(p2_right, 0x200000u)                                                     \
    X(p2_up_left, 0x400000u)                                                   \
    X(p2_up_right, 0x800000u)                                                  \
    X(p2_down_left, 0x1000000u)                                                \
    X(p2_down_right, 0x2000000u)                                               \
    X(p2_shot, 0x4000000u)                                                     \
    X(p2_bomb, 0x8000000u)

// Samples cover process counters, resident options and characters, sensed
// keyboard masks and clock metadata, stage, lives, credits and winner.
// Names the original's saves, upper-case 8.3, which every run, on either
// side, hides from the game unless its case stages them.
#define TH03_SAVES(X)                                                          \
    X("YUME.CFG")                                                              \
    X("YUME.NEM")

// MAIN observations include frame counters, RNG, round wins, both player
// positions, health, gauges, Bomb stocks, Hyper flags and live scores.
// Complete frames are compared separately. Individual attack and enemy pools
// are not sampled. Native fixes, including confirmation debouncing, are
// disabled by the reference backend. Native synthesis and fade queries
// follow the recorded frame timestamps and clock origin. Ordered driver
// events and audio output require separate comparisons.
extern const HARNESS_GAME g_Th03Harness;

// Selects the reference profile from the run's staged files.
//
// Reference profile 4 takes the HDI whose hash is in dosbox_main.c. It runs
// the verified original OP.BAK, MAINL.EXE and MAIN.EXE; its OP.EXE is
// patched. A generated DOS launcher executes the backup without renaming or
// extracting it. At the original MAIN/MAINL loader's file-open call, requests
// for OP.EXE select OP.BAK in the guest pathname buffer, keeping subsequent
// title returns on the same verified program. No file is changed.
// The image is opened read-only; its copy-on-write layer keeps
// every guest change in emulator RAM. These changes disappear on exit and do
// not persist in work/. This profile uses the shared 386/normal-core DOSBox
// configuration, no SAJ joystick and the Shinonome BDF pair. It is a pinned
// private profile, not a canonical dump claim. Unpinned captures use the
// harness's 60 Hz input timeline. Pinned captures start the shared clock at
// PMD's initial timer-control write and record measured frame timestamps.
// VSyncs and original counter waits still run through the recorded sites.
//
// Reference profile 5 also installs the staged yume.ref as YUME.NEM in
// the image's copy-on-write layer before startup. Cases supply identical
// generated scores in yume.ref and native yume.nem so both games use the
// same name entry thresholds and roster. Profile 4 stages no scores, so
// the game starts without saves, as every run hides the image's.
uint32_t Th03_ReferenceProfile(const STAGED_FILE *files, size_t count);

void Th03_ApplyStart(const START_VALUE *starts, size_t count, SESSION *session);
