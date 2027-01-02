# The tests of core/base, core/args, core/hash, core/json, core/io and
# core/archive are in the suite core. Every build runs them, whatever
# programs it has; the rest of core needs the libraries of the games, the
# same guard tests/meson.build uses before it reaches this subdir's
# callers.

foreach part : [
  'arena',
  'array',
  'cp932',
  'hash_map',
  'hook',
  'log',
  'log_fatal_handler',
  'memory',
  'result',
  'string',
]
  test(
    'core/base/' + part,
    executable(
      'test_' + part,
      'test_' + part + '.c',
      implicit_include_directories: false,
      link_with: core_base_lib,
    ),
    suite: ['unit', 'core'],
  )
endforeach

# The self-test of the harness in tests/test.c: a skip ends only its case,
# the other cases still run, and the exit status is 1 when any case
# failed, 77 when none failed and one skipped, 0 otherwise.
foreach name, run : {
  'skip': {
    'args': [],
    'status': '77',
    'lines': [
      '  PASS  passes',
      '  SKIP  skips_in_a_helper',
      '  PASS  passes_too',
      '2 passed, 0 failed, 1 skipped',
    ],
  },
  'fail': {
    'args': ['-DM_FAIL'],
    'status': '1',
    'lines': [
      '  PASS  passes',
      '  SKIP  skips_in_a_helper',
      '  FAIL  fails',
      '  FAIL  fails_and_then_skips',
      '  PASS  passes_too',
      '2 passed, 2 failed, 1 skipped',
    ],
  },
}
  test(
    'core/runner/' + name,
    python,
    args: [expect_run, run['status']] + run['lines'] + [
      '--',
      executable(
        'test_runner_' + name,
        'test_runner.c',
        implicit_include_directories: false,
        c_args: run['args'],
        link_with: core_base_lib,
      ),
    ],
    suite: ['unit', 'core'],
  )
endforeach

# Each part of core/hash has a test named after it.
foreach part : [
  'crc32',
  'sha1',
  'sha256',
]
  test(
    'core/hash/' + part,
    executable(
      'test_' + part,
      'test_' + part + '.c',
      implicit_include_directories: false,
      link_with: [core_hash_lib, core_base_lib],
    ),
    suite: ['unit', 'core'],
  )
endforeach

test(
  'core/args',
  executable(
    'test_core_args',
    'test_core_args.c',
    implicit_include_directories: false,
    link_with: [core_args_lib, core_base_lib],
  ),
  suite: ['unit', 'core'],
)

test(
  'core/net/udp',
  executable(
    'test_core_net_udp',
    'net/test_core_net_udp.c',
    implicit_include_directories: false,
    link_with: [core_base_lib],
    dependencies: [core_net_dep],
  ),
  suite: ['unit', 'core'],
)

test(
  'core/archive/hdi',
  executable(
    'test_archive_hdi',
    'test_archive_hdi.c',
    implicit_include_directories: false,
    link_with: [core_archive_lib, core_io_lib, core_base_lib, hdi_builder_lib],
    dependencies: [sdl3],
  ),
  suite: ['unit', 'core'],
)

