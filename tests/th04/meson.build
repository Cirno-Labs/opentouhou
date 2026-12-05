test(
  'th04/program',
  executable(
    'test_th04_program',
    'test_th04_program.c',
    'sound.c',
    'fakes/data.c',
    'fakes/present.c',
    'fakes/fonts.c',
    'fakes/opening.c',
    'fakes/selection.c',
    'fakes/scores.c',
    'fakes/music_room.c',
    'fakes/audio_output.c',
    'fakes/gameplay.c',
    'fakes/dialogue.c',
    'fakes/game_over.c',
    'fakes/registration.c',
    'fakes/ending.c',
    shell_null_files,
    implicit_include_directories: false,
    link_with: [test_lib, th04_main_lib, th04_lib],
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
)

foreach name : [
  'session',
  'settings',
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
  'sparks',
  'point_numbers',
  'performance',
  'hud',
  'score',
  'shots',
  'bullets',
  'lasers',
  'items',
  'stage_bonus',
  'bomb',
  'player',
  'enemies',
  'stage',
  'gameplay',
  'gameplay_assets',
  'midboss',
  'boss',
  'transition',
  'beeper',
  'title',
  'logo',
  'setup',
  'main_menu',
  'opening',
  'selection',
  'scores',
  'music_room',
  'pause',
  'dialogue',
  'game_over',
  'registration',
  'ending_screens',
]
  test(
    'th04/' + name,
    executable(
      'test_th04_' + name, 'test_th04_' + name + '.c',
      implicit_include_directories: false,
      link_with: [test_lib, th04_lib, shell_scene_lib],
      dependencies: [pc98_dep, test_deps],
    ),
    suite: 'unit',
  )
endforeach

test(
  'th04/saves',
  executable(
    'test_th04_saves', 'test_th04_saves.c',
    implicit_include_directories: false,
    link_with: [test_lib, th04_lib, shell_scene_lib],
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th04' / 'saves'},
)

test(
  'th04/audio',
  executable(
    'test_th04_audio',
    'test_th04_audio.c',
    'sound.c',
    'fakes/audio_output.c',
    implicit_include_directories: false,
    link_with: [test_lib, th04_lib, shell_scene_lib],
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
)

test(
  'th04/audio_live',
  executable(
    'test_th04_audio_live',
    'test_th04_audio_live.c',
    'sound.c',
    '../audio_backend_fake.c',
    implicit_include_directories: false,
    link_with: [test_lib, th04_lib, shell_scene_lib],
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
)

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
    link_with: [test_lib, th04_lib, shell_scene_lib],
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
