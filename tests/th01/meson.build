test(
  'th01/entry',
  executable(
    'test_th01_entry',
    'test_th01_entry.c',
    '../../src/th01/entry.c',
    c_args: ['-DSDL_MAIN_HANDLED'],
    implicit_include_directories: false,
    dependencies: [sdl3],
    link_with: [test_lib, core_host_lib],
  ),
  suite: 'unit',
)
th01_boss_fixtures = ['th01_boss.c']
# The program test boots the real program with the test assets, whose
# bosses load from written files, over the audio backend fake; gameplay
# runs the real gameplay, bonus and pause scenes over the same.
th01_program_sources = [
  '../audio_backend_fake.c',
  'th01_assets.c',
]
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
# 'parts': N runs the test as N tests, each with every N-th case, so
# that none takes long.
th01_tests = [
  {'name': 'program', 'parts': 2, 'sources': th01_program_sources + th01_boss_fixtures, 'main': true, 'files': true, 'libs': ['core_audio_lib', 'core_text_lib', 'core_image_lib', 'core_hash_lib', 'core_config_lib', 'core_ini_lib', 'core_io_lib', 'core_base_lib'], 'deps': ['sdl3_ttf', 'avcodec', 'avutil', 'avformat', 'swresample', 'cc_libm']},
  {'name': 'draw', 'main': true, 'fakes': ['program'], 'libs': ['core_text_lib', 'core_image_lib', 'core_io_lib', 'core_base_lib', 'test_fonts_lib'], 'deps': ['sdl3_ttf', 'cc_libm'], 'env': {'TEST_FONT_DIR': meson.project_source_root() / 'data' / 'fonts'}},
  {'name': 'title', 'sources': ['../input_backend_fake.c'], 'main': true, 'fakes': ['audio', 'program', 'high_scores'], 'libs': ['core_text_lib', 'core_image_lib', 'core_input_lib', 'core_config_lib', 'core_ini_lib', 'core_vfs_lib', 'core_io_lib', 'core_base_lib'], 'deps': ['sdl3_ttf', 'cc_libm']},
  {'name': 'input', 'host': false, 'sources': ['../input_backend_fake.c'], 'libs': ['core_input_lib', 'core_config_lib', 'core_ini_lib', 'core_io_lib', 'core_base_lib']},
  {'name': 'audio', 'host': false, 'sources': ['../audio_backend_fake.c'], 'libs': ['core_audio_lib', 'core_io_lib', 'core_base_lib'], 'deps': ['avcodec', 'avutil', 'avformat', 'swresample', 'cc_libm']},
  {'name': 'bos', 'host': false, 'files': true},
  {'name': 'singyoku', 'host': false, 'sources': th01_boss_fixtures, 'files': true, 'fakes': ['scene']},
  {'name': 'yuugen_magan', 'host': false, 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'mima', 'host': false, 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'kikuri', 'host': false, 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'elis', 'host': false, 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'konngara', 'host': false, 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'sariel', 'parts': 2, 'host': false, 'sources': th01_boss_fixtures, 'files': true},
  {'name': 'boss_entity', 'host': false, 'files': true},
  {'name': 'boss_render', 'host': false, 'files': true},
  {'name': 'boss_hit', 'host': false, 'files': true},
  {'name': 'boss_defeat', 'host': false, 'files': true, 'fakes': ['player']},
  {'name': 'route_select', 'main': true, 'files': true, 'fakes': ['program', 'scene']},
  {'name': 'sprite', 'host': false, 'files': true},
  {'name': 'shape', 'host': false, 'files': true},
  {'name': 'particle_pool', 'host': false, 'files': true},
  {'name': 'interleave', 'host': false, 'files': true},
  {'name': 'transition', 'host': false, 'files': true},
  {'name': 'hud', 'host': false, 'files': true},
  {'name': 'hud_hp', 'host': false, 'files': true},
  {'name': 'extend', 'host': false, 'files': true},
  {'name': 'stage_timer', 'host': false, 'files': true},
  {'name': 'item_pool', 'host': false, 'files': true},
  {'name': 'bonus', 'host': false, 'files': true},
  {'name': 'shot_pool', 'host': false, 'files': true},
  {'name': 'sprite_assets', 'host': false, 'files': true},
  {'name': 'shootout_laser_pool', 'host': false, 'files': true},
  {'name': 'pellet_pool', 'host': false, 'files': true},
  {'name': 'missile_pool', 'host': false, 'files': true, 'fakes': ['audio', 'player']},
  {'name': 'line_bullet', 'host': false, 'files': true, 'fakes': ['player']},
  {'name': 'player', 'host': false, 'files': true},
  {'name': 'bomb', 'host': false, 'files': true},
  {'name': 'miss', 'host': false, 'files': true},
  {'name': 'wait', 'host': false, 'files': true},
  {'name': 'finite', 'host': false, 'files': true},
  {'name': 'orb', 'host': false, 'files': true},
  {'name': 'settings', 'host': false, 'files': true},
  {'name': 'saves', 'host': false, 'files': true},
  {'name': 'name_entry', 'main': true, 'libs': th01_core_libs + ['core_text_lib'], 'files': true, 'fakes': ['program', 'scene']},
  {'name': 'ending', 'main': true, 'fakes': ['audio', 'program', 'scene'], 'libs': th01_core_libs + ['core_text_lib'], 'files': true},
  {'name': 'session', 'host': false, 'files': true},
  {'name': 'invincibility', 'host': false, 'files': true},
  {'name': 'gameplay', 'sources': th01_program_sources + th01_boss_fixtures, 'main': true, 'fakes': ['program'], 'libs': th01_core_libs + ['core_text_lib', 'core_audio_lib'], 'deps': ['avcodec', 'avutil', 'avformat', 'swresample', 'cc_libm'], 'files': true},
  {'name': 'video', 'host': false, 'files': true},
  {'name': 'colors', 'host': false, 'files': true},
  {'name': 'tram', 'host': false, 'files': true},
  {'name': 'ptn', 'host': false, 'files': true},
  {'name': 'grc', 'host': false, 'files': true},
  {'name': 'grf', 'host': false, 'files': true},
  {'name': 'pictures', 'host': false, 'files': true},
  {'name': 'stage_assets', 'host': false, 'files': true},
  {'name': 'stage_group', 'host': false, 'files': true},
  {'name': 'stage_objects', 'host': false, 'files': true},
  {'name': 'stage', 'host': false, 'files': true},
  {'name': 'stage_obstacles', 'parts': 2, 'host': false, 'files': true},
]

