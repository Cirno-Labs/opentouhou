foreach part : ['song']
  test(
    'midi/' + part,
    executable(
      'test_midi_' + part,
      'test_' + part + '.c',
      implicit_include_directories: false,
      link_with: [midi_lib, core_base_lib],
    ),
    suite: 'unit',
  )
endforeach
