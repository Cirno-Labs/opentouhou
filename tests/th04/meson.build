test(
  'th04/program',
  executable(
    'test_th04_program',
    'test_th04_program.c',
    'fakes/data.c',
    'fakes/present.c',
    shell_null_files,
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
  'scripts',
  'fonts',
  'video',
  'palette',
  'draw',
  'text',
  'background',
  'effects',
  'transition',
  'beeper',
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

test(
  'th04/archives',
  executable(
    'test_th04_archives',
    'test_th04_archives.c',
    '../../src/shell/game/data.c',
    implicit_include_directories: false,
    link_with: [test_lib, th04_lib, zip_builder_lib, hdi_builder_lib],
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th04' / 'archives'},
)

test(
  'th04/images',
  executable(
    'test_th04_images', 'test_th04_images.c',
    implicit_include_directories: false,
    link_with: [test_lib, th04_lib],
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th04' / 'images'},
)

executable(
  'test_th04_presenter_gl', 'test_th04_presenter_gl.c',
  implicit_include_directories: false,
  link_with: [test_lib, th04_lib, core_gfx_gl_lib],
  dependencies: [core_dep, pc98_dep, test_deps, sdl3],
)
