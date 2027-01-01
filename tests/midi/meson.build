foreach part : ['song', 'smf', 'mmd']
  test(
    'midi/' + part,
    executable(
      'test_midi_' + part,
      'test_' + part + '.c',
      implicit_include_directories: false,
      link_with: [midi_lib, core_vfs_lib, core_io_lib, core_base_lib],
      dependencies: [sdl3],
    ),
    suite: 'unit',
  )
endforeach

# The player renders a fake synth into a live bus of the fake audio
# backend.
test(
  'midi/player',
  executable(
    'test_midi_player',
    'test_player.c',
    'fakes/synth.c',
    objects: test_audio_backend_fake,
    implicit_include_directories: false,
    link_with: [midi_lib, core_audio_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
  ),
  suite: 'unit',
)

# The session plays songs from the test's directory on a fake synth.
test(
  'midi/session',
  executable(
    'test_midi_session',
    'test_session.c',
    'fakes/synth.c',
    objects: test_audio_backend_fake,
    implicit_include_directories: false,
    link_with: [
      test_lib, midi_lib, core_audio_lib, core_vfs_lib, core_io_lib,
      core_base_lib,
    ],
    dependencies: [test_deps],
  ),
  env: {'TEST_DIR': tests_tmp / 'midi_session'},
  suite: 'unit',
)

# The synth opens a SoundFont that the test writes to its directory.
test(
  'midi/synth',
  executable(
    'test_midi_synth',
    'test_synth.c',
    'sf2/builder.c',
    implicit_include_directories: false,
    link_with: [
      midi_lib, core_vfs_lib, core_config_lib, core_ini_lib, core_json_lib,
      core_io_lib, core_hash_lib, core_base_lib,
    ],
    dependencies: [sdl3, cc_libm],
  ),
  env: {'TEST_DIR': tests_tmp / 'midi_synth'},
  suite: 'unit',
)

# System MIDI out stamps messages through a fake backend in the test.
test(
  'midi/system',
  executable(
    'test_midi_system',
    'test_system.c',
    '../../src/midi/system.c',
    implicit_include_directories: false,
    link_with: [core_base_lib],
    dependencies: [sdl3, cc_libm],
  ),
  suite: 'unit',
)
