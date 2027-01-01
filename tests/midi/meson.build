foreach part : ['song', 'smf']
  test(
    'midi/' + part,
    executable(
      'test_midi_' + part,
      'test_' + part + '.c',
      implicit_include_directories: false,
      link_with: [midi_lib, core_io_lib, core_base_lib],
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
