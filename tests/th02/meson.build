# Each entry describes one th02 test executable beyond its own
# 'test_th02_<name>.c': extra sources, extra libs and deps (named as
# variables, resolved below with get_variable), its suite env, whether it
# needs the built-in sprite sheets, whether it wants the default program
# fake (fakes/program.c + fakes/fake.c; 'program: false' omits it),
# whether it links th02_main_lib ('main: true': the program and scenes),
# and a 'fakes' list of other module fakes it links (fakes/<name>.c;
# pc98/<path> is ../pc98/fakes/<path>.c). A fake is a complete definition
# of its module's header, so on every linker here it is never shadowed by
# the real member of th02_lib or a pc98 module library (see
# th02-step11-design-fable.md section 2).
th02_tests = [
  {'name': 'input'},
  {'name': 'tram', 'libs': ['core_io_lib']},
  {'name': 'hud', 'fakes': ['score']},
  {'name': 'hud_wipe'},
  {'name': 'score'},
  {'name': 'draw'},
  {'name': 'shapes'},
  {'name': 'sprites_opaque'},
  {'name': 'sprites_zoom'},
  {'name': 'sprites_plane'},
  {'name': 'sprites_rect'},
  {'name': 'sprites_tiny'},
  {'name': 'sprites'},
  {'name': 'clip'},
  {'name': 'video'},
  {'name': 'tiny'},
  {'name': 'patterns'},
  {'name': 'performance'},
  {'name': 'background'},
  {'name': 'dialogue', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['background', 'playfield', 'player', 'score']},
  {'name': 'stage', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['background', 'enemy_pool', 'playfield']},
  {'name': 'effect_pool', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['playfield', 'pc98/zun/random']},
  {'name': 'bomb_assets', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'sprites': true},
  {'name': 'font_assets', 'libs': ['core_text_lib', 'core_image_lib', 'core_io_lib'], 'deps': ['sdl3_ttf', 'text_system', 'cc_libm']},
  {'name': 'sound_effects', 'libs': ['core_hash_lib', 'core_io_lib']},
  {'name': 'music_fade', 'libs': ['core_hash_lib', 'core_io_lib'], 'deps': ['core_dep']},
  {'name': 'game_over', 'deps': ['core_dep'], 'main': true, 'fakes': ['gameplay', 'scene']},
  {'name': 'options', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'main': true, 'fakes': ['audio', 'scene']},
  {'name': 'high_scores', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'main': true, 'fakes': ['audio', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'high_scores'}},
  {'name': 'pause', 'main': true, 'fakes': ['gameplay', 'scene', 'stage']},
  {'name': 'music_room', 'libs': ['core_io_lib'], 'deps': ['core_dep'], 'main': true, 'fakes': ['audio', 'scene']},
  {'name': 'select', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'main': true, 'fakes': ['audio', 'scene']},
  {'name': 'music_data', 'libs': ['core_vfs_lib', 'core_io_lib'], 'deps': ['core_dep'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'music_data'}},
  {'name': 'menu'},
  {'name': 'wait', 'deps': ['core_dep']},
  {'name': 'gaiji', 'libs': ['core_io_lib']},
  {'name': 'palette', 'libs': ['core_io_lib']},
  {'name': 'mpn', 'libs': ['core_io_lib']},
  {'name': 'item_pool', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['performance', 'player', 'playfield', 'pc98/zun/random', 'score']},
  {'name': 'bomb', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['performance', 'playfield', 'pc98/zun/random', 'score']},
  {'name': 'player', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['bullet_pool', 'performance', 'playfield', 'pc98/zun/random', 'score']},
  {'name': 'pillar_pool', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['player', 'playfield', 'pc98/zun/random']},
  {'name': 'enemy_pool', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['performance', 'player', 'playfield', 'pc98/zun/random', 'score']},
  {'name': 'boss', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'fakes': ['score']},
  {'name': 'gameplay', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'sprites': true, 'fakes': ['audio', 'pc98/zun/random', 'score', 'performance']},
  {'name': 'ending', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'main': true, 'fakes': ['audio', 'saves', 'scene']},
  {'name': 'stage_assets', 'libs': ['core_io_lib']},
  {'name': 'bonus', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'main': true, 'fakes': ['bomb', 'effect_pool', 'gameplay', 'item_pool', 'performance', 'player', 'saves', 'scene', 'score', 'stage']},
  {'name': 'sprite_assets', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep']},
  {'name': 'scripts', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep']},
  {'name': 'saves_format', 'libs': ['core_config_lib', 'core_ini_lib', 'core_vfs_lib', 'core_io_lib'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'saves_format'}},
  {'name': 'tiles', 'libs': ['core_vfs_lib', 'core_io_lib']},
  {'name': 'saves_file', 'libs': ['core_config_lib', 'core_ini_lib', 'core_vfs_lib', 'core_io_lib'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'saves_file'}},
  {'name': 'settings', 'libs': ['core_config_lib', 'core_ini_lib', 'core_vfs_lib', 'core_io_lib'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'settings'}},
  {'name': 'demo', 'libs': ['core_vfs_lib', 'core_io_lib'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'demo'}},
  {'name': 'audio', 'sources': ['../audio_backend_fake.c'], 'libs': ['core_audio_lib', 'core_hash_lib', 'core_io_lib'], 'deps': ['core_dep', 'avcodec', 'avutil', 'avformat', 'swresample', 'cc_libm']},
  {'name': 'title', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['core_dep'], 'main': true, 'fakes': ['audio', 'scene'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'title'}},
]

foreach t : th02_tests
  t_name = t.get('name')
  t_sources = ['test_th02_' + t_name + '.c'] + t.get('sources', [])
  t_objects = []
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  if t.get('program', true)
    t_sources += [
      'fakes/program.c',
      'fakes/fake.c',
    ]
  endif
  foreach f : t.get('fakes', [])
    if f.startswith('pc98/')
      t_sources += ['../pc98/fakes/' + f.substring(5) + '.c']
    else
      t_sources += ['fakes/' + f + '.c']
    endif
  endforeach
  t_libs = t.get('main', false) ? [th02_main_lib, th02_lib] : [th02_lib]
  foreach l : t.get('libs', [])
    t_libs += [get_variable(l)]
  endforeach
  t_libs += [core_base_lib]
  t_deps = [sdl3]
  foreach d : t.get('deps', [])
    t_deps += [get_variable(d)]
  endforeach
  if t.get('sprites', false)
    t_env = {
      'TEST_SPRITE_DIR': meson.project_source_root() / 'src' / 'th02' / 'sprites',
    }
  else
    t_env = t.get('env', {})
  endif
  test(
    'th02/' + t_name,
    executable(
      'test_th02_' + t_name,
      t_sources,
      objects: t_objects,
      implicit_include_directories: false,
      link_with: t_libs,
      dependencies: t_deps,
    ),
    suite: 'unit',
    env: t_env,
  )
endforeach

# One-off executables and tests outside the common th02_lib+sdl3 shape.
executable(
  'test_th02_presenter_gl',
  'test_th02_presenter_gl.c',
  implicit_include_directories: false,
  link_with: [th02_lib, core_gfx_gl_lib, core_gfx_lib, core_image_lib, core_math_lib, core_base_lib],
  dependencies: [sdl3, avcodec, avutil, swscale, cc_libm],
)
test(
  'th02/session',
  executable(
    'test_th02_session',
    'test_th02_session.c',
    implicit_include_directories: false,
    link_with: [test_lib, th02_lib, core_base_lib],
  ),
  suite: 'unit',
)
test(
  'th02/vector',
  executable(
    'test_th02_vector',
    'test_th02_vector.c',
    implicit_include_directories: false,
    link_with: [test_lib, pc98_zun_math16_lib],
    dependencies: [core_dep, test_deps],
  ),
  suite: 'unit',
)
# Boots the real program (th02_main_lib) over fakes of every loader and
# screen it calls, so no program fake here.
test(
  'th02/program',
  executable(
    'test_th02_program',
    'test_th02_program.c',
    'fakes/fake.c',
    'fakes/data.c',
    'fakes/audio.c',
    'fakes/bonus.c',
    'fakes/ending.c',
    'fakes/font_assets.c',
    'fakes/game_over.c',
    'fakes/music_room.c',
    'fakes/options.c',
    'fakes/gameplay.c',
    'fakes/logo.c',
    '../pc98/fakes/zun/logo1.c',
    'fakes/select.c',
    'fakes/title.c',
    'fakes/present.c',
    'fakes/saves.c',
    'fakes/score.c',
    'fakes/high_scores.c',
    'fakes/scenes/high_scores.c',
    'fakes/scenes/name_entry.c',
    'fakes/scripts.c',
    'fakes/sprite_assets.c',
    objects: test_host_fake,
    implicit_include_directories: false,
    link_with: [th02_main_lib, th02_lib, core_io_lib, core_vfs_lib, core_hash_lib, core_audio_lib, core_base_lib],
    dependencies: [core_dep, sdl3],
  ),
  suite: 'unit',
)
