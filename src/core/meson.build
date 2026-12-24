# Reads sources.txt into core_sources, a list of sources by library.
# sources.txt lists only the libraries that replay/retail's own project
# builds too; the others list their sources here.
core_sources = {}
core_library = ''
foreach line : import('fs').read('sources.txt').split('\n')
  if line.startswith('[')
    core_library = line.strip('[]')
    core_sources += {core_library: []}
  elif line != '' and not line.startswith('#')
    core_sources += {core_library: core_sources[core_library] + [line]}
  endif
endforeach

# core/math uses sqrtf, floorf, trunc and friends from the C library (never
# its trig or atan2, which core/math/libm vendors instead). GCC's libm is a
# separate archive on Linux; MinGW folds it into the C library, so there is
# nothing to find there.
cc_libm = meson.get_compiler('c').find_library('m', required: false)

# core/base needs nothing but the C library, so it is built without SDL and
# the tests link it alone.
core_base_lib = static_library(
  'core_base',
  core_sources['base'],
  implicit_include_directories: false,
)

# core/args needs only core/base, so every program and the tests link it
# without SDL.
core_args_lib = static_library(
  'core_args',
  core_sources['args'],
  implicit_include_directories: false,
)

# core/hash needs only core/base, so the tests link it without SDL.
core_hash_lib = static_library(
  'core_hash',
  core_sources['hash'],
  implicit_include_directories: false,
)

# core/json needs core/base, and core/io for its writer, so the tests link
# it without SDL.
core_json_lib = static_library(
  'core_json',
  'json/build.c',
  'json/get.c',
  'json/index.c',
  'json/merge.c',
  'json/parse.c',
  'json/write.c',
  implicit_include_directories: false,
)

