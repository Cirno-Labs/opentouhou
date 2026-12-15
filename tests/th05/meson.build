# Each entry describes one th05 test executable beyond its own
# 'test_th05_<name>.c': extra sources, fakes from fakes/, extra libraries,
# its suite env and whether it links th05_main_lib ('main: true': the
# program and the scene driver).
# 'parts': N runs the test as N tests, each with every N-th case, so
# that none takes long.
th05_tests = [
  {'name': 'audio', 'host': false, 'sources': ['sound.c'], 'fakes': ['audio_output']},
  {'name': 'program', 'sources': ['sound.c'], 'main': true, 'fakes': ['data', 'audio_output', 'present', 'font_assets', 'opening']},
  {'name': 'archives', 'host': false, 'sources': ['../../src/core/host/sdl/data.c'], 'libs': ['zip_builder_lib', 'hdi_builder_lib'], 'env': {'TEST_DIR': tests_tmp / 'th05' / 'archives'}},
  {'name': 'background', 'host': false},
  {'name': 'beeper', 'host': false},
  {'name': 'bullet_pool', 'host': false},
  {'name': 'laser_pool', 'host': false},
  {'name': 'curve_bullets', 'host': false},
  {'name': 'shot_pool', 'host': false},
  {'name': 'item_pool', 'host': false},
  {'name': 'stage_bonus', 'host': false},
  {'name': 'gameplay', 'parts': 4, 'host': false},
  {'name': 'gameplay_assets', 'host': false},
  {'name': 'bomb', 'host': false},
  {'name': 'enemy_pool', 'host': false},
  {'name': 'stage', 'host': false},
  {'name': 'player', 'host': false},
  {'name': 'boss', 'host': false},
  {'name': 'midboss', 'host': false},
  {'name': 'draw', 'host': false},
  {'name': 'piano', 'host': false},
  {'name': 'effect_pool', 'host': false},
  {'name': 'font_assets', 'host': false},
  {'name': 'high_scores'},
  {'name': 'hud', 'host': false},
  {'name': 'images', 'host': false},
  {'name': 'input', 'host': false},
  {'name': 'palette', 'host': false},
  {'name': 'performance', 'host': false},
  {'name': 'point_number_pool', 'host': false},
  {'name': 'scripts', 'host': false},
  {'name': 'score', 'host': false},
  {'name': 'session', 'host': false},
  {'name': 'setup', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'spark_pool', 'host': false},
  {'name': 'logo', 'parts': 3, 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'title', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'transition', 'host': false},
  {'name': 'select', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'pause', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'game_over', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'name_entry', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'ending_screens', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'dialogue', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'music_room', 'parts': 3, 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'high_scores_scene', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'main_menu', 'host': false},
  {'name': 'opening', 'host': false, 'fakes': ['program']},
  {'name': 'settings', 'host': false, 'env': {'TEST_DIR': tests_tmp / 'th05' / 'settings'}},
  {'name': 'text', 'host': false},
  {'name': 'video', 'host': false},
  {'name': 'wait', 'host': false},
]

# Each test's sources beyond its own compile once, into
# th05_test_objects, and the test takes their objects from there. They
# link as objects, ahead of the libraries, as the fakes need.
th05_test_sources = []
th05_test_builds = []
foreach t : th05_tests
  t_sources = t.get('sources', [])
  foreach f : t.get('fakes', [])
    t_sources += ['fakes/' + f + '.c']
  endforeach
  foreach source : t_sources
    if source not in th05_test_sources
      th05_test_sources += source
    endif
  endforeach
  th05_test_builds += t + {'sources': t_sources}
endforeach
th05_test_objects = static_library(
  'th05_test_objects',
  th05_test_sources,
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  build_by_default: false,
)

foreach t : th05_test_builds
  t_name = t.get('name')
  t_objects = [th05_test_objects.extract_objects(t.get('sources'))]
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  t_libs = [test_lib]
  if t.get('main', false)
    t_libs += [th05_main_lib]
  endif
  t_libs += [th05_lib, core_scene_lib]
  foreach l : t.get('libs', [])
    t_libs += [get_variable(l)]
  endforeach
  t_exe = executable(
    'test_th05_' + t_name,
    'test_th05_' + t_name + '.c',
    objects: t_objects,
    implicit_include_directories: false,
    link_with: t_libs,
    dependencies: [core_dep, test_deps],
  )
  t_env = t.get('env', {})
  t_parts = t.get('parts', 1)
  if t_parts == 1
    test('th05/' + t_name, t_exe, suite: 'unit', env: t_env)
  else
    # Each part runs every t_parts-th case (tests/test.h), with a TEST_DIR
    # of its own.
    foreach k : range(1, t_parts + 1)
      k_env = t_env
      if 'TEST_DIR' in t_env
        k_env += {'TEST_DIR': t_env['TEST_DIR'] / k.to_string()}
      endif
      test(
        'th05/@0@/@1@'.format(t_name, k),
        t_exe,
        args: ['@0@/@1@'.format(k, t_parts)],
        suite: 'unit',
        env: k_env,
      )
    endforeach
  endif
endforeach
