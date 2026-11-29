foreach name : ['input', 'random', 'session', 'program', 'wait', 'scheduler']
  test(
    'th03/' + name,
    executable(
      'test_th03_' + name,
      'test_th03_' + name + '.c',
      implicit_include_directories: false,
      link_with: [test_lib, th03_main_lib, th03_lib],
      dependencies: [pc98_dep, test_deps, sdl3],
    ),
    suite: 'unit',
  )
endforeach