# Each test's sources beyond its own compile once, into
# th01_test_objects, and the test takes their objects from there. They
# link as objects, ahead of the libraries, as the fakes need.
th01_test_sources = []
th01_test_builds = []
foreach t : th01_tests
  t_sources = t.get('sources', [])
  if t.get('fakes', []).length() > 0
    t_sources += ['fakes/fake.c']
  endif
  foreach f : t.get('fakes', [])
    t_sources += ['fakes/' + f + '.c']
  endforeach
  foreach source : t_sources
    if source not in th01_test_sources
      th01_test_sources += source
    endif
  endforeach
  th01_test_builds += t + {'sources': t_sources}
endforeach
th01_test_objects = static_library(
  'th01_test_objects',
  th01_test_sources,
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  build_by_default: false,
)

foreach t : th01_test_builds
  t_name = t.get('name')
  t_objects = [th01_test_objects.extract_objects(t.get('sources'))]
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  t_libs = t.get('main', false) ? [th01_program_lib, th01_lib] : [th01_lib]
  foreach l : t.get('libs', th01_core_libs)
    t_libs += [get_variable(l)]
  endforeach
  t_deps = [core_dep, sdl3]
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
  t_exe = executable(
    'test_th01_' + t_name,
    'test_th01_' + t_name + '.c',
    objects: t_objects,
    implicit_include_directories: false,
    link_with: t_libs,
    dependencies: t_deps,
  )
  t_parts = t.get('parts', 1)
  if t_parts == 1
    test('th01/' + t_name, t_exe, suite: 'unit', env: t_env)
  else
    # Each part runs every t_parts-th case (tests/test.h), with a TEST_DIR
    # of its own.
    foreach k : range(1, t_parts + 1)
      k_env = t_env
      if 'TEST_DIR' in t_env
        k_env += {'TEST_DIR': t_env['TEST_DIR'] / k.to_string()}
      endif
      test(
        'th01/@0@/@1@'.format(t_name, k),
        t_exe,
        args: ['@0@/@1@'.format(k, t_parts)],
        suite: 'unit',
        env: k_env,
      )
    endforeach
  endif
endforeach
test(
  'replay/th01',
  executable(
    'test_th01_harness',
    'test_th01_harness.c',
    implicit_include_directories: false,
    link_with: [th01_harness_lib, th01_lib, core_hash_lib, core_config_lib, core_ini_lib, core_vfs_lib, core_image_lib, core_io_lib, core_base_lib],
    dependencies: [core_dep, sdl3],
  ),
  suite: 'unit',
  env: {'TEST_DIR': tests_tmp / 'th01' / 'harness'},
)