test(
  'core/archive/zip',
  executable(
    'test_archive_zip',
    'test_archive_zip.c',
    implicit_include_directories: false,
    link_with: [
      core_archive_lib, core_hash_lib, core_io_lib, core_base_lib,
      zip_builder_lib,
    ],
    dependencies: [zlib, sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'archive_zip'},
  suite: ['unit', 'core'],
)

# Each part of core/json has a test named after it.
foreach part : [
  'build',
  'get',
  'index',
  'merge',
  'parse',
  'write',
]
  test(
    'core/json/' + part,
    executable(
      'test_json_' + part,
      'test_json_' + part + '.c',
      implicit_include_directories: false,
      link_with: [core_json_lib, core_io_lib, core_base_lib]
        + (part != 'parse' ? [test_json_lib] : []),
      dependencies: [sdl3],
    ),
    suite: ['unit', 'core'],
  )
endforeach

# Each part of core/io has tests named after it. A test that works with
# files does so in its own directory inside the build directory, which is
# also its user directory.
foreach name : [
  'file',
  'locale',
  'path',
  'reader',
  'reader_file',
  'reader_owned_buffer',
  'system_path',
  'writer',
  'writer_file',
]
  test(
    'core/io/' + name,
    executable(
      'test_' + name,
      'test_' + name + '.c',
      implicit_include_directories: false,
      link_with: [core_io_lib, core_base_lib],
      dependencies: [sdl3],
    ),
    env: {
      'TEST_DIR': tests_tmp / name,
      'XDG_DATA_HOME': tests_tmp / name,
    },
    suite: ['unit', 'core'],
  )
endforeach

# These tests do something fatal. Each passes only when the program
# aborts with a fatal error that contains the given text.
foreach name, expected : {
  'core/base/allocator_failure': 'Out of memory allocating 8 bytes',
  'core/base/arena_full': 'Arena test is full',
  'core/base/array_out_of_range': 'Assertion failed: index >= 0 && index < array->count',
  'core/base/assert': 'Assertion failed: EXIT_SUCCESS == 1',
  'core/base/memory_overflow': 'elements of 3 bytes is too large',
  'core/io/reader_borrow_file': 'Assertion failed: reader->file == nullptr',
  'core/io/reader_buffer_null': 'Assertion failed: data != nullptr || size == 0',
  'core/io/writer_closed': 'Assertion failed: M_IsOpen(writer)',
  'core/io/writer_seek_past_end': 'Assertion failed: position <= writer->size',
  'core/io/writer_take_file': 'Assertion failed: writer->file == nullptr',
}
  part = name.split('/')[-1]
  test(
    name,
    python,
    args: [
      expect_fatal,
      expected,
      executable(
        'test_' + part,
        'test_' + part + '.c',
        implicit_include_directories: false,
        link_with: [core_io_lib, core_base_lib],
        dependencies: [test_deps],
      ),
    ],
    suite: ['unit', 'core'],
  )
endforeach

test(
  'core/args/bad_rule',
  python,
  args: [
    expect_fatal,
    'args: rule names --slow, which tool lacks',
    executable(
      'test_core_args_bad_rule',
      'test_core_args_bad_rule.c',
      implicit_include_directories: false,
      link_with: [core_args_lib, core_base_lib],
    ),
  ],
  suite: ['unit', 'core'],
)

# Each case breaks a schema in its own way, which the parse finds fatal.
core_args_fatal = executable(
  'test_core_args_fatal',
  'test_core_args_fatal.c',
  implicit_include_directories: false,
  link_with: [core_args_lib, core_base_lib],
)
foreach case, expected : {
  'same_short': 'args: tool: --quick (tables[0]) and --fast (the schema) both take -f',
  'same_name': 'args: tool: --fast (tables[0]) and --fast (the schema) both take --fast',
  'help_short': 'args: tool: --hint (tables[0]) and --help (the parser) both take -h',
  'help_name': 'args: tool: --help (tables[0]) and --help (the parser) both take --help',
  'no_out': 'args: tool: tables[0] fills no struct',
  'bare_rules': 'args: tool: the schema: rules and their count disagree',
  'bare_table_rules': 'args: tool: tables[0]: rules and their count disagree',
  'tables_no_count': 'args: tool: the schema: tables and their count disagree',
  'options_no_count': 'args: tool: the schema: options and their count disagree',
  'table_options_no_count': 'args: tool: tables[0]: options and their count disagree',
}
  test(
    'core/args/fatal/' + case,
    python,
    args: [expect_fatal, expected, core_args_fatal, case],
    suite: ['unit', 'core'],
  )
endforeach

# The tests of core/os.
test(
  'core/os/folders',
  executable(
    'test_folders',
    'test_folders.c',
    implicit_include_directories: false,
    link_with: [core_os_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3],
  ),
  env: {
    'TEST_DIR': tests_tmp / 'folders',
    'XDG_DATA_HOME': tests_tmp / 'folders',
  },
  suite: 'unit',
)

test(
  'core/os/fatal',
  executable(
    'test_fatal',
    'test_fatal.c',
    '../../src/core/os/fatal.c',
    '../../src/core/os/log_file.c',
    implicit_include_directories: false,
    link_with: [core_io_lib, core_base_lib],
    dependencies: [sdl3],
  ),
  suite: 'unit',
)

test(
  'core/os/log_file',
  executable(
    'test_log_file',
    'test_log_file.c',
    '../../src/core/os/log_file.c',
    implicit_include_directories: false,
    link_with: [core_io_lib, core_base_lib],
    dependencies: [sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'log_file'},
  suite: 'unit',
)

if build_games
  # The tests of core/scene.
  test(
    'core/scene',
    executable(
      'test_scene',
      'test_scene.c',
      '../gfx_recorder.c',
      implicit_include_directories: false,
      link_with: [
        core_scene_lib, core_gfx_lib, core_image_lib, core_math_lib, test_lib,
        core_base_lib,
      ],
      dependencies: [test_deps, cc_libm],
    ),
    suite: 'unit',
  )

  # Scene_Init stops at a row that sets no move or two.
  foreach part : ['no_move', 'two_moves']
    test(
      'core/scene_' + part,
      python,
      args: [
        expect_fatal,
        'Assertion failed: (edge->switch_to != SCENE_NONE)',
        executable(
          'test_scene_' + part,
          'test_scene_' + part + '.c',
          implicit_include_directories: false,
          link_with: [
            core_scene_lib, core_gfx_lib, core_image_lib, core_math_lib,
            core_base_lib,
          ],
          dependencies: [cc_libm],
        ),
      ],
      suite: 'unit',
    )
  endforeach

  test(
    'core/audio/device',
    executable(
      'test_audio_device',
      'test_audio_device.c',
      implicit_include_directories: false,
      link_with: [core_audio_lib, core_io_lib, core_base_lib],
      dependencies: [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
    ),
    env: {'SDL_AUDIO_DRIVER': 'dummy'},
    suite: 'unit',
  )

  # The audio backend fake compiles once, for every audio test.
  test_audio_backend_fake = static_library(
    'test_audio_backend_fake',
    '../audio_backend_fake.c',
    implicit_include_directories: false,
    dependencies: [sdl3],
    build_by_default: false,
  ).extract_all_objects(recursive: false)
  foreach part : ['audio', 'audio_decoder', 'audio_resampler', 'audio_live']
    part_exe = executable(
      'test_' + part,
      'test_' + part + '.c',
      objects: test_audio_backend_fake,
      implicit_include_directories: false,
      link_with: [core_audio_lib, core_io_lib, core_base_lib],
      dependencies: [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
    )
    test('core/' + part.replace('_', '/'), part_exe, suite: 'unit')
  endforeach

  test(
    'core/audio/zip',
    executable(
      'test_audio_zip',
      'test_audio_zip.c',
      objects: test_audio_backend_fake,
      implicit_include_directories: false,
      link_with: [
        core_audio_lib, core_archive_lib, core_hash_lib, core_io_lib, core_base_lib,
        zip_builder_lib,
      ],
      dependencies: [sdl3, zlib, avcodec, avutil, avformat, swresample, cc_libm],
    ),
    suite: 'unit',
  )
  # Each part of core/math has a test named after it, linking the sources
  # directly like core/base's tests do.
  foreach part : [
    'common',
    'mat4',
    'vec',
    'x87',
  ]
    test(
      'core/math/' + part,
      executable(
        'test_' + part,
        'test_' + part + '.c',
        implicit_include_directories: false,
        link_with: [core_math_lib, core_base_lib],
        dependencies: [cc_libm],
      ),
      suite: 'unit',
    )
  endforeach

  # The x87 comparison test only builds on x86 with a compiler that supports
  # GCC's inline asm; test_x87_asm.c itself is a no-op test elsewhere.
  test(
    'core/math/x87_asm',
    executable(
      'test_x87_asm',
      'test_x87_asm.c',
      implicit_include_directories: false,
      link_with: [core_math_lib, core_base_lib],
      dependencies: [cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/config',
    executable(
      'test_config',
      'test_config.c',
      implicit_include_directories: false,
      link_with: [
        test_json_lib, core_config_lib, core_json_lib, core_ini_lib,
        core_io_lib, core_base_lib,
      ],
      dependencies: [sdl3],
    ),
    suite: 'unit',
  )

  test(
    'core/image/pixels',
    executable(
      'test_image_pixels',
      'test_image_pixels.c',
      implicit_include_directories: false,
      link_with: [core_image_lib, core_base_lib],
      dependencies: [avcodec, avutil, swscale, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/image/codec',
    executable(
      'test_image_codec',
      'test_image_codec.c',
      implicit_include_directories: false,
      link_with: [core_image_lib, core_io_lib, core_base_lib, core_hash_lib],
      dependencies: [avcodec, avutil, swscale, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/ini',
    executable(
      'test_ini',
      'test_ini.c',
      implicit_include_directories: false,
      link_with: [core_ini_lib, core_io_lib, core_base_lib],
      dependencies: [sdl3],
    ),
    env: {
      'TEST_DIR': tests_tmp / 'ini',
      'XDG_DATA_HOME': tests_tmp / 'ini',
    },
    suite: 'unit',
  )

  test(
    'core/input',
    executable(
      'test_input',
      'test_input.c',
      '../input_backend_fake.c',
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
    'core/vfs',
    executable(
      'test_vfs',
      'test_vfs.c',
      implicit_include_directories: false,
      link_with: [core_vfs_lib, core_io_lib, core_base_lib],
      dependencies: [test_deps],
    ),
    suite: 'unit',
  )

  test(
    'core/toml',
    executable(
      'test_toml',
      'test_toml.c',
      implicit_include_directories: false,
      link_with: [core_toml_lib, core_base_lib],
      dependencies: [test_deps],
    ),
    suite: 'unit',
  )

  test(
    'core/text/translation',
    executable(
      'test_translation',
      'test_translation.c',
      implicit_include_directories: false,
      link_with: [core_translation_lib, core_vfs_lib, core_io_lib, core_base_lib],
      dependencies: [test_deps],
    ),
    suite: 'unit',
  )

  test(
    'core/archive',
    executable(
      'test_archive',
      'test_archive.c',
      implicit_include_directories: false,
      link_with: [core_archive_lib, core_vfs_lib, core_io_lib, core_base_lib],
      dependencies: [test_deps],
    ),
    suite: 'unit',
  )

  test(
    'core/vfs/mount_dir',
    executable(
      'test_vfs_mount_dir',
      'test_vfs_mount_dir.c',
      implicit_include_directories: false,
      link_with: [core_vfs_lib, core_io_lib, core_base_lib],
      dependencies: [sdl3],
    ),
    env: {
      'TEST_DIR': tests_tmp / 'vfs_mount_dir',
      'XDG_DATA_HOME': tests_tmp / 'vfs_mount_dir',
    },
    suite: 'unit',
  )

  test(
    'core/input/duplicate_action',
    python,
    args: [
      expect_fatal,
      'input: action "shoot" is in two schemas',
      executable(
        'test_input_duplicate_action',
        'test_input_duplicate_action.c',
        '../input_backend_fake.c',
        implicit_include_directories: false,
        link_with: [
          core_input_lib, core_config_lib, core_ini_lib, core_io_lib,
          core_base_lib,
        ],
        dependencies: [sdl3],
      ),
    ],
    suite: 'unit',
  )

  # Each of these files compiles, and fails to compile with BREAK defined,
  # which shows that the container macros reject a value of the wrong type.
  compile_fail_args = root_include + ['-Werror']
  foreach name : [
    'array_item_type',
    'array_slice_type',
    'config_bool_on_float_field',
    'config_float_on_int_field',
    'hash_map_key_type',
    'hash_map_value_type',
    'input_button_on_float_field',
    'input_stick_on_bool_field',
    'input_stick_with_gap',
  ]
    source = files('../compile_fail' / name + '.c')
    if not cc.compiles(source, args: compile_fail_args, name: name)
      error('tests/compile_fail/' + name + '.c does not compile')
    endif
    if cc.compiles(source, args: compile_fail_args + ['-DBREAK'], name: name + ' with BREAK')
      error('tests/compile_fail/' + name + '.c compiles with BREAK')
    endif
  endforeach

  test(
    'core/gfx',
    executable(
      'test_gfx',
      'test_gfx.c',
      implicit_include_directories: false,
      link_with: [core_gfx_lib, core_image_lib, core_math_lib, core_base_lib],
      dependencies: [cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/gfx/object',
    executable(
      'test_gfx_object',
      'test_gfx_object.c',
      implicit_include_directories: false,
      link_with: [core_gfx_lib, core_image_lib, core_math_lib, core_base_lib],
      dependencies: [cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/gfx/duplicate_id',
    python,
    args: [
      expect_fatal,
      'Assertion failed: !duplicate',
      executable(
        'test_gfx_duplicate_id',
        'test_gfx_duplicate_id.c',
        implicit_include_directories: false,
        link_with: [core_gfx_lib, core_image_lib, core_math_lib, core_base_lib],
        dependencies: [cc_libm],
      ),
    ],
    suite: 'unit',
  )

  # The pixel tests need an OpenGL driver, so they are built here and run
  # outside the Docker image (see docs/BUILDING.md).
  executable(
    'test_gfx_gl',
    'test_gfx_gl.c',
    implicit_include_directories: false,
    link_with: [
      core_gfx_gl_lib, core_gfx_lib, core_image_lib, core_math_lib,
      core_base_lib,
    ],
    dependencies: [sdl3, avcodec, avutil, swscale, cc_libm],
  )

  # Times one interpolated present on the null backend and on OpenGL. It
  # runs by hand, outside Docker, as the pixel tests do.
  benchmark(
    'core/gfx/present',
    executable(
      'bench_gfx_present',
      'bench_gfx_present.c',
      implicit_include_directories: false,
      link_with: [
        core_gfx_gl_lib, core_gfx_lib, core_image_lib, core_math_lib,
        core_base_lib,
      ],
      dependencies: [sdl3, avcodec, avutil, swscale, cc_libm],
    ),
  )

  foreach variant : [
    ['core/text', 'test_text', []],
    ['core/text/ms_gothic', 'test_text_ms', ['-DTEST_MS_GOTHIC']],
  ]
    test(
      variant[0],
      executable(
        variant[1],
        'test_text.c',
        c_args: variant[2],
        implicit_include_directories: false,
        link_with: [
          core_text_lib, core_image_lib, core_io_lib, core_base_lib,
          test_fonts_lib,
        ],
        dependencies: [sdl3_ttf, sdl3, freetype, text_system, cc_libm],
      ),
      suite: 'unit',
      env: {
        'TEST_DIR': tests_tmp / variant[1],
        'TEST_FONT_DIR': meson.project_source_root() / 'data' / 'fonts',
      },
    )
  endforeach

  # The test stands in for the system's fonts, so it links no backend of
  # them.
  test(
    'core/text/font_registry',
    executable(
      'test_font_registry',
      'test_font_registry.c',
      implicit_include_directories: false,
      link_with: [
        core_text_lib, core_image_lib, core_io_lib, core_base_lib,
        test_fonts_lib,
      ],
      dependencies: [sdl3_ttf, sdl3, cc_libm],
    ),
    suite: 'unit',
    env: {
      'TEST_FONT_DIR': meson.project_source_root() / 'data' / 'fonts',
    },
  )

  test(
    'core/text/font_rom',
    executable(
      'test_font_rom',
      'test_font_rom.c',
      implicit_include_directories: false,
      link_with: [core_text_lib, core_image_lib, core_io_lib, core_base_lib],
      dependencies: [sdl3_ttf, sdl3, text_system, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/text/ligatures',
    executable(
      'test_text_ligatures',
      'test_text_ligatures.c',
      implicit_include_directories: false,
      link_with: [core_text_lib, core_base_lib],
      dependencies: [sdl3_ttf, sdl3, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/text/cff_flatten',
    executable(
      'test_text_cff_flatten',
      'test_text_cff_flatten.c',
      implicit_include_directories: false,
      link_with: [core_text_lib, core_base_lib],
      dependencies: [sdl3_ttf, sdl3, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/text/cff_scan',
    executable(
      'test_text_cff_scan',
      'test_text_cff_scan.c',
      implicit_include_directories: false,
      link_with: [core_text_lib, core_base_lib],
      dependencies: [sdl3_ttf, sdl3, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/text/cff_bold',
    executable(
      'test_text_cff_bold',
      'test_text_cff_bold.c',
      implicit_include_directories: false,
      link_with: [core_text_lib, core_image_lib, core_io_lib, core_base_lib],
      dependencies: [sdl3_ttf, sdl3, freetype, text_system, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/text/tt_scan',
    executable(
      'test_text_tt_scan',
      'test_text_tt_scan.c',
      implicit_include_directories: false,
      link_with: [core_text_lib, core_base_lib],
      dependencies: [sdl3_ttf, sdl3, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/text/cff_hints',
    executable(
      'test_text_cff_hints',
      'test_text_cff_hints.c',
      implicit_include_directories: false,
      link_with: [core_text_lib, core_base_lib],
      dependencies: [sdl3_ttf, sdl3, freetype, cc_libm],
    ),
    suite: 'unit',
  )

  test(
    'core/text/font_rom_cells',
    executable(
      'test_font_rom_cells',
      'test_font_rom_cells.c',
      implicit_include_directories: false,
      link_with: [core_text_lib, core_image_lib, core_io_lib, core_base_lib],
      dependencies: [sdl3_ttf, sdl3, text_system, cc_libm],
    ),
    suite: 'unit',
  )
endif
