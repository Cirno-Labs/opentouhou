test(
  'th01/entry',
  executable(
    'test_th01_entry',
    'test_th01_entry.c',
    '../../src/th01/entry.c',
    c_args: ['-DSDL_MAIN_HANDLED'],
    implicit_include_directories: false,
    dependencies: [sdl3],
    link_with: test_lib,
  ),
  suite: 'unit',
)
th01_boss_fixtures = files('th01_boss.c')
# The program test boots the real program with the test assets, whose
# bosses load from written files, over the audio backend fake; gameplay
# runs the real gameplay, bonus and pause scenes over the same.
th01_program_sources = files(
  '../audio_backend_fake.c',
  'th01_assets.c',
)
th01_gameplay_sources = files(
  '../audio_backend_fake.c',
  '../../src/th01/scenes/bonus.c',
  '../../src/th01/scenes/gameplay.c',
  '../../src/th01/scenes/pause.c',
  'th01_assets.c',
)
th01_core_libs = [
  'core_hash_lib',
  'core_config_lib',
  'core_ini_lib',
  'core_vfs_lib',
  'core_image_lib',
  'core_io_lib',
  'core_base_lib',
]

# Each entry describes one th01 test executable beyond its own
# 'test_th01_<name>.c': extra sources, the libs it links after th01_lib
# (named as variables, resolved below with get_variable; th01_core_libs
# by default) and its deps beyond pc98 and SDL, its suite env, whether it
# links th01_program_lib ('main: true': the program and scenes), and
# whether it gets a test directory and the built-in sprite sheets
# ('files: true'), and a 'fakes' list of the module fakes it links
# (fakes/<name>.c, with the shared call log fakes/fake.c). A fake is a
# complete definition of its module's header, so th01_lib's real member
# is never pulled in beside it.
th01_tests = [
  {'name': 'program', 'sources': th01_program_sources + th01_boss_fixtures, 'main': true, 'files': true, 'libs': ['core_audio_lib', 'core_text_lib', 'core_image_lib', 'core_hash_lib', 'core_config_lib', 'core_ini_lib', 'core_io_lib', 'core_base_lib'], 'deps': ['sdl3_ttf', 'avcodec', 'avutil', 'avformat', 'swresample', 'cc_libm']},
  {'name': 'text', 'main': true, 'fakes': ['program'], 'libs': ['core_text_lib', 'core_image_lib', 'core_io_lib', 'core_base_lib', 'test_fonts_lib'], 'deps': ['sdl3_ttf', 'cc_libm'], 'env': {'TEST_FONT_DIR': meson.project_source_root() / 'src' / 'shell' / 'builtin' / 'fonts'}},
  {'name': 'title', 'sources': ['../input_backend_fake.c'], 'main': true, 'fakes': ['music', 'program', 'score', 'sound'], 'libs': ['core_text_lib', 'core_image_lib', 'core_input_lib', 'core_config_lib', 'core_ini_lib', 'core_vfs_lib', 'core_io_lib', 'core_base_lib'], 'deps': ['sdl3_ttf', 'cc_libm']},
  {'name': 'input', 'sources': ['../input_backend_fake.c'], 'libs': ['core_input_lib', 'core_config_lib', 'core_ini_lib', 'core_io_lib', 'core_base_lib']},
  {'name': 'audio', 'sources': ['../audio_backend_fake.c'], 'libs': ['core_audio_lib', 'core_io_lib', 'core_base_lib'], 'deps': ['avcodec', 'avutil', 'avformat', 'swresample', 'cc_libm']},
  {'name': 'bos', 'files': true},
  {'name': 'singyoku', 'sources': th01_boss_fixtures, 'files': true, 'fakes': ['scene']},
  {'name': 'yuugen_magan', 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'mima', 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'kikuri', 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'elis', 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'konngara', 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'sariel', 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'boss_entity', 'files': true},
  {'name': 'boss_render', 'files': true},
  {'name': 'boss_hit', 'files': true},
  {'name': 'boss_defeat', 'files': true, 'fakes': ['player']},
  {'name': 'route_select', 'main': true, 'files': true, 'fakes': ['program', 'scene']},
  {'name': 'sprite', 'files': true},
  {'name': 'shape', 'files': true},
  {'name': 'particles', 'files': true},
  {'name': 'wave', 'files': true},
  {'name': 'interleave', 'files': true},
  {'name': 'transition', 'files': true},
  {'name': 'scale2x', 'files': true},
  {'name': 'hud', 'files': true, 'fakes': ['player', 'stage']},
  {'name': 'hud_hp', 'files': true},
  {'name': 'extend', 'files': true},
  {'name': 'timer', 'files': true},
  {'name': 'items', 'files': true},
  {'name': 'bonus', 'files': true},
  {'name': 'shots', 'files': true},
  {'name': 'pellet_assets', 'files': true},
  {'name': 'shootout_lasers', 'files': true},
  {'name': 'pellets', 'files': true},
  {'name': 'missiles', 'files': true, 'fakes': ['player', 'sound']},
  {'name': 'line_bullets', 'files': true, 'fakes': ['player']},
  {'name': 'player', 'files': true},
  {'name': 'bomb', 'files': true},
  {'name': 'miss', 'files': true},
  {'name': 'wait', 'files': true},
  {'name': 'finite', 'files': true},
  {'name': 'orb', 'files': true},
  {'name': 'settings', 'files': true},
  {'name': 'score_data', 'files': true},
  {'name': 'score', 'libs': th01_core_libs + ['core_text_lib'], 'files': true},
  {'name': 'ending', 'main': true, 'fakes': ['music', 'program', 'scene'], 'libs': th01_core_libs + ['core_text_lib'], 'files': true},
  {'name': 'session', 'files': true},
  {'name': 'invincibility', 'files': true},
  {'name': 'gameplay', 'sources': th01_gameplay_sources + th01_boss_fixtures, 'libs': th01_core_libs + ['core_text_lib', 'core_audio_lib'], 'deps': ['avcodec', 'avutil', 'avformat', 'swresample', 'cc_libm'], 'files': true},
  {'name': 'video', 'files': true},
  {'name': 'palette', 'files': true},
  {'name': 'tram', 'files': true},
  {'name': 'ptn', 'files': true},
  {'name': 'grc', 'files': true},
  {'name': 'grf', 'files': true},
  {'name': 'grz', 'files': true},
  {'name': 'stage_data', 'files': true},
  {'name': 'stage_group', 'files': true},
  {'name': 'stage_objects', 'files': true},
  {'name': 'stage', 'files': true},
  {'name': 'stage_obstacles', 'files': true},
]

