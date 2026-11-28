# Each entry describes one th02 test executable beyond its own
# 'test_th02_<name>.c': extra sources, extra libs and deps (named as
# variables, resolved below with get_variable), its suite env, whether it
# needs the built-in sprite sheets, whether it wants the default program
# fake (fakes/program.c + fakes/fake.c; 'program: false' omits it), and a
# 'fakes' list of other module fakes it links (fakes/<name>.c). A fake is
# a complete definition of its module's header, so on every linker here
# it is never shadowed by th02_lib's real member (see
# th02-step11-design-fable.md section 2).
th02_tests = [
  {'name': 'input'},
  {'name': 'tram'},
  {'name': 'hud', 'fakes': ['score', 'tram']},
  {'name': 'hud_wipe', 'fakes': ['tram']},
  {'name': 'score'},
  {'name': 'draw'},
  {'name': 'shapes'},
  {'name': 'sprites_opaque'},
  {'name': 'sprites_zoom'},
  {'name': 'sprites_plane'},
  {'name': 'sprites_rect'},
  {'name': 'sprites_tiny'},
  {'name': 'sprites'},
  {'name': 'asset_sprites'},
  {'name': 'clip'},
  {'name': 'video'},
  {'name': 'tiny'},
  {'name': 'patterns'},
  {'name': 'performance'},
  {'name': 'background'},
  {'name': 'background_scroll'},
  {'name': 'background_setup'},
  {'name': 'background_render'},
  {'name': 'sparks', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'sprites': true},
  {'name': 'point_numbers', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'sprites': true},
  {'name': 'bomb_assets', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'sprites': true},
  {'name': 'bullets', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'sprites': true, 'fakes': ['random', 'performance']},
  {'name': 'gameplay_assets', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'sprites': true},
  {'name': 'ending_render', 'libs': ['core_image_lib', 'core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'sprites': true},
  {'name': 'fonts', 'libs': ['core_text_lib', 'core_image_lib', 'core_io_lib'], 'deps': ['sdl3_ttf', 'text_system', 'cc_libm']},
  {'name': 'title', 'libs': ['core_io_lib'], 'fakes': ['tram']},
  {'name': 'sound_effects', 'libs': ['core_hash_lib', 'core_io_lib']},
  {'name': 'music_wait', 'libs': ['core_hash_lib', 'core_io_lib'], 'deps': ['pc98_dep']},
  {'name': 'game_over', 'deps': ['pc98_dep'], 'fakes': ['tram']},
  {'name': 'high_score_entry', 'libs': ['core_io_lib'], 'fakes': ['tram']},
  {'name': 'high_score_entry_logic', 'libs': ['core_io_lib']},
  {'name': 'high_score_view'},
  {'name': 'high_score_view_render', 'libs': ['core_io_lib'], 'fakes': ['tram']},
  {'name': 'pause_menu'},
  {'name': 'pause_menu_render', 'fakes': ['tram']},
  {'name': 'menu'},
  {'name': 'options'},
  {'name': 'menu_render', 'libs': ['core_io_lib'], 'fakes': ['tram']},
  {'name': 'options_render', 'fakes': ['tram']},
  {'name': 'music_polygons', 'sources': ['th02_music_room_render.c'], 'libs': ['core_io_lib'], 'deps': ['pc98_dep']},
  {'name': 'music_room', 'deps': ['pc98_dep']},
  {'name': 'music_room_render', 'sources': ['th02_music_room_render.c'], 'libs': ['core_io_lib'], 'deps': ['pc98_dep']},
  {'name': 'music_data', 'libs': ['core_vfs_lib', 'core_io_lib'], 'deps': ['pc98_dep'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'music_data'}},
  {'name': 'wait', 'deps': ['pc98_dep']},
  {'name': 'fields', 'libs': ['core_io_lib'], 'fakes': ['tram']},
  {'name': 'gaiji', 'libs': ['core_io_lib']},
  {'name': 'palette', 'libs': ['core_io_lib']},
  {'name': 'mpn', 'libs': ['core_io_lib']},
  {'name': 'items', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'performance']},
  {'name': 'miss', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'tram', 'performance']},
  {'name': 'bomb', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'tram', 'performance']},
  {'name': 'bomb_render', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['tram']},
  {'name': 'shots', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'shot_fire', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random']},
  {'name': 'shot_hit', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score']},
  {'name': 'shot_render', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'player', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['score', 'performance']},
  {'name': 'player_render', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'bullet_spawn', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'performance']},
  {'name': 'pillars', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random']},
  {'name': 'stage_effects', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random']},
  {'name': 'enemies', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'performance']},
  {'name': 'shot_select', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'shot_select_render', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'dialogue_box', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'dialogue_render', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['tram']},
  {'name': 'dialogue_sequence', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['score', 'tram']},
  {'name': 'dialogue_slide', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['score', 'tram']},
  {'name': 'boss', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['score']},
  {'name': 'boss_strategy', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'meira', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'performance']},
  {'name': 'rika', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'performance']},
  {'name': 'stones', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'performance']},
  {'name': 'marisa', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'performance']},
  {'name': 'mima', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score']},
  {'name': 'sigma', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'performance']},
  {'name': 'stage_flow', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'gameplay', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['random', 'score', 'performance']},
  {'name': 'gameplay_memory', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'story', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'credits', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'verdict', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'ending', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'ending_assets', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'ending_images', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'ending_text', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'stages', 'libs': ['core_io_lib']},
  {'name': 'stage_assets', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'stage_scroll', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'stage_titles', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['tram']},
  {'name': 'stage_bonus', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['score']},
  {'name': 'stage_bonus_logic', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['score']},
  {'name': 'scripts', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
  {'name': 'stage_bonus_render', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep'], 'fakes': ['score', 'tram']},
  {'name': 'saves_format', 'libs': ['core_config_lib', 'core_ini_lib', 'core_vfs_lib', 'core_io_lib']},
  {'name': 'background_map', 'libs': ['core_io_lib']},
  {'name': 'tiles', 'libs': ['core_vfs_lib', 'core_io_lib']},
  {'name': 'saves_file', 'libs': ['core_config_lib', 'core_ini_lib', 'core_vfs_lib', 'core_io_lib'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'saves_file'}},
  {'name': 'settings', 'libs': ['core_config_lib', 'core_ini_lib', 'core_vfs_lib', 'core_io_lib'], 'env': {'TEST_DIR': tests_tmp / 'th02' / 'settings'}},
  {'name': 'demo', 'libs': ['core_vfs_lib', 'core_io_lib']},
  {'name': 'audio', 'sources': ['../audio_backend_fake.c'], 'libs': ['core_audio_lib', 'core_hash_lib', 'core_io_lib'], 'deps': ['pc98_dep', 'avcodec', 'avutil', 'avformat', 'swresample', 'cc_libm']},
  {'name': 'opening', 'libs': ['core_io_lib', 'core_vfs_lib', 'core_hash_lib'], 'deps': ['pc98_dep']},
]

foreach t : th02_tests
  t_name = t.get('name')
  t_sources = ['test_th02_' + t_name + '.c'] + t.get('sources', [])
  if t.get('program', true)
    t_sources += ['fakes/program.c', 'fakes/fake.c']
  endif
  foreach f : t.get('fakes', [])
    t_sources += ['fakes/' + f + '.c']
  endforeach
  t_libs = [th02_lib]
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
  'fakes/tram.c',
  implicit_include_directories: false,
  link_with: [th02_lib, core_gfx_gl_lib, core_gfx_lib, core_image_lib, core_math_lib, core_base_lib],
  dependencies: [sdl3, avcodec, avutil, swscale, cc_libm],
)
test(
  'th02/session',
  executable(
    'test_th02_session',
    'test_th02_session.c',
    'fakes/program.c', 'fakes/fake.c',
    implicit_include_directories: false,
    link_with: [test_lib, th02_lib],
  ),
  suite: 'unit',
)
test(
  'th02/random',
  executable(
    'test_th02_random',
    'test_th02_random.c',
    'fakes/program.c', 'fakes/fake.c',
    implicit_include_directories: false,
    link_with: [th02_lib, core_base_lib],
  ),
  suite: 'unit',
)
test(
  'th02/vector',
  executable(
    'test_th02_vector',
    'test_th02_vector.c',
    implicit_include_directories: false,
    link_with: test_lib,
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
)
# Links the real program.c, so no program fake here.
test(
  'th02/main',
  executable(
    'test_th02_main',
    'test_th02_main.c',
    'fakes/score.c',
    implicit_include_directories: false,
    link_with: [th02_lib, builtin_libs['th02'], core_io_lib, core_vfs_lib, core_hash_lib, core_audio_lib, core_base_lib],
    dependencies: [shell_game_dep, pc98_dep, sdl3],
  ),
  suite: 'unit',
)
