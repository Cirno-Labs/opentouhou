# Each entry describes one th03 test executable beyond its own
# 'test_th03_<name>.c': extra sources, extra libs (named as variables,
# resolved below with get_variable), its suite env, whether it links
# th03_main_lib ('main: true': the program and scenes), and a 'fakes' list
# of the module fakes it links (fakes/<name>.c, with the shared call log
# fakes/fake.c; pc98/<path> is ../pc98/fakes/<path>.c). A fake is a
# complete definition of its module's header, so the real member of
# th03_lib or a pc98 module library is never pulled in beside it.
# 'parts': N runs the test as N tests, each with every N-th case, so
# that none takes long.
th03_tests = [
  {'name': 'music_room', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'ending', 'parts': 3, 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'cutscene', 'host': false, 'main': true, 'fakes': ['audio']},
  {'name': 'game_over', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'winner', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'high_scores', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'high_scores'}},
  {'name': 'input', 'host': false, 'main': true},
  {'name': 'session', 'host': false, 'main': true},
  {'name': 'battle_result', 'host': false, 'main': true},
  {'name': 'gameplay', 'parts': 3, 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'program', 'sources': ['../audio_backend_fake.c'], 'main': true, 'fakes': ['cutscene', 'data', 'ending', 'font_assets', 'game_over', 'gameplay', 'music_room', 'pc98/zun/logo1', 'present', 'saves', 'scene', 'high_scores', 'scenes/high_scores', 'select', 'stage_intro', 'title', 'winner']},
  {'name': 'wait', 'host': false, 'main': true},
  {'name': 'sprite_assets', 'host': false, 'main': true},
  {'name': 'font_assets', 'host': false, 'main': true},
  {'name': 'patterns', 'host': false, 'main': true},
  {'name': 'video', 'host': false, 'main': true},
  {'name': 'palette', 'host': false, 'main': true},
  {'name': 'text', 'host': false, 'main': true},
  {'name': 'draw', 'host': false, 'main': true},
  {'name': 'menu', 'host': false, 'main': true},
  {'name': 'title', 'main': true, 'fakes': ['audio', 'input', 'music_room', 'program', 'scene', 'select']},
  {'name': 'dialogue', 'main': true, 'fakes': ['cutscene', 'gameplay', 'input', 'program', 'scene']},
  {'name': 'select', 'parts': 2, 'main': true, 'fakes': ['input', 'program', 'scene']},
  {'name': 'stage_intro', 'main': true, 'fakes': ['audio', 'input', 'program', 'scene']},
  {'name': 'hud', 'host': false, 'main': true, 'fakes': ['audio', 'pc98/zun/random']},
  {'name': 'hud_counters', 'host': false, 'main': true, 'fakes': ['audio']},
  {'name': 'warnings', 'host': false, 'main': true, 'fakes': ['audio']},
  {'name': 'pause', 'main': true, 'fakes': ['audio', 'cutscene', 'gameplay', 'input', 'program', 'scene']},
  {'name': 'background', 'host': false, 'main': true, 'fakes': ['pc98/zun/random']},
  {'name': 'enemy_pool', 'host': false, 'main': true, 'fakes': ['pc98/zun/random']},
  {'name': 'collision', 'host': false, 'main': true},
  {'name': 'shot_pool', 'host': false, 'main': true},
  {'name': 'player', 'host': false, 'main': true, 'fakes': ['audio', 'pc98/zun/random']},
  {'name': 'player_cpu', 'host': false, 'main': true, 'fakes': ['pc98/zun/random']},
  {'name': 'score', 'host': false, 'main': true},
  {'name': 'bullet_pool', 'host': false, 'main': true, 'fakes': ['pc98/zun/random']},
  {'name': 'combat', 'host': false, 'main': true, 'fakes': ['pc98/zun/random']},
  {'name': 'charge', 'host': false, 'main': true},
  {'name': 'effect_pool', 'host': false, 'main': true},
  {'name': 'extra', 'host': false, 'main': true},
  {'name': 'audio', 'host': false, 'main': true},
  {'name': 'gauge', 'host': false, 'main': true},
  {'name': 'bomb', 'host': false, 'main': true, 'fakes': ['audio']},
  {'name': 'player_weapons', 'host': false, 'main': true, 'fakes': ['audio', 'charge', 'gauge', 'shot_pool']},
  {'name': 'boss', 'host': false, 'main': true, 'fakes': ['audio']},
  {'name': 'boss_patterns', 'host': false, 'main': true, 'fakes': ['audio', 'extra', 'pc98/zun/random']},
  {'name': 'opening_assets', 'main': true, 'fakes': ['input', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'opening_assets'}},
  {'name': 'select_assets', 'main': true, 'fakes': ['input', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'select_assets'}},
  {'name': 'winner_assets', 'main': true, 'fakes': ['font_assets', 'input', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'winner_assets'}},
  {'name': 'music_room_assets', 'main': true, 'fakes': ['font_assets', 'input', 'pictures', 'program', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'music_room_assets'}},
  {'name': 'battle_assets', 'parts': 2, 'host': false, 'env': {'TEST_DIR': tests_tmp / 'th03' / 'battle_assets'}},
  {'name': 'cutscene_assets', 'host': false, 'fakes': ['font_assets'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'cutscene_assets'}},
  {'name': 'unlocks', 'host': false, 'env': {'TEST_DIR': tests_tmp / 'th03' / 'unlocks'}},
  {'name': 'saves_settings', 'host': false, 'env': {'TEST_DIR': tests_tmp / 'th03' / 'saves_settings'}},
  {'name': 'saves_scores', 'host': false, 'env': {'TEST_DIR': tests_tmp / 'th03' / 'saves_scores'}},
  {'name': 'archives', 'host': false, 'sources': ['../../src/core/host/sdl/data.c'], 'libs': ['zip_builder_lib', 'hdi_builder_lib'], 'env': {'TEST_DIR': tests_tmp / 'th03' / 'archives'}},
  {'name': 'harness', 'host': false, 'libs': ['th03_harness_lib', 'harness_lib']},
]

