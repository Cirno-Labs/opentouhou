foreach name : ['input', 'random', 'session', 'program', 'wait', 'scheduler']
  test(
    'th03/' + name,
    executable(
      'test_th03_' + name,
      'test_th03_' + name + '.c',
      name == 'program' ? ['fakes/data.c'] + shell_null_files : [],
      implicit_include_directories: false,
      link_with: [test_lib, th03_main_lib, th03_lib],
      dependencies: [pc98_dep, test_deps, sdl3],
    ),
    suite: 'unit',
  )
endforeach


test(
  'th03/archives',
  executable(
    'test_th03_archives',
    'test_th03_archives.c', '../../src/shell/data.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib, zip_builder_lib, hdi_builder_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'archives'},
)
