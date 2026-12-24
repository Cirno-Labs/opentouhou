# The tests of core/base, core/args, core/hash, core/json, core/io,
# core/archive and the tools are in the suite core or tools. Every build
# runs them, whatever programs it has.

# The tests link the external libraries from one shared library instead of
# each carrying its own copy. Each external library's variable here links
# that library as well, and a test that reaches an external library only
# through the libraries that it links names test_deps. FreeType's archive
# hides its symbols, so the tests link FreeType statically. The libraries
# need libm, which the external libraries' flags otherwise bring.
test_deps_archives = []
test_deps_static = [cc_libm]
foreach name, lib : external_libs
  if name == 'freetype'
    test_deps_static += lib[0]
  else
    test_deps_archives += '@0@/lib@1@.a'.format(lib[0].get_variable(pkgconfig: 'libdir'), lib[1])
  endif
endforeach
if host_machine.system() == 'darwin'
  test_deps_args = []
  foreach archive : test_deps_archives
    test_deps_args += '-Wl,-force_load,' + archive
  endforeach
else
  test_deps_args = ['-Wl,--whole-archive'] + test_deps_archives + ['-Wl,--no-whole-archive']
endif
if host_machine.system() == 'windows'
  # MinGW otherwise exports only the marked symbols when an object marks any.
  test_deps_args += '-Wl,--export-all-symbols'
elif host_machine.system() == 'linux'
  # swscale's x86 inline assembly addresses its tables directly, which a
  # shared library allows only when it binds its own symbols.
  test_deps_args += '-Wl,-Bsymbolic'
endif
test_deps = declare_dependency(
  link_with: shared_library('test_deps', link_args: test_deps_args, dependencies: external_deps),
  dependencies: test_deps_static,
)
foreach name, lib : external_libs
  set_variable(name, declare_dependency(dependencies: [get_variable(name), test_deps]))
endforeach

# The harness (the case registry, the failure counter and main, tests/
# test.h), the directory helper (test_dir.h) and the counting allocator
# (test_allocator.h) go into every test, so this folds them into
# core_base_lib, which every test links: a test that needs the font,
# JSON, zip or hdi helpers below links their own small library on top.
test_lib = static_library(
  'test_lib',
  'test.c',
  'test_allocator.c',
  'test_dir.c',
  implicit_include_directories: false,
)
core_base_lib = static_library(
  'test_core_base_lib', link_whole: [core_base_lib, test_lib],
)

test_fonts_lib = static_library(
  'test_fonts_lib',
  'test_fonts.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)
test_json_lib = static_library(
  'test_json_lib',
  'test_json.c',
  implicit_include_directories: false,
)
test_engine_file_lib = static_library(
  'test_engine_file_lib',
  'test_engine_file.c',
  implicit_include_directories: false,
)
zip_builder_lib = static_library(
  'zip_builder_lib',
  'zip_builder.c',
  implicit_include_directories: false,
  dependencies: [zlib],
)
hdi_builder_lib = static_library(
  'hdi_builder_lib',
  'hdi_builder.c',
  implicit_include_directories: false,
)
msg_builder_lib = static_library(
  'msg_builder_lib',
  'msg_builder.c',
  implicit_include_directories: false,
)
# Reads dialogue files back after Msg_Write, for the tests of stg/msg and
# of the games' retail dialogue.
msg_check_lib = static_library(
  'msg_check_lib',
  'msg_check.c',
  implicit_include_directories: false,
)

# A test's TEST_DIR or XDG_DATA_HOME must stay under tests/tmp/ (see
# test_dir.h), which this gives areas in their own subdirectory in place of
# meson.current_build_dir() / 'tmp'.
tests_tmp = meson.current_build_dir() / 'tmp'

# Tests that do something fatal pass only when the program aborts with a
# fatal error that contains the given text. core, tools and pc98 all have
# fatal-error tests, so the checker and the Python it runs under are shared.
python = find_program('python3.12', 'python3')
expect_fatal = files('expect_fatal.py')

# The self-test of the harness checks the lines a test prints and its exit
# status.
expect_run = files('expect_run.py')

# Runs the unittest cases of a Python test and prints the time of each, as
# a test of tests/test.h does.
run_cases = files('run_cases.py')

subdir('core')
subdir('tools')

if build_othpatch
  subdir('othpatch')
endif

# The other tests need the libraries of the games.
if not build_games
  subdir_done()
endif

# The host that every test running game code on a host links: the null host
# with the fake entries of host_fake.c, selected before the cases run. They
# compile once here, and a test takes their objects in objects:, so the
# linker takes them ahead of the libraries.
test_host_fake = static_library(
  'test_host_fake',
  'host_fake.c',
  core_host_null_files,
  implicit_include_directories: false,
  dependencies: [sdl3],
  build_by_default: false,
).extract_all_objects(recursive: false)

# Each game's strings.txt, embedded as g_TestStringsFile, for the tests
# that read it: each game's test_strings.c and thcrap/game_strings.
test_strings_files = {}
foreach name, game : games
  if 'strings' in game
    test_strings_files += {
      name: custom_target(
        'test_' + name + '_strings_file',
        input: game['strings'],
        output: 'test_' + name + '_strings_file.c',
        command: [python3, embed_binary, '@OUTPUT@', 'g_TestStringsFile', '@INPUT@'],
      ),
    }
  endif
endforeach

# Each game's tests compile their extra sources once, into the library
# thNN_test_objects of their directory, so a test's c_args reach only its
# own test_<part>.c.

subdir('core/host')
subdir('stg')
subdir('thcrap')
subdir('replay')
subdir('th01')
subdir('pc98')
subdir('th02')
subdir('th03')
subdir('th04')
subdir('th05')
subdir('th06')
subdir('th07')
subdir('th08')
subdir('th09')
subdir('th10')
