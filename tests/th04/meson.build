test(
  'th04/program',
  executable(
    'test_th04_program', 'test_th04_program.c',
    implicit_include_directories: false,
    link_with: [test_lib, th04_main_lib, th04_lib],
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
)

foreach name : [
  'session',

  'random',
  'input',
  'wait',

]
  test(
    'th04/' + name,
    executable(
      'test_th04_' + name, 'test_th04_' + name + '.c',
      implicit_include_directories: false,
      link_with: [test_lib, th04_lib],
      dependencies: [pc98_dep, test_deps],
    ),
    suite: 'unit',
  )
endforeach
