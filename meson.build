project(
  'opentouhou',
  'c',
  version: '0',
  license: 'GPL-3.0-only',
  meson_version: '>=1.4.0',
  default_options: [
    'c_std=c23',
    'warning_level=3',
    'b_ndebug=if-release',
  ],
)

cc = meson.get_compiler('c')
python3 = import('python').find_installation()

# The game logic must reproduce the original games' floating-point
# results, so the compiler may not fuse or reorder float operations, and
# x86 uses SSE2 instead of the x87 unit.
add_project_arguments('-ffp-contract=off', '-fno-fast-math', language: 'c')
if host_machine.cpu_family() in ['x86', 'x86_64']
  add_project_arguments('-msse2', '-mfpmath=sse', language: 'c')
endif

# The container macros return typed pointers, so a pointer of the wrong
# type is an error, as it is by default in GCC 14.
add_project_arguments(
  cc.get_supported_arguments(
    '-Werror=incompatible-pointer-types',
    # Clang only: GCC has no switch for it and only warns.
    '-Werror=excess-initializers',
    '-Wno-unused-parameter',
    '-Wshadow',
    '-Wstrict-prototypes',
  ),
  language: 'c',
)

if get_option('buildtype') == 'release' and host_machine.system() != 'emscripten'
  add_project_link_arguments('-s', language: 'c')
endif

if host_machine.system() == 'windows'
  # Links libgcc and winpthread into the executable, so it needs no DLLs
  # beyond the ones Windows has.
  add_project_link_arguments('-static', language: 'c')
  # Selects MinGW's own printf family, which follows C99 (%zu, %lld) on
  # every Windows version, instead of the one in msvcrt.dll.
  add_project_arguments('-D__USE_MINGW_ANSI_STDIO=1', language: 'c')
endif

if host_machine.system() == 'emscripten'
  # The page downloads the wasm, writes the game's zip into the file
  # system and then calls main. The audio decoder is a thread, so the
  # page needs cross-origin isolation for shared memory.
  add_project_arguments('-pthread', language: 'c')
  add_project_link_arguments(
    '-pthread',
    '-sPTHREAD_POOL_SIZE=4',
    '-sINITIAL_MEMORY=64MB',
    '-sALLOW_MEMORY_GROWTH',
    '-sSTACK_SIZE=4MB',
    '-sDEFAULT_PTHREAD_STACK_SIZE=1MB',
    '-sMIN_WEBGL_VERSION=2',
    '-sMAX_WEBGL_VERSION=2',
    '-sGL_ENABLE_GET_PROC_ADDRESS',
    '-sINVOKE_RUN=0',
    '-sEXPORTED_RUNTIME_METHODS=FS,IDBFS,ENV,callMain',
    '-sINCOMING_MODULE_JS_API=canvas,print,printErr,onAbort,onRuntimeInitialized,wasmBinary',
    '-lidbfs.js',
    language: 'c',
  )
  # emcc runs wasm-opt and minifies the JS only with -O at link.
  if get_option('buildtype') == 'release'
    add_project_link_arguments('-O' + get_option('optimization'), language: 'c')
  endif
endif

# Code in src/ is included from src/, "core/host.h", and the rest from the
# repository root, "tests/test.h". A header that the build generates is
# included from the build's src/ at the same path, "th06/version.h".
# tools/lint/check_layers keeps each layer to the layers that it may use.
root_include = [
  '-I' + meson.project_source_root() / 'src',
  '-I' + meson.project_source_root(),
  '-I' + meson.project_build_root() / 'src',
]
add_project_arguments(root_include, language: 'c')

programs = get_option('programs')
build_games = programs != 'othpatch'
build_othpatch = programs != 'games'

# The external libraries by variable name, each with its dependency and
# the name of its archive. A library or test sees only the headers of an
# external library. A program links the archives through external_deps,
# and the tests link them from one shared library (see tests/meson.build).
external_libs = {
  'sdl3': [dependency('sdl3', version: '>=3.2.0', static: true), 'SDL3'],
  # The case tools compress calc rows with zlib, and othpatch unpacks game
  # packages with it. No game layer depends on it.
  'zlib': [dependency('zlib', static: true), 'z'],
}
if build_games
  external_libs += {
    'sdl3_ttf': [dependency('sdl3-ttf', version: '>=3.2.2', static: true), 'SDL3_ttf'],
    'freetype': [dependency('freetype2', static: true), 'freetype'],
    'jpeg': [dependency('libjpeg', static: true), 'jpeg'],
    # FFmpeg supplies image codecs and audio decoding and conversion.
    # The Dockerfiles enable only the formats these modules support.
    'avcodec': [dependency('libavcodec', static: true), 'avcodec'],
    'avutil': [dependency('libavutil', static: true), 'avutil'],
    'swscale': [dependency('libswscale', static: true), 'swscale'],
    'avformat': [dependency('libavformat', static: true), 'avformat'],
    'swresample': [dependency('libswresample', static: true), 'swresample'],
  }
