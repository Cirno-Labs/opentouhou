# Each entry describes one th05 test executable beyond its own
# 'test_th05_<name>.c': extra sources, fakes from fakes/, extra libraries,
# its suite env and whether it links th05_main_lib ('main: true': the
# program and the scene driver).
th05_tests = [
  {'name': 'audio', 'sources': ['sound.c'], 'fakes': ['audio_output']},
  {'name': 'program', 'sources': ['sound.c'] + test_host_fake, 'main': true, 'fakes': ['data', 'audio_output', 'present', 'font_assets', 'opening']},
  {'name': 'archives', 'sources': ['../../src/core/host/sdl/data.c'], 'libs': ['zip_builder_lib', 'hdi_builder_lib'], 'env': {'TEST_DIR': tests_tmp / 'th05' / 'archives'}},
  {'name': 'background'},
  {'name': 'beeper'},
  {'name': 'bullet_pool'},
  {'name': 'laser_pool'},
  {'name': 'curve_bullets'},
  {'name': 'shot_pool'},
  {'name': 'item_pool'},
  {'name': 'stage_bonus'},
  {'name': 'gameplay'},
  {'name': 'gameplay_assets'},
  {'name': 'bomb'},
  {'name': 'enemy_pool'},
  {'name': 'stage'},
  {'name': 'player'},
  {'name': 'boss'},
  {'name': 'midboss'},
  {'name': 'draw'},
  {'name': 'piano'},
  {'name': 'effect_pool'},
  {'name': 'font_assets'},
  {'name': 'high_scores', 'sources': test_host_fake},
  {'name': 'hud'},
  {'name': 'images'},
  {'name': 'input'},
  {'name': 'palette'},
  {'name': 'performance'},
  {'name': 'point_number_pool'},
  {'name': 'scripts'},
  {'name': 'score'},
  {'name': 'session'},
  {'name': 'setup', 'fakes': ['program', 'scene']},
  {'name': 'spark_pool'},
  {'name': 'logo', 'fakes': ['program', 'scene']},
  {'name': 'title', 'fakes': ['program', 'scene']},
  {'name': 'transition'},
  {'name': 'select', 'fakes': ['program', 'scene']},
  {'name': 'pause', 'fakes': ['program', 'scene']},
  {'name': 'game_over', 'fakes': ['program', 'scene']},
  {'name': 'name_entry', 'fakes': ['program', 'scene']},
  {'name': 'ending_screens', 'fakes': ['program', 'scene']},
  {'name': 'dialogue', 'fakes': ['program', 'scene']},
  {'name': 'music_room', 'fakes': ['program', 'scene']},
  {'name': 'high_scores_scene', 'fakes': ['program', 'scene']},
  {'name': 'main_menu'},
  {'name': 'opening', 'fakes': ['program']},
  {'name': 'settings', 'env': {'TEST_DIR': tests_tmp / 'th05' / 'settings'}},
  {'name': 'text'},
  {'name': 'video'},
  {'name': 'wait'},
]

foreach t : th05_tests
  t_name = t.get('name')
  t_sources = ['test_th05_' + t_name + '.c'] + t.get('sources', [])
  foreach f : t.get('fakes', [])
    t_sources += ['fakes/' + f + '.c']
  endforeach
  t_libs = [test_lib]
  if t.get('main', false)
    t_libs += [th05_main_lib]
  endif
  t_libs += [th05_lib, core_scene_lib]
  foreach l : t.get('libs', [])
    t_libs += [get_variable(l)]
  endforeach
  test(
    'th05/' + t_name,
    executable(
      'test_th05_' + t_name,
      t_sources,
      implicit_include_directories: false,
      link_with: t_libs,
      dependencies: [core_dep, test_deps],
    ),
    suite: 'unit',
    env: t.get('env', {}),
  )
endforeach