foreach t : th01_tests
  t_name = t.get('name')
  t_sources = ['test_th01_' + t_name + '.c'] + t.get('sources', [])
  if t.get('fakes', []).length() > 0
    t_sources += ['fakes/fake.c']
  endif
  foreach f : t.get('fakes', [])
    t_sources += ['fakes/' + f + '.c']
  endforeach
  t_libs = t.get('main', false) ? [th01_program_lib, th01_lib] : [th01_lib]
  foreach l : t.get('libs', th01_core_libs)
    t_libs += [get_variable(l)]
  endforeach
  t_deps = [pc98_dep, sdl3]
  foreach d : t.get('deps', [])
    t_deps += [get_variable(d)]
  endforeach
  if t.get('files', false)
    t_env = {
      'TEST_DIR': tests_tmp / 'th01' / t_name,
      'TEST_SPRITE_DIR': meson.project_source_root() / 'src' / 'th01' / 'sprites',
    }
  else
    t_env = t.get('env', {})
  endif
  test(
    'th01/' + t_name,
    executable(
      'test_th01_' + t_name,
      t_sources,
      implicit_include_directories: false,
      link_with: t_libs,
      dependencies: t_deps,
    ),
    suite: 'unit',
    env: t_env,
  )
endforeach
test(
  'replay/th01',
  executable(
    'test_th01_harness',
    'test_th01_harness.c',
    implicit_include_directories: false,
    link_with: [th01_harness_lib, th01_lib, core_hash_lib, core_config_lib, core_ini_lib, core_vfs_lib, core_image_lib, core_io_lib, core_base_lib],
    dependencies: [pc98_dep, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th01' / 'harness'},
)
