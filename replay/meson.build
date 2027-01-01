# The shared parts of the harness, which every backend links.
harness_sources = []
foreach line : import('fs').read('harness/sources.txt').split('\n')
  if line != '' and not line.startswith('#')
    harness_sources += 'harness' / line
  endif
endforeach
harness_lib = static_library(
  'harness',
  harness_sources,
  implicit_include_directories: false,
  link_with: [
    core_archive_lib, core_image_lib, core_ini_lib, core_hash_lib, core_vfs_lib,
    core_input_names_lib, core_io_lib, core_args_lib, core_base_lib,
  ],
  dependencies: [zlib, cc_libm],
)
# The native backend runs a game on a host of its own, made from the null
# host, so a native backend program links it instead of the SDL host. It
# loads a run's mods from the patches (core/mods.h).
harness_native_lib = static_library(
  'harness_native',
  'harness/native.c',
  core_host_null_files,
  implicit_include_directories: false,
  link_with: [core_host_fonts_lib, mods_lib],
  dependencies: [sdl3, cc_libm],
)

th01_harness_lib = static_library(
  'th01_harness',
  'th01/harness.c',
  'th01/native_state.c',
  'th01/start.c',
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  link_with: [
    pc98_zun_random_lib,
  ],
)

th02_harness_lib = static_library(
  'th02_harness',
  'th02/harness.c',
  'th02/gameplay_sample.c',
  'th02/start.c',
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  link_with: [
    pc98_zun_random_lib,
  ],
)

th03_harness_lib = static_library(
  'th03_harness',
  'th03/harness.c',
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
)

th04_harness_lib = static_library(
  'th04_harness', 'th04/harness.c',
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
)

th05_harness_lib = static_library(
  'th05_harness', 'th05/harness.c',
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
)

th06_harness_lib = static_library(
  'th06_harness',
  'th06/harness.c',
  'th06/native_state.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)

th07_harness_lib = static_library(
  'th07_harness',
  'th07/harness.c',
  'th07/native_state.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)

th08_harness_lib = static_library(
  'th08_harness',
  'th08/harness.c',
  'th08/native_state.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)

th09_harness_lib = static_library(
  'th09_harness',
  'th09/harness.c',
  'th09/native_state.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)
th095_harness_lib = static_library(
  'th095_harness',
  'th095/harness.c',
  'th095/native_state.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)
th10_harness_lib = static_library(
  'th10_harness',
  'th10/harness.c',
  'th10/native_state.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)

th11_harness_lib = static_library(
  'th11_harness',
  'th11/harness.c',
  'th11/native_state.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)

# The recorder of new replay files: the bot, the plan runner, its steps and
# the host that it runs the games on.
bot_lib = static_library(
  'bot',
  'bot/bot.c',
  'recorder/runner.c',
  'recorder/game.c',
  'recorder/host.c',
  'recorder/fd.c',
  'recorder/plan.c',
  'recorder/session.c',
  'recorder/snapshot.c',
  'recorder/steer.c',
  'recorder/steps/enter.c',
  'recorder/steps/file.c',
  'recorder/steps/input.c',
  'recorder/steps/lose.c',
  'recorder/steps/rpy.c',
  'recorder/steps/save.c',
  'recorder/steps/search.c',
  'recorder/steps/set.c',
  'recorder/steps/tap.c',
  'recorder/steps/unlock.c',
  'recorder/steps/wait.c',
  'recorder/user_files.c',
  core_host_null_files,
  implicit_include_directories: false,
  link_with: [harness_lib, core_scene_lib],
  dependencies: [sdl3, cc_libm],
)

# The dosbox backend's library part, which each game's GAMEdosbox.so links
# with its port. It builds everywhere, for the tests; the backend programs
# build on Linux only.
harness_dosbox_lib = static_library(
  'harness_dosbox',
  'dosbox/dosbox.c',
  implicit_include_directories: false,
  link_with: harness_lib,
)