# Each test's sources beyond its own compile once, into
# th03_test_objects, and the test takes their objects from there. They
# link as objects, ahead of the libraries, as the fakes need.
th03_test_sources = []
th03_test_builds = []
foreach t : th03_tests
  t_sources = t.get('sources', [])
  if t.get('fakes', []).length() > 0
    t_sources += ['fakes/fake.c']
  endif
  foreach f : t.get('fakes', [])
    if f.startswith('pc98/')
      t_sources += ['../pc98/fakes/' + f.substring(5) + '.c']
    else
      t_sources += ['fakes/' + f + '.c']
    endif
  endforeach
  foreach source : t_sources
    if source not in th03_test_sources
      th03_test_sources += source
    endif
  endforeach
  th03_test_builds += t + {'sources': t_sources}
endforeach
th03_test_objects = static_library(
  'th03_test_objects',
  th03_test_sources,
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  build_by_default: false,
)

foreach t : th03_test_builds
  t_name = t.get('name')
  t_objects = [th03_test_objects.extract_objects(t.get('sources'))]
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  t_libs = [test_lib]
  if t.get('main', false)
    t_libs += [th03_main_lib]
  endif
  t_libs += [th03_lib]
  foreach l : t.get('libs', [])
    t_libs += [get_variable(l)]
  endforeach
  t_exe = executable(
    'test_th03_' + t_name,
    'test_th03_' + t_name + '.c',
    objects: t_objects,
    implicit_include_directories: false,
    link_with: t_libs,
    dependencies: [core_dep, test_deps, sdl3],
  )
  t_env = t.get('env', {})
  t_parts = t.get('parts', 1)
  if t_parts == 1
    test('th03/' + t_name, t_exe, suite: 'unit', env: t_env)
  else
    # Each part runs every t_parts-th case (tests/test.h), with a TEST_DIR
    # of its own.
    foreach k : range(1, t_parts + 1)
      k_env = t_env
      if 'TEST_DIR' in t_env
        k_env += {'TEST_DIR': t_env['TEST_DIR'] / k.to_string()}
      endif
      test(
        'th03/@0@/@1@'.format(t_name, k),
        t_exe,
        args: ['@0@/@1@'.format(k, t_parts)],
        suite: 'unit',
        env: k_env,
      )
    endforeach
  endif
endforeach

# Needs a GL context; docs/BUILDING.md shows how to run it.
executable(
  'test_th03_presenter_gl',
  'test_th03_presenter_gl.c',
  implicit_include_directories: false,
  link_with: [test_lib, th03_lib, core_gfx_gl_lib],
  dependencies: [core_dep, test_deps, sdl3],
)
