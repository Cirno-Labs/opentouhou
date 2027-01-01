test(
  'stg/note',
  executable(
    'test_note',
    'test_note.c',
    '../gfx_recorder.c',
    implicit_include_directories: false,
    link_with: [
      stg_note_lib, test_json_lib, core_config_lib, core_json_lib,
      core_io_lib, core_base_lib, core_gfx_lib, core_image_lib, test_fonts_lib,
    ],
    dependencies: [sdl3],
  ),
  env: {
    'TEST_DIR': tests_tmp / 'stg_note',
    'TEST_FONT_DIR': meson.project_source_root() / 'data' / 'fonts',
  },
  suite: 'unit',
)

test(
  'stg/msg',
  executable(
    'test_msg',
    'test_msg.c',
    implicit_include_directories: false,
    link_with: [
      msg_builder_lib, msg_check_lib, stg_msg_lib, core_vfs_lib, core_io_lib,
      core_base_lib,
    ],
    dependencies: [sdl3],
  ),
  suite: 'unit',
)

test(
  'stg/translator/script',
  executable(
    'test_translator_script',
    'test_translator_script.c',
    implicit_include_directories: false,
    link_with: [
      stg_translator_lib, stg_msg_lib, core_translation_lib, core_vfs_lib,
      core_io_lib, core_base_lib,
    ],
    dependencies: [sdl3],
  ),
  suite: 'unit',
)

test(
  'stg/msg_builder',
  executable(
    'test_msg_builder',
    'test_msg_builder.c',
    implicit_include_directories: false,
    link_with: [msg_builder_lib, core_base_lib],
  ),
  suite: 'unit',
)

test(
  'stg/chain',
  executable(
    'test_chain',
    'test_chain.c',
    implicit_include_directories: false,
    link_with: [stg_chain_lib, core_base_lib],
  ),
  suite: 'unit',
)

test(
  'stg/scene_strategy',
  executable(
    'test_stg_scene_strategy',
    'test_scene_strategy.c',
    implicit_include_directories: false,
    link_with: [stg_scene_strategy_lib, stg_chain_lib, core_base_lib],
  ),
  suite: 'unit',
)

test(
  'stg/sse',
  executable(
    'test_sse',
    'test_sse.c',
    implicit_include_directories: false,
    link_with: [stg_sse_lib, core_base_lib],
  ),
  suite: 'unit',
)

test(
  'stg/angle',
  executable(
    'test_stg_angle',
    'test_stg_angle.c',
    implicit_include_directories: false,
    link_with: [test_lib, stg_angle_lib, core_math_lib],
  ),
  suite: 'unit',
)

test(
  'stg/replay_files',
  executable(
    'test_stg_replay_files',
    'test_stg_replay_files.c',
    implicit_include_directories: false,
    link_with: [test_lib, stg_replay_files_lib],
    dependencies: [test_deps],
  ),
  suite: 'unit',
)

test(
  'stg/random',
  executable(
    'test_random',
    'test_random.c',
    implicit_include_directories: false,
    link_with: [test_lib, stg_random_lib],
  ),
  suite: 'unit',
)

test(
  'stg/wave',
  executable(
    'test_stg_wave',
    'test_stg_wave.c',
    implicit_include_directories: false,
    link_with: [test_lib, stg_wave_lib],
    dependencies: [test_deps],
  ),
  suite: 'unit',
)

# MIDI music plays the songs that the test writes into its directory
# on a fake synth.
test(
  'stg/midi_music',
  executable(
    'test_stg_midi_music',
    'test_stg_midi_music.c',
    '../midi/fakes/synth.c',
    objects: test_audio_backend_fake,
    implicit_include_directories: false,
    link_with: [
      test_lib, stg_midi_music_lib, midi_lib, core_audio_lib, core_vfs_lib,
      core_io_lib, core_base_lib,
    ],
    dependencies: [test_deps],
  ),
  env: {'TEST_DIR': tests_tmp / 'stg_midi_music'},
  suite: 'unit',
)

test(
  'stg/timer',
  executable(
    'test_timer',
    'test_timer.c',
    implicit_include_directories: false,
    link_with: [test_lib, stg_timer_lib],
  ),
  suite: 'unit',
)
test(
  'stg/lzss',
  executable(
    'test_lzss',
    'test_lzss.c',
    '../pbg3_builder.c',
    implicit_include_directories: false,
    link_with: [stg_lzss_lib, core_hash_lib, core_io_lib, core_base_lib],
    dependencies: [test_deps],
  ),
  suite: 'unit',
)

test(
  'stg/archive/pbg3',
  executable(
    'test_pbg3',
    'test_pbg3.c',
    '../pbg3_builder.c',
    implicit_include_directories: false,
    link_with: [
      stg_pbg3_lib, core_archive_lib, core_vfs_lib, core_io_lib, core_base_lib,
    ],
    dependencies: [test_deps],
  ),
  suite: 'unit',
)

test(
  'stg/archive/pbg4',
  executable(
    'test_pbg4',
    'test_pbg4.c',
    implicit_include_directories: false,
    link_with: [
      stg_pbg4_lib, core_archive_lib, core_vfs_lib, core_io_lib, core_base_lib,
    ],
    dependencies: [test_deps],
  ),
  suite: 'unit',
)

test(
  'stg/crypt',
  executable(
    'test_crypt',
    'test_crypt.c',
    implicit_include_directories: false,
    link_with: [stg_crypt_lib, core_base_lib],
    dependencies: [test_deps],
  ),
  suite: 'unit',
)

test(
  'stg/archive/pbgz',
  executable(
    'test_pbgz',
    'test_pbgz.c',
    '../pbgz_builder.c',
    implicit_include_directories: false,
    link_with: [
      stg_pbgz_lib, stg_pbg4_lib, stg_crypt_lib, stg_lzss_lib, core_archive_lib, core_vfs_lib,
      core_io_lib, core_base_lib,
    ],
    dependencies: [test_deps],
  ),
  suite: 'unit',
)

test(
  'stg/archive/tha1',
  executable(
    'test_tha1',
    'test_tha1.c',
    '../tha1_builder.c',
    implicit_include_directories: false,
    link_with: [
      stg_tha1_lib, stg_crypt_lib, stg_lzss_lib, core_archive_lib, core_vfs_lib, core_io_lib,
      core_base_lib,
    ],
    dependencies: [test_deps],
  ),
  suite: 'unit',
)

test(
  'stg/translator/anm',
  executable(
    'test_translator_anm',
    'test_translator_anm.c',
    implicit_include_directories: false,
    link_with: [test_lib, stg_translator_lib],
    dependencies: [core_dep, sdl3],
  ),
  suite: 'unit',
)

test(
  'stg/anm_image',
  executable(
    'test_anm_image',
    'test_anm_image.c',
    implicit_include_directories: false,
    link_with: [test_lib, stg_anm_image_lib],
    dependencies: [core_dep, sdl3],
  ),
  suite: 'unit',
)