core_io_lib = static_library(
  'core_io',
  core_sources['io'],
  host_machine.system() == 'windows' ? 'io/backend_windows.c' : 'io/backend_posix.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)

# core/ini needs core/base and core/io, which needs SDL for its files.
core_ini_lib = static_library(
  'core_ini',
  core_sources['ini'],
  implicit_include_directories: false,
  dependencies: [sdl3],
)

# core/archive needs core/base, core/hash, core/io, zlib and core/vfs's
# types, so that othpatch can link it without core/vfs.
core_archive_lib = static_library(
  'core_archive',
  core_sources['archive'],
  implicit_include_directories: false,
  dependencies: [zlib],
)

# othpatch links core/base, core/json, core/io, core/ini and core/archive
# only, so a build of othpatch alone needs none of the libraries below.
# The folder rules, the log file and the fatal box serve every program, so
# othpatch links this library too. It needs core/base and core/io only.
core_os_lib = static_library(
  'core_os',
  'os/fatal.c',
  'os/folders.c',
  'os/log_file.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)

# The calls through the host that Host_Use selects. It needs core/base only.
core_host_lib = static_library(
  'core_host',
  'host/table.c',
  implicit_include_directories: false,
)

# core/net needs core/base and the system's sockets: Winsock on Windows.
# The browser has none, so its backend only fails.
if host_machine.system() == 'emscripten'
  net_backend = 'net/backend_web.c'
  net_system = dependency('', required: false)
elif host_machine.system() == 'windows'
  net_backend = 'net/backend_sockets.c'
  net_system = meson.get_compiler('c').find_library('ws2_32')
else
  net_backend = 'net/backend_sockets.c'
  net_system = dependency('', required: false)
endif
core_net_lib = static_library(
  'core_net',
  'net/udp.c',
  net_backend,
  implicit_include_directories: false,
)
core_net_dep = declare_dependency(
  link_with: core_net_lib,
  dependencies: net_system,
)

if not build_games
  subdir_done()
endif

# core/math needs only core/base, so the tests link it without SDL. The
# math/libm sources are a vendored double-precision libm (see
# math/libm/libm_internal.h), used only by math/x87.c.
core_math_lib = static_library(
  'core_math',
  'math/common.c',
  'math/libm/atan.c',
  'math/libm/atan2.c',
  'math/libm/cos.c',
  'math/libm/cos_kernel.c',
  'math/libm/rem_pio2.c',
  'math/libm/rem_pio2_large.c',
  'math/libm/sin.c',
  'math/libm/sin_kernel.c',
  'math/libm/tan.c',
  'math/libm/tan_kernel.c',
  'math/mat4.c',
  'math/vec.c',
  'math/x87.c',
  implicit_include_directories: false,
  dependencies: [cc_libm],
)

# core/config needs core/base, core/ini (and so core/io) and core/json, so
# the tests link it without SDL beyond what core/io needs.
core_config_lib = static_library(
  'core_config',
  'config.c',
  implicit_include_directories: false,
  link_with: core_json_lib,
)

# core/input's control names need only core/base, so the replay harness
# reads them without SDL.
core_input_names_lib = static_library(
  'core_input_names',
  core_sources['input_names'],
  implicit_include_directories: false,
)

# core/input needs core/base, core/ini and core/config, plus one platform
# backend chosen by the 'platform' option; the tests link state.c,
# bindings.c and names.c against input_backend_fake.c instead of a real
# backend.
input_backend_sources = {
  'sdl': 'input/backend_sdl.c',
}
core_input_lib = static_library(
  'core_input',
  'input/bindings.c',
  'input/state.c',
  input_backend_sources[get_option('platform')],
  implicit_include_directories: false,
  link_with: core_input_names_lib,
  dependencies: [sdl3],
)

core_vfs_lib = static_library(
  'core_vfs',
  core_sources['vfs'],
  implicit_include_directories: false,
  dependencies: [sdl3],
)

core_engine_file_lib = static_library(
  'core_engine_file',
  'engine_file.c',
  implicit_include_directories: false,
  link_with: [core_config_lib, core_json_lib, core_vfs_lib],
)

core_string_table_lib = static_library(
  'core_string_table',
  'text/string_table.c',
  implicit_include_directories: false,
  link_with: [core_vfs_lib],
)

core_translation_lib = static_library(
  'core_translation',
  'text/translation.c',
  implicit_include_directories: false,
  link_with: [core_string_table_lib],
)

core_text_overlay_lib = static_library(
  'core_text_overlay',
  'text/text_overlay.c',
  implicit_include_directories: false,
  link_with: [core_string_table_lib],
)

# core/text's font registry asks the system for installed fonts through
# GDI on Windows, CoreText on macOS and fontconfig elsewhere.
if host_machine.system() == 'windows'
  text_backend = 'text/backend_windows.c'
  text_system = meson.get_compiler('c').find_library('gdi32')
elif host_machine.system() == 'darwin'
  text_backend = 'text/backend_macos.c'
  text_system = dependency('appleframeworks', modules: ['CoreFoundation', 'CoreText'])
else
  text_backend = 'text/backend_fontconfig.c'
  text_system = dependency('', required: false)
endif

core_text_lib = static_library(
  'core_text',
  'text/font.c',
  'text/font_registry.c',
  'text/font_rom.c',
  'text/ligatures.c',
  'text/raster.c',
  'text/glyphs.c',
  'text/render.c',
  text_backend,
  implicit_include_directories: false,
  dependencies: [sdl3_ttf, sdl3, freetype, text_system, cc_libm],
)

# core/image needs core/base and core/io, plus libjpeg and FFmpeg;
# the tests link it without SDL beyond what core/io needs.
core_image_lib = static_library(
  'core_image',
  core_sources['image'],
  implicit_include_directories: false,
  dependencies: [avcodec, avutil, swscale, jpeg, cc_libm],
)

core_audio_lib = static_library(
  'core_audio',
  'audio/device.c',
  'audio/job.c',
  'audio/live.c',
  'audio/mixer.c',
  'audio/playback.c',
  'audio/sample.c',
  'audio/stream.c',
  'audio/decoder.c',
  'audio/resampler.c',
  host_machine.system() == 'emscripten' ? 'audio/backend_web.c' : 'audio/backend_sdl.c',
  implicit_include_directories: false,
  dependencies: [sdl3, avformat, avcodec, avutil, swresample, cc_libm],
)

# core/gfx batches, keeps the last two ticks and blends them
# without a GPU, so the tests link it alone. The OpenGL backend, with
# Gfx_Init, is a separate library.
core_gfx_lib = static_library(
  'core_gfx',
  'gfx/backend_null.c',
  'gfx/draw.c',
  'gfx/output.c',
  'gfx/texture.c',
  implicit_include_directories: false,
  dependencies: [cc_libm],
)

# The scene driver of every game. It needs core/base and core/gfx.
core_scene_lib = static_library(
  'core_scene',
  'scene.c',
  implicit_include_directories: false,
)

gfx_shaders = custom_target(
  'gfx_shaders',
  input: [
    'gfx/vertex.glsl',
    'gfx/fragment.glsl',
  ],
  output: 'gfx_shaders.h',
  command: [python3, files('../../tools/meson/embed_shader'), '@OUTPUT@', '@INPUT@'],
)

core_gfx_gl_lib = static_library(
  'core_gfx_gl',
  'gfx/backend_gl.c',
  gfx_shaders,
  implicit_include_directories: false,
  dependencies: [sdl3, cc_libm],
)

# Layers above core never see the headers of its external libraries.
core_dep = declare_dependency(
  link_with: [
    core_gfx_gl_lib, core_gfx_lib, core_input_lib, core_archive_lib,
    core_engine_file_lib, core_translation_lib, core_text_overlay_lib,
    core_string_table_lib,
    core_vfs_lib,
    core_config_lib, core_ini_lib, core_audio_lib, core_text_lib,
    core_image_lib, core_io_lib, core_json_lib, core_math_lib, core_args_lib,
    core_hash_lib, core_host_lib, core_base_lib,
  ],
  dependencies: [text_system, cc_libm],
)

core_host_sdl_lib = static_library(
  'core_host_sdl',
  'host/requests.c',
  'host/sdl/clock.c',
  'host/sdl/data.c',
  'host/sdl/files.c',
  'host/sdl/hotkeys.c',
  'host/sdl/input.c',
  'host/sdl/run.c',
  'host/sdl/screenshot.c',
  'host/sdl/settings.c',
  'host/sdl/window.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
)

# The fonts and built-in files of each game: the game executables and the
# native backends link them, with the game's built-in files.
core_host_fonts_lib = static_library(
  'core_host_fonts',
  'host/sdl/fonts.c',
  implicit_include_directories: false,
)

# The null host, for the programs and tests that run a game without the
# SDL host (see core/host/null.h).
core_host_null_files = files(
  'host/null.c',
  'host/requests.c',
  'host/sdl/data.c',
)

# The SDL host runs the game, so only a game executable links it. The
# harness's backends, the recorders and the tests select other hosts.
core_host_sdl_dep = declare_dependency(
  link_with: [core_host_sdl_lib, core_host_fonts_lib, core_os_lib],
  dependencies: core_dep,
)
