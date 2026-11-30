foreach name : [
  'music_room',
  'campaign',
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
  'opening',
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
  'cpu',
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
  if name == 'program' or name == 'campaign'
    extra_sources = [
      'fakes/music_room.c',
      'fakes/ending.c',
      'fakes/cutscene.c',
      'fakes/game_over.c',
      'fakes/winner.c',
      'fakes/scores.c',
      '../audio_backend_fake.c',
      'fakes/data.c',
      'fakes/saves.c',
      'fakes/fonts.c',
      'fakes/present.c',
      'fakes/opening.c',
      'fakes/selection.c',
      'fakes/stage_intro.c',
      'fakes/battle.c',
    ] + files('../shell_fake.c') + shell_null_files
  elif name == 'ending'
    extra_sources = ['fakes/ending.c']
  elif name == 'game_over'
    extra_sources = ['fakes/game_over.c']
  elif name == 'scores'
    extra_sources = ['fakes/scores.c']
  elif name == 'gameplay'
    extra_sources = ['fakes/battle.c', 'fakes/stage_intro.c']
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
    timeout: name == 'campaign' ? 180 : 30,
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
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'opening_assets'},
)

test(
  'th03/selection_assets',
  executable(
    'test_th03_selection_assets', 'test_th03_selection_assets.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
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
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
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
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib],
    dependencies: [pc98_dep, test_deps, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th03' / 'music_room_assets'},
)
