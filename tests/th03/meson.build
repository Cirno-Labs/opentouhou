# The scenes, their loaders and the battle run against fake scene,
# program and input modules.
th03_scene_fakes = files(
  'fakes/fake.c',
  'fakes/scene.c',
  'fakes/program.c',
  'fakes/input.c',
)

foreach name : [
  'music_room',
  'ending',
  'cutscene',
  'game_over',
  'winner',
  'scores',
  'input',
  'random',
  'session',
  'results',
  'gameplay',
  'program',
  'wait',
  'sprites',
  'scripts',
  'fonts',
  'patterns',
  'video',
  'palette',
  'text',
  'draw',
  'main_menu',
  'title',
  'dialogue',
  'selection',
  'stage_intro',
  'hud',
  'hud_counters',
  'warnings',
  'pause',
  'background',
  'enemies',
  'collision',
  'shots',
  'player',
  'player_cpu',
  'score',
  'bullets',
  'combat',
  'charge',
  'effects',
  'extra',
  'audio',
  'gauge',
  'bomb',
  'player_weapons',
  'boss',
  'boss_patterns',
]
  extra_sources = []
  if name == 'program'
    extra_sources = [
      'fakes/fake.c',
      'fakes/scene.c',
      'fakes/title.c',
      'fakes/selection.c',
      'fakes/stage_intro.c',
      'fakes/gameplay.c',
      'fakes/winner.c',
      'fakes/scores.c',
      'fakes/game_over.c',
      'fakes/cutscene.c',
      'fakes/ending.c',
      'fakes/music_room.c',
      '../audio_backend_fake.c',
      'fakes/data.c',
      'fakes/saves.c',
      'fakes/fonts.c',
      'fakes/present.c',
    ] + files('../shell_fake.c') + shell_null_files
  endif
  if name in [
    'dialogue',
    'ending',
    'game_over',
    'gameplay',
    'music_room',
    'pause',
    'scores',
    'selection',
    'stage_intro',
    'title',
    'winner',
  ]
    extra_sources += th03_scene_fakes
  endif
  if name in ['dialogue', 'pause']
    extra_sources += [
      'fakes/cutscene.c',
      'fakes/gameplay.c',
    ]
  endif
  if name == 'title'
    extra_sources += [
      'fakes/music_room.c',
      'fakes/selection.c',
    ]
  endif
  if name in [
    'background',
    'enemies',
    'boss_patterns',
    'bullets',
    'hud',
    'player_cpu',
    'combat',
    'player',
  ]
    extra_sources += ['fakes/random.c']
  endif
  test(
    'th03/' + name,
    executable(
      'test_th03_' + name,
      'test_th03_' + name + '.c',
      extra_sources,
      implicit_include_directories: false,
      link_with: [test_lib, th03_main_lib, th03_lib],
      dependencies: [pc98_dep, test_deps, sdl3],
    ),
    timeout: 30,
    suite: 'unit',
    env: name == 'scores' ? {'TEST_DIR': tests_tmp / 'th03' / 'scores'} : {},
  )
endforeach


test(
  'th03/archives',
  executable(
    'test_th03_archives',
    'test_th03_archives.c',
    '../../src/shell/data.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib, zip_builder_lib, hdi_builder_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'archives'},
)


test(
  'th03/unlocks',
  executable(
    'test_th03_unlocks', 'test_th03_unlocks.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'unlocks'},
)

test(
  'th03/saves_settings',
  executable(
    'test_th03_saves_settings', 'test_th03_saves_settings.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'saves_settings'},
)

test(
  'th03/saves_scores',
  executable(
    'test_th03_saves_scores', 'test_th03_saves_scores.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'saves_scores'},
)


test(
  'th03/harness',
  executable(
    'test_th03_harness', 'test_th03_harness.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib, th03_harness_lib, harness_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
)

executable(
  'test_th03_presenter_gl',
  'test_th03_presenter_gl.c',
  implicit_include_directories: false,
  link_with: [test_lib, th03_lib, core_gfx_gl_lib],
  dependencies: [core_dep, pc98_dep, test_deps, sdl3],
)

test(
  'th03/opening_assets',
  executable(
    'test_th03_opening_assets', 'test_th03_opening_assets.c',
    th03_scene_fakes,
    implicit_include_directories: false,
    link_with: [test_lib, th03_main_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'opening_assets'},
)

test(
  'th03/selection_assets',
  executable(
    'test_th03_selection_assets', 'test_th03_selection_assets.c',
    th03_scene_fakes,
    implicit_include_directories: false,
    link_with: [test_lib, th03_main_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'selection_assets'},
)


test(
  'th03/battle_assets',
  executable(
    'test_th03_battle_assets', 'test_th03_battle_assets.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'battle_assets'},
)

test(
  'th03/winner_assets',
  executable(
    'test_th03_winner_assets', 'test_th03_winner_assets.c',
    th03_scene_fakes,
    implicit_include_directories: false,
    link_with: [test_lib, th03_main_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'winner_assets'},
)

test(
  'th03/cutscene_assets',
  executable(
    'test_th03_cutscene_assets', 'test_th03_cutscene_assets.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'cutscene_assets'},
)

test(
  'th03/music_room_assets',
  executable(
    'test_th03_music_room_assets', 'test_th03_music_room_assets.c',
    th03_scene_fakes,
    implicit_include_directories: false,
    link_with: [test_lib, th03_main_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'music_room_assets'},
)
