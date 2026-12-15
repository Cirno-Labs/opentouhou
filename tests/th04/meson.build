# The live audio test renders over the audio backend fake.
th04_audio_live_sources = [
  'sound.c',
  '../audio_backend_fake.c',
]

# Each entry describes one th04 test executable beyond its own
# 'test_th04_<name>.c': extra sources, extra libs and deps (named as
# variables, resolved below with get_variable), its suite env, whether
# it links th04_main_lib ('main: true': the program and the scene
# driver), and a 'fakes' list of the module fakes it links
# (fakes/<name>.c). A fake is a complete definition of its module's
# header, so the real member of th04_lib is never pulled in beside it.
# 'parts': N runs the test as N tests, each with every N-th case, so
# that none takes long.
th04_tests = [
  {'name': 'program', 'parts': 4, 'sources': ['sound.c'], 'main': true, 'fakes': ['data', 'present', 'font_assets', 'opening', 'select', 'scores', 'music_room', 'audio_output', 'gameplay', 'dialogue', 'game_over', 'name_entry', 'ending']},
  {'name': 'session', 'host': false},
  {'name': 'settings', 'host': false},
  {'name': 'input', 'host': false},
  {'name': 'wait', 'host': false},
  {'name': 'scripts', 'host': false},
  {'name': 'font_assets', 'host': false},
  {'name': 'video', 'host': false},
  {'name': 'palette', 'host': false},
  {'name': 'draw', 'host': false},
  {'name': 'text', 'host': false},
  {'name': 'background', 'host': false},
  {'name': 'effect_pool', 'host': false},
  {'name': 'spark_pool', 'host': false},
  {'name': 'point_number_pool', 'host': false},
  {'name': 'performance', 'host': false},
  {'name': 'hud', 'host': false},
  {'name': 'score', 'host': false},
  {'name': 'shot_pool', 'host': false},
  {'name': 'bullet_pool', 'host': false},
  {'name': 'laser_pool', 'host': false},
  {'name': 'item_pool', 'host': false},
  {'name': 'stage_bonus', 'host': false},
  {'name': 'bomb', 'host': false},
  {'name': 'player', 'host': false},
  {'name': 'enemy_pool', 'host': false},
  {'name': 'stage', 'host': false},
  {'name': 'gameplay', 'host': false},
  {'name': 'gameplay_assets'},
  {'name': 'midboss', 'host': false},
  {'name': 'boss', 'host': false},
  {'name': 'transition', 'host': false},
  {'name': 'beeper', 'host': false},
  {'name': 'title', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'logo', 'parts': 3, 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'setup', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'main_menu', 'host': false},
  {'name': 'opening', 'host': false, 'fakes': ['program']},
  {'name': 'select', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'high_scores_scene', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'music_room', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'pause', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'dialogue', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'game_over', 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'name_entry', 'fakes': ['program', 'scene']},
  {'name': 'ending_screens', 'parts': 2, 'host': false, 'fakes': ['program', 'scene']},
  {'name': 'high_scores', 'env': {'TEST_DIR': tests_tmp / 'th04' / 'high_scores'}},
  {'name': 'audio', 'host': false, 'sources': ['sound.c'], 'fakes': ['audio_output']},
  {'name': 'audio_live', 'host': false, 'sources': th04_audio_live_sources, 'deps': ['sdl3']},
  {'name': 'archives', 'host': false, 'sources': ['../../src/core/host/sdl/data.c'], 'libs': ['zip_builder_lib', 'hdi_builder_lib'], 'env': {'TEST_DIR': tests_tmp / 'th04' / 'archives'}},
  {'name': 'images', 'host': false},
]

# Each test's sources beyond its own compile once, into
# th04_test_objects, and the test takes their objects from there. They
# link as objects, ahead of the libraries, as the fakes need.
th04_test_sources = []
th04_test_builds = []
foreach t : th04_tests
  t_sources = t.get('sources', [])
  foreach f : t.get('fakes', [])
    t_sources += ['fakes/' + f + '.c']
  endforeach
  foreach source : t_sources
    if source not in th04_test_sources
      th04_test_sources += source
    endif
  endforeach
  th04_test_builds += t + {'sources': t_sources}
endforeach
th04_test_objects = static_library(
  'th04_test_objects',
  th04_test_sources,
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  build_by_default: false,
)

foreach t : th04_test_builds
  t_name = t.get('name')
  t_objects = [th04_test_objects.extract_objects(t.get('sources'))]
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  t_libs = [test_lib]
  if t.get('main', false)
    t_libs += [th04_main_lib]
  endif
  t_libs += [th04_lib, core_scene_lib]
  foreach l : t.get('libs', [])
    t_libs += [get_variable(l)]
  endforeach
  t_deps = [core_dep, test_deps]
  foreach d : t.get('deps', [])
    t_deps += [get_variable(d)]
  endforeach
  t_exe = executable(
    'test_th04_' + t_name,
    'test_th04_' + t_name + '.c',
    objects: t_objects,
    implicit_include_directories: false,
    link_with: t_libs,
    dependencies: t_deps,
  )
  t_env = t.get('env', {})
  t_parts = t.get('parts', 1)
  if t_parts == 1
    test('th04/' + t_name, t_exe, suite: 'unit', env: t_env)
  else
    # Each part runs every t_parts-th case (tests/test.h), with a TEST_DIR
    # of its own.
    foreach k : range(1, t_parts + 1)
      k_env = t_env
      if 'TEST_DIR' in t_env
        k_env += {'TEST_DIR': t_env['TEST_DIR'] / k.to_string()}
      endif
      test(
        'th04/@0@/@1@'.format(t_name, k),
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
  'test_th04_presenter_gl', 'test_th04_presenter_gl.c',
  implicit_include_directories: false,
  link_with: [test_lib, th04_lib, core_gfx_gl_lib],
  dependencies: [core_dep, test_deps, sdl3],
)