endif
if build_othpatch
  external_libs += {'curl': [dependency('libcurl', static: true), 'curl']}
endif
external_deps = []
foreach name, lib : external_libs
  external_deps += lib[0]
  set_variable(name, lib[0].partial_dependency(compile_args: true, includes: true))
endforeach

subdir('src/core')
subdir('src/midi')

# The built-in files of the games below data. Each game lists the ones that
# it carries, and the build packs them into a zip that is linked into that
# game's programs (see the games below).
builtin_dir = meson.current_source_dir() / 'data'
pack_zip = files('tools/meson/pack_zip')
embed_binary = files('tools/meson/embed_binary')

if build_games
  subdir('src/stg')
endif
subdir('src/patches')

if build_games
  subdir('src/pc98')

  # Each game's directory adds the game to this dictionary. The executables
  # are declared here, so that they land in the root of the build directory.
  # An executable is named after the game id with an o before it, as
  # oth06, so that it does not clash with the original game's executable
  # in the same folder. A game's 'fonts' lists its built-in fonts, as
  # paths below data, and its 'builtins' the other files that
  # it carries, as paths below its 'builtin_dir'; its programs carry both
  # in a zip. A game with a 'title', the original's, gets a web page
  # o<game>.html.
  games = {}
  subdir('src/th01')
  subdir('src/th02')
  subdir('src/th03')
  subdir('src/th04')
  subdir('src/th05')
  subdir('src/th06')
  subdir('src/th07')
  subdir('src/th08')
  subdir('src/th09')
  subdir('src/th095')
  subdir('src/th10')
  subdir('src/th11')

  builtin_libs = {}
  if host_machine.system() == 'emscripten'
    # The web pages inline the sprite sheet of their progress bar's runner.
    web_runner = run_command(
      python3, files('tools/web/data_url'), files('tools/packaging/web/reimu_run.png'),
      check: true,
    ).stdout().strip()
  endif
  foreach name, game : games
    builtin_names = get_option('font') == 'free' ? game['fonts'] : []
    builtin_inputs = []
    foreach builtin_name : builtin_names
      builtin_inputs += files('data' / builtin_name)
    endforeach
    builtin_args = [builtin_dir] + builtin_names
    if 'builtins' in game
      foreach builtin_name : game['builtins']
        builtin_inputs += files(game['builtin_dir'] / builtin_name)
      endforeach
      builtin_args += ['--root', game['builtin_dir']] + game['builtins']
    endif
    builtin_zip = custom_target(
      name + '_builtin_zip',
      input: builtin_inputs,
      output: name + '_builtin.zip',
      command: [python3, pack_zip, '@OUTPUT@'] + builtin_args,
    )
    builtin_libs += {
      name: static_library(
        name + '_builtin',
        custom_target(
          name + '_builtin_files',
          input: builtin_zip,
          output: name + '_builtin_files.c',
          command: [python3, embed_binary, '@OUTPUT@', 'g_SdlHostBuiltinFiles', '@INPUT@'],
        ),
      ),
    }
    executable(
      'o' + name,
      game['sources'],
      link_with: game.get('link_with', []) + [mods_lib, builtin_libs[name]],
      implicit_include_directories: false,
      dependencies: [core_host_sdl_dep, sdl3] + external_deps,
      win_subsystem: get_option('buildtype') == 'release' ? 'windows' : 'console',
    )
    if host_machine.system() == 'emscripten' and 'title' in game
      configure_file(
        input: 'tools/packaging/web/play.html.in',
        output: 'o' + name + '.html',
        configuration: {
          'RUNNER': web_runner,
          'GAME_DATA': import('fs').read('tools/packaging/web/data.js'),
          'WEB_AUDIO': import('fs').read('src/core/audio/backend_web.js'),
          'PROGRAM': 'o' + name,
          'GAME_ID': name,
          'TITLE': game['title'],
          'TITLE_EN': game['title_en'],
          'SUBTITLE_EN': game['subtitle_en'],
          'ENGLISH_PATCH': mods_games.contains(name).to_string(),
          'THPATCH_CREDIT': thpatch_games.contains(name).to_string(),
          'MODS_DIR': mods_dir,
          'ASPECT': game.get('aspect', '4 / 3'),
          'CONTROLS': game.get('controls', 'stg'),
          'HDI': game.get('hdi', false).to_string(),
        },
      )
      # The page shows the game's icon, the largest image of its .ico.
      custom_target(
        'o' + name + '_png',
        input: 'tools/packaging' / name / 'icon.ico',
        output: 'o' + name + '.png',
        command: [python3, files('tools/web/ico_png'), '@INPUT@', '@OUTPUT@'],
        build_by_default: true,
      )
    endif
  endforeach

  # The web builds the games alone.
  if host_machine.system() != 'emscripten'
    subdir('replay')
    # Each game's native backend program runs the game under the harness.
    executable(
      'th01native',
      'replay/th01/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th01_program_lib, th01_harness_lib, th01_lib, core_hash_lib, harness_native_lib,
        harness_lib, builtin_libs['th01'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th02native',
      'replay/th02/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th02_main_lib, th02_harness_lib, th02_lib, harness_native_lib, harness_lib,
        builtin_libs['th02'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th03native',
      'replay/th03/native_port.c',
      implicit_include_directories: false,
      link_with: [th03_main_lib, th03_harness_lib, th03_lib, harness_native_lib, harness_lib, builtin_libs['th03']],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th04native', 'replay/th04/native_port.c',
      implicit_include_directories: false,
      link_with: [th04_main_lib, th04_harness_lib, th04_lib, harness_native_lib, harness_lib, builtin_libs['th04']],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th05native', 'replay/th05/native_port.c',
      implicit_include_directories: false,
      link_with: [th05_main_lib, th05_harness_lib, th05_lib, harness_native_lib, harness_lib, builtin_libs['th05']],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th06native',
      'replay/th06/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th06_main_lib, th06_harness_lib, th06_lib, harness_native_lib, harness_lib,
        builtin_libs['th06'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th07native',
      'replay/th07/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th07_main_lib, th07_harness_lib, th07_lib, harness_native_lib, harness_lib,
        builtin_libs['th07'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th08native',
      'replay/th08/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th08_main_lib, th08_harness_lib, th08_lib, harness_native_lib, harness_lib,
        builtin_libs['th08'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th09native',
      'replay/th09/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th09_main_lib, th09_harness_lib, th09_lib, harness_native_lib, harness_lib,
        builtin_libs['th09'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th095native',
      'replay/th095/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th095_main_lib, th095_harness_lib, th095_lib, harness_native_lib, harness_lib,
        builtin_libs['th095'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th10native',
      'replay/th10/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th10_main_lib, th10_harness_lib, th10_lib, harness_native_lib, harness_lib,
        builtin_libs['th10'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th11native',
      'replay/th11/native_port.c',
      implicit_include_directories: false,
      link_with: [
        th11_main_lib, th11_harness_lib, th11_lib, harness_native_lib, harness_lib,
        builtin_libs['th11'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    # Each game's dosbox backend is a program and a library, which run inside
    # the opentouhou-dosbox-x image (replay/dosbox/dosbox.h) with the
    # dosbox-x.conf beside them. dostest is the backend's own test game.
    if host_machine.system() == 'linux'
      configure_file(
        input: 'replay/dosbox/dosbox-x.conf',
        output: 'dosbox-x.conf',
        copy: true,
      )
      dosbox_deps = external_deps + [cc_libm]
      dosbox_export = files('replay/dosbox/export.map')
      executable(
        'dostestdosbox',
        'replay/dosbox/launch.c',
        'replay/dosbox/test/main.c',
        implicit_include_directories: false,
        link_with: [harness_lib],
        dependencies: dosbox_deps,
      )
      shared_library(
        'dostestdosbox',
        'replay/dosbox/test/attach.c',
        'replay/dosbox/test/port.c',
        name_prefix: '',
        implicit_include_directories: false,
        link_with: [harness_dosbox_lib, harness_lib],
        link_args: ['-Wl,--version-script=' + dosbox_export[0].full_path()],
        link_depends: dosbox_export,
        dependencies: dosbox_deps,
      )
      pc98_font_bmp = executable(
        'pc98_font_bmp',
        'replay/dosbox/font_bmp.c',
        implicit_include_directories: false,
        link_with: [core_text_lib, core_image_lib, core_io_lib, core_base_lib],
        dependencies: dosbox_deps,
      )
      th02_dosbox_font = custom_target(
        'th02_dosbox_font',
        input: files(
          'data/fonts/shnmk16.bdf',
          'data/fonts/shnm8x16r.bdf',
        ),
        output: 'th02-font.bmp',
        command: [pc98_font_bmp, '@INPUT0@', '@INPUT1@', '@OUTPUT@'],
      )
      executable(
        'th02dosbox',
        'replay/dosbox/launch.c',
        'replay/th02/dosbox_main.c',
        implicit_include_directories: false,
        link_with: [harness_lib],
        dependencies: dosbox_deps,
        link_depends: th02_dosbox_font,
      )
      shared_library(
        'th02dosbox',
        'replay/th02/dosbox_port.c',
        name_prefix: '',
        implicit_include_directories: false,
        link_with: [th02_harness_lib, pc98_vsync_lib, harness_dosbox_lib, harness_lib],
        link_args: ['-Wl,--version-script=' + dosbox_export[0].full_path()],
        link_depends: dosbox_export,
        dependencies: dosbox_deps + [core_dep],
      )
      th03_launcher_object = custom_target(
        'th03_launcher_object', input: 'replay/th03/launch.S', output: 'th03-launch.o',
        command: [find_program('clang'), '--target=i386-none-elf', '-c', '@INPUT@', '-o', '@OUTPUT@'],
      )
      th03_launcher = custom_target(
        'th03_launcher', input: th03_launcher_object, output: 'th03-launch.com',
        command: [find_program('objcopy'), '-O', 'binary', '-j', '.text', '@INPUT@', '@OUTPUT@'],
      )
      th03_launcher_source = custom_target(
        'th03_launcher_source', input: th03_launcher, output: 'th03_launcher.c',
        command: [python3, embed_binary, '@OUTPUT@', 'g_Th03Launcher', '@INPUT@'],
      )
      th03_dosbox_font = custom_target(
        'th03_dosbox_font',
        input: files(
          'data/fonts/shnmk16.bdf',
          'data/fonts/shnm8x16r.bdf',
        ),
        output: 'th03-font.bmp',
        command: [pc98_font_bmp, '@INPUT0@', '@INPUT1@', '@OUTPUT@'],
      )
      executable(
        'th03dosbox',
        'replay/dosbox/launch.c',
        'replay/th03/dosbox_main.c',
        implicit_include_directories: false,
        link_with: [harness_lib],
        dependencies: dosbox_deps,
        link_depends: th03_dosbox_font,
      )
      shared_library(
        'th03dosbox', 'replay/th03/dosbox_port.c', th03_launcher_source,
        name_prefix: '',
        implicit_include_directories: false,
        link_with: [th03_harness_lib, pc98_vsync_lib, harness_dosbox_lib, harness_lib],
        link_args: ['-Wl,--version-script=' + dosbox_export[0].full_path()],
        link_depends: dosbox_export,
        dependencies: dosbox_deps + [core_dep],
      )
      th04_dosbox_font = custom_target(
        'th04_dosbox_font',
        input: files(
          'data/fonts/shnmk16.bdf',
          'data/fonts/shnm8x16r.bdf',
        ),
        output: 'th04-font.bmp',
        command: [pc98_font_bmp, '@INPUT0@', '@INPUT1@', '@OUTPUT@'],
      )
      executable(
        'th04dosbox',
        'replay/dosbox/launch.c',
        'replay/th04/dosbox_main.c',
        implicit_include_directories: false,
        link_with: [harness_lib],
        dependencies: dosbox_deps,
        link_depends: th04_dosbox_font,
      )
      shared_library(
        'th04dosbox', 'replay/th04/dosbox_port.c',
        name_prefix: '',
        implicit_include_directories: false,
        link_with: [th04_harness_lib, pc98_vsync_lib, harness_dosbox_lib, harness_lib],
        link_args: ['-Wl,--version-script=' + dosbox_export[0].full_path()],
        link_depends: dosbox_export,
        dependencies: dosbox_deps + [core_dep],
      )
      th05_dosbox_font = custom_target(
        'th05_dosbox_font',
        input: files(
          'data/fonts/shnmk16.bdf',
          'data/fonts/shnm8x16r.bdf',
        ),
        output: 'th05-font.bmp',
        command: [pc98_font_bmp, '@INPUT0@', '@INPUT1@', '@OUTPUT@'],
      )
      executable(
        'th05dosbox',
        'replay/dosbox/launch.c',
        'replay/th05/dosbox_main.c',
        implicit_include_directories: false,
        link_with: [harness_lib],
        dependencies: dosbox_deps,
        link_depends: th05_dosbox_font,
      )
      shared_library(
        'th05dosbox', 'replay/th05/dosbox_port.c',
        name_prefix: '',
        implicit_include_directories: false,
        link_with: [th05_harness_lib, pc98_vsync_lib, harness_dosbox_lib, harness_lib],
        link_args: ['-Wl,--version-script=' + dosbox_export[0].full_path()],
        link_depends: dosbox_export,
        dependencies: dosbox_deps + [core_dep],
      )
      th01_dosbox_font = custom_target(
        'th01_dosbox_font',
        input: files(
          'data/fonts/shnmk16.bdf',
          'data/fonts/shnm8x16r.bdf',
        ),
        output: 'th01-font.bmp',
        command: [pc98_font_bmp, '@INPUT0@', '@INPUT1@', '@OUTPUT@'],
      )
      executable(
        'th01dosbox',
        'replay/dosbox/launch.c',
        'replay/th01/dosbox_main.c',
        implicit_include_directories: false,
        link_with: [harness_lib],
        dependencies: dosbox_deps,
        link_depends: th01_dosbox_font,
      )
      shared_library(
        'th01dosbox',
        'replay/th01/dosbox_port.c',
        'replay/th01/dosbox_state.c',
        'replay/th01/harness.c',
        name_prefix: '',
        implicit_include_directories: false,
        link_with: [pc98_vsync_lib, harness_dosbox_lib, harness_lib],
        link_args: ['-Wl,--version-script=' + dosbox_export[0].full_path()],
        link_depends: dosbox_export,
        dependencies: dosbox_deps,
      )
    endif
    # Each game's recorder plays a practice stage with the bot to make a
    # new replay file.
    executable(
      'th01record',
      'replay/th01/recorder.c',
      implicit_include_directories: false,
      link_with: [
        bot_lib, core_host_fonts_lib, th01_program_lib, th01_harness_lib, th01_lib, core_hash_lib, harness_lib,
        builtin_libs['th01'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th02record',
      'replay/th02/recorder.c',
      implicit_include_directories: false,
      link_with: [
        bot_lib, core_host_fonts_lib, th02_main_lib, th02_harness_lib, th02_lib, harness_lib,
        builtin_libs['th02'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th04record',
      'replay/th04/recorder.c',
      implicit_include_directories: false,
      link_with: [
        bot_lib, core_host_fonts_lib, th04_main_lib, th04_harness_lib, th04_lib, harness_lib,
        builtin_libs['th04'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th05record',
      'replay/th05/recorder.c',
      implicit_include_directories: false,
      link_with: [
        bot_lib, core_host_fonts_lib, th05_main_lib, th05_harness_lib, th05_lib, harness_lib,
        builtin_libs['th05'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th06record',
      'replay/th06/recorder.c',
      implicit_include_directories: false,
      link_with: [
        bot_lib, core_host_fonts_lib, th06_main_lib, th06_harness_lib, th06_lib,
        builtin_libs['th06'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th07record',
      'replay/th07/recorder.c',
      implicit_include_directories: false,
      link_with: [
        bot_lib, core_host_fonts_lib, th07_main_lib, th07_harness_lib, th07_lib,
        builtin_libs['th07'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th08record',
      'replay/th08/recorder.c',
      implicit_include_directories: false,
      link_with: [
        bot_lib, core_host_fonts_lib, th08_main_lib, th08_harness_lib, th08_lib,
        builtin_libs['th08'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
    executable(
      'th09record',
      'replay/th09/recorder.c',
      implicit_include_directories: false,
      link_with: [
        bot_lib, core_host_fonts_lib, th09_main_lib, th09_harness_lib, th09_lib,
        builtin_libs['th09'],
      ],
      dependencies: [core_dep, sdl3] + external_deps,
      win_subsystem: 'console',
    )
  endif
endif

if build_othpatch
  # othpatch downloads patches. It is a program on core alone, and
  # the only one that links curl.
  subdir('src/othpatch')
  executable(
    'othpatch',
    othpatch_entry,
    implicit_include_directories: false,
    link_with: othpatch_libs,
    dependencies: othpatch_deps + external_deps,
    link_args: host_machine.system() == 'windows' ? ['-municode'] : [],
    win_subsystem: 'console',
  )
endif

# A cross build builds the tests only for Windows, where they run outside
# the build image.
if not meson.is_cross_build() or host_machine.system() == 'windows'
  subdir('tests')
endif
