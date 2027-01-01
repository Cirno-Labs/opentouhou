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
