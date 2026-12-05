# The program test boots the real program over the audio backend and
# shell fakes.
th03_program_sources = files(
  '../audio_backend_fake.c',
  '../shell_fake.c',
) + shell_null_files

# Each entry describes one th03 test executable beyond its own
# 'test_th03_<name>.c': extra sources, extra libs (named as variables,
# resolved below with get_variable), its suite env, whether it links
# th03_main_lib ('main: true': the program and scenes), and a 'fakes' list
# of the module fakes it links (fakes/<name>.c, with the shared call log
# fakes/fake.c). A fake is a complete definition of its module's header,
# so th03_lib's real member is never pulled in beside it.
th03_tests = [
  {'name': 'music_room', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'ending', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'cutscene', 'main': true, 'fakes': ['audio']},
  {'name': 'game_over', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'winner', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'scores', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'scores'}},
  {'name': 'input', 'main': true},
  {'name': 'random', 'main': true},
  {'name': 'session', 'main': true},
  {'name': 'results', 'main': true},
  {'name': 'gameplay', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'program', 'sources': th03_program_sources, 'main': true, 'fakes': ['cutscene', 'data', 'ending', 'fonts', 'game_over', 'gameplay', 'music_room', 'present', 'saves', 'scene', 'scores', 'selection', 'stage_intro', 'title', 'winner']},
  {'name': 'wait', 'main': true},
  {'name': 'sprites', 'main': true},
  {'name': 'scripts', 'main': true},
  {'name': 'fonts', 'main': true},
  {'name': 'patterns', 'main': true},
  {'name': 'video', 'main': true},
  {'name': 'palette', 'main': true},
  {'name': 'text', 'main': true},
  {'name': 'draw', 'main': true},
  {'name': 'menu', 'main': true},
  {'name': 'title', 'main': true, 'fakes': ['audio', 'input', 'music_room', 'program', 'scene', 'selection']},
  {'name': 'dialogue', 'main': true, 'fakes': ['cutscene', 'gameplay', 'input', 'program', 'scene']},
  {'name': 'selection', 'main': true, 'fakes': ['input', 'program', 'scene']},
  {'name': 'stage_intro', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'hud', 'main': true, 'fakes': ['audio', 'random']},
  {'name': 'hud_counters', 'main': true, 'fakes': ['audio']},
  {'name': 'warnings', 'main': true, 'fakes': ['audio']},
  {'name': 'pause', 'main': true, 'fakes': ['audio', 'cutscene', 'gameplay', 'input', 'program', 'scene']},
  {'name': 'background', 'main': true, 'fakes': ['random']},
  {'name': 'enemies', 'main': true, 'fakes': ['random']},
  {'name': 'collision', 'main': true},
  {'name': 'shots', 'main': true},
  {'name': 'player', 'main': true, 'fakes': ['audio', 'random']},
  {'name': 'player_cpu', 'main': true, 'fakes': ['random']},
  {'name': 'score', 'main': true},
  {'name': 'bullets', 'main': true, 'fakes': ['random']},
  {'name': 'combat', 'main': true, 'fakes': ['random']},
  {'name': 'charge', 'main': true},
  {'name': 'effects', 'main': true},
  {'name': 'extra', 'main': true},
  {'name': 'audio', 'main': true},
  {'name': 'gauge', 'main': true},
  {'name': 'bomb', 'main': true, 'fakes': ['audio']},
  {'name': 'player_weapons', 'main': true, 'fakes': ['audio', 'charge', 'gauge', 'shots']},
  {'name': 'boss', 'main': true, 'fakes': ['audio']},
  {'name': 'boss_patterns', 'main': true, 'fakes': ['audio', 'extra', 'random']},
  {'name': 'opening_assets', 'main': true, 'fakes': ['input', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'opening_assets'}},
  {'name': 'selection_assets', 'main': true, 'fakes': ['input', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'selection_assets'}},
  {'name': 'winner_assets', 'main': true, 'fakes': ['fonts', 'input', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'winner_assets'}},
  {'name': 'music_room_assets', 'main': true, 'fakes': ['fonts', 'input', 'pictures', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'music_room_assets'}},
  {'name': 'battle_assets', 'env': {'TEST_DIR': tests_tmp / 'th03' / 'battle_assets'}},
  {'name': 'cutscene_assets', 'fakes': ['fonts'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'cutscene_assets'}},
  {'name': 'unlocks', 'env': {'TEST_DIR': tests_tmp / 'th03' / 'unlocks'}},
  {'name': 'saves_settings', 'env': {'TEST_DIR': tests_tmp / 'th03' / 'saves_settings'}},
  {'name': 'saves_scores', 'env': {'TEST_DIR': tests_tmp / 'th03' / 'saves_scores'}},
  {'name': 'archives', 'sources': ['../../src/shell/data.c'], 'libs': ['zip_builder_lib', 'hdi_builder_lib'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'archives'}},
  {'name': 'harness', 'libs': ['th03_harness_lib', 'harness_lib']},
]

foreach t : th03_tests
  t_name = t.get('name')
  t_sources = ['test_th03_' + t_name + '.c'] + t.get('sources', [])
  if t.get('fakes', []).length() > 0
    t_sources += ['fakes/fake.c']
  endif
  foreach f : t.get('fakes', [])
    t_sources += ['fakes/' + f + '.c']
  endforeach
  t_libs = [test_lib]
  if t.get('main', false)
    t_libs += [th03_main_lib]
  endif
  t_libs += [th03_lib]
  foreach l : t.get('libs', [])
    t_libs += [get_variable(l)]
  endforeach
  test(
    'th03/' + t_name,
    executable(
      'test_th03_' + t_name,
      t_sources,
      implicit_include_directories: false,
      link_with: t_libs,
      dependencies: [pc98_dep, test_deps, sdl3],
    ),
    suite: 'unit',
    env: t.get('env', {}),
  )
endforeach

# Needs a GL context; docs/BUILDING.md shows how to run it.
executable(
  'test_th03_presenter_gl',
  'test_th03_presenter_gl.c',
  implicit_include_directories: false,
  link_with: [test_lib, th03_lib, core_gfx_gl_lib],
  dependencies: [core_dep, pc98_dep, test_deps, sdl3],
)
