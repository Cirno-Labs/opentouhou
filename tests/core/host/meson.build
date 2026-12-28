node = find_program('node', required: false)
if node.found()
  test(
    'packaging/web/data',
    node,
    args: ['--test', files(
      '../../packaging/test_data.cjs',
      '../../web/test_audio.cjs',
    )],
    suite: ['unit', 'tools'],
  )
endif

test(
  'core/host/requests',
  executable(
    'test_requests',
    'test_requests.c',
    '../../input_backend_fake.c',
    '../../../src/core/host/requests.c',
    implicit_include_directories: false,
    link_with: [
      core_input_lib, core_config_lib, core_ini_lib, core_io_lib,
      core_base_lib,
    ],
    dependencies: [sdl3],
  ),
  suite: 'unit',
)

test(
  'core/host/null',
  executable(
    'test_null',
    'test_null.c',
    '../../input_backend_fake.c',
    objects: test_host_fake,
    implicit_include_directories: false,
    link_with: test_lib,
    dependencies: [core_dep, sdl3],
  ),
  suite: 'unit',
)

# The tests include the SDL host's parts, so they compile against the
# sources directly instead of the library.
test(
  'core/host/sdl/clock',
  executable(
    'test_clock',
    'test_clock.c',
    '../../../src/core/host/sdl/clock.c',
    implicit_include_directories: false,
    link_with: test_lib,
    dependencies: [sdl3],
  ),
  suite: 'unit',
)

test(
  'core/host/sdl/data',
  executable(
    'test_data',
    'test_data.c',
    '../../../src/core/host/sdl/data.c',
    implicit_include_directories: false,
    link_with: [
      core_vfs_lib, core_archive_lib, core_hash_lib, core_io_lib,
      core_base_lib, zip_builder_lib, hdi_builder_lib,
    ],
    dependencies: [zlib, sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'host_data'},
  suite: 'unit',
)

# Runs the SDL host's start up to the data check, which fails before SDL
# opens a window.
test(
  'core/host/sdl/run',
  executable(
    'test_run',
    'test_run.c',
    implicit_include_directories: false,
    link_with: [test_lib, mods_lib, builtin_libs['th06'], zip_builder_lib],
    dependencies: [core_host_sdl_dep, sdl3],
  ),
  env: {
    'TEST_DIR': tests_tmp / 'host_run',
    'SDL_VIDEODRIVER': 'dummy',
  },
  suite: 'unit',
)

test(
  'core/host/sdl/screenshot',
  executable(
    'test_screenshot',
    'test_screenshot.c',
    '../../../src/core/host/sdl/screenshot.c',
    implicit_include_directories: false,
    link_with: [core_image_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3],
  ),
  suite: 'unit',
  env: ['TEST_DIR=' + tests_tmp / 'screenshot'],
)

executable(
  'test_clocks',
  'test_clocks.c',
  implicit_include_directories: false,
  link_with: [test_lib, mods_lib, builtin_libs['th06']],
  dependencies: [core_host_sdl_dep, sdl3],
)

executable(
  'test_save_settings',
  'test_save_settings.c',
  implicit_include_directories: false,
  link_with: [test_lib, mods_lib, builtin_libs['th06']],
  dependencies: [core_host_sdl_dep, sdl3],
)

test(
  'core/host/sdl/fonts',
  executable(
    'test_fonts',
    'test_fonts.c',
    c_args: [
      '-DTEST_BUILTIN_FONTS=' + (get_option('font') == 'none' ? 'false' : 'true'),
    ],
    implicit_include_directories: false,
    link_with: [
      core_host_fonts_lib, builtin_libs['th06'], core_archive_lib, core_vfs_lib, core_text_lib,
      core_image_lib, core_hash_lib, core_io_lib, core_base_lib, test_fonts_lib,
    ],
    dependencies: [sdl3_ttf, sdl3, zlib, text_system, cc_libm],
  ),
  suite: 'unit',
  env: {
    'TEST_DIR': tests_tmp / 'host_fonts',
    'TEST_FONT_DIR': meson.project_source_root() / 'data' / 'fonts',
  },
)
