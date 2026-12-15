# Each runs test_<part>.c, part being its name with underscores for
# slashes unless it gives its own, with the extra sources that it lists.
# The variables in env point TEST_DIR and XDG_DATA_HOME to its directory
# under tmp, named after part, and TEST_FONT_DIR to the built-in fonts.
test_fonts = meson.project_source_root() / 'data' / 'fonts'
th08_data = [
  'th08_anm_builder.c',
  'th08_data.c',
  '../gfx_recorder.c',
  '../pbgz_builder.c',
]
th08_test_libs = [
  th08_lib, msg_builder_lib, msg_check_lib, stg_scene_strategy_lib, stg_angle_lib, stg_chain_lib, stg_timer_lib, stg_pbgz_lib, stg_pbg4_lib, stg_crypt_lib,
  stg_lzss_lib, test_engine_file_lib, core_json_lib, core_vfs_lib, core_archive_lib,
  core_audio_lib, core_config_lib, core_ini_lib, core_io_lib, core_math_lib, core_base_lib,
  core_gfx_lib, core_image_lib, test_fonts_lib,
]
# The modules around the gameplay of th08_play_setup.c.
th08_play = [
  'th08_play_setup.c',
  'fakes/bomb.c',
  'fakes/bullet_pool.c',
  'fakes/effect_pool.c',
  'fakes/enemy.c',
  'fakes/enemy_ecl.c',
  'fakes/gui.c',
  'fakes/item_pool.c',
  'fakes/player.c',
  'fakes/screen_effect.c',
  'fakes/spell_card.c',
  'fakes/stage.c',
]
th08_tests = {
    'th08/bomb': {
      'sources': [
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/screen_effect.c',
        'fakes/spell_card.c',
        'fakes/stage.c',
      ],
    },
    'th08/buttons': {'deps': [test_deps]},
    # Builds its archives, and also reads the retail data in $TH08_DATA,
    # with the tests of it skipped without it.
    'th08/data': {
      'sources': th08_data + ['../audio_backend_fake.c'],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/bullet_pool': {
      'sources': [
        '../gfx_recorder.c',
        'fakes/effect_pool.c',
        'fakes/gui.c',
        'fakes/player.c',
        'fakes/spell_card.c',
        'th08_etama_setup.c',
      ],
    },
    # Builds its sprites and a script file with the timelines of each test.
    'th08/enemy': {
      'sources': th08_data + [
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy_ecl.c',
        'fakes/gui.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/spell_card.c',
        'th08_ecl_builder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Builds its script files and runs them on enemies of its own, and also
    # loads the retail ones in $TH08_DATA, with that test skipped without it.
    'th08/enemy_ecl': {
      'sources': th08_data + [
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/spell_card.c',
        'fakes/stage.c',
        'th08_ecl_builder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Runs each pattern function on an enemy of its own.
    'th08/enemy_ecl_patterns': {
      'sources': [
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/screen_effect.c',
        'fakes/spell_card.c',
        'fakes/stage.c',
      ],
    },
    # Builds the faces and runs the card on an enemy of its own.
    'th08/spell_card': {
      'sources': th08_data + [
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/stage.c',
        'th08_notes.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th08/item_pool': {
      'sources': [
        '../gfx_recorder.c',
        'fakes/effect_pool.c',
        'fakes/gui.c',
        'fakes/player.c',
        'fakes/spell_card.c',
        'th08_etama_setup.c',
      ],
    },
    'th08/effect_pool': {
      'sources': th08_data + [
        'fakes/enemy.c',
        'fakes/player.c',
        'fakes/spell_card.c',
        'fakes/stage.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/anm': {
      'sources': th08_data,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/anm/vm': {},
    # Builds its data files, and also runs the retail dialogues in
    # $TH08_DATA, with that test skipped without it.
    'th08/gui': {
      'sources': th08_data + [
        '../audio_backend_fake.c',
        'fakes/enemy.c',
        'fakes/bullet_pool.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/spell_card.c',
        'fakes/stage.c',
        'th08_gui_setup.c',
      ],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/gui_msg': {
      'sources': th08_data + [
        '../audio_backend_fake.c',
        'fakes/enemy.c',
        'fakes/bullet_pool.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/spell_card.c',
        'fakes/stage.c',
        'th08_gui_setup.c',
        'th08_notes.c',
      ],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th08/ascii': {
      'sources': th08_data,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/anm/draw': {
      'sources': ['../gfx_recorder.c'],
      'env': ['TEST_FONT_DIR'],
    },
    'th08/anm/text': {
      'sources': ['../gfx_recorder.c'],
      'env': ['TEST_FONT_DIR'],
    },
    'th08/playfield': {'deps': [test_deps]},
    'th08/scenes/bonus': {
      'part': 'th08_bonus',
      'sources': th08_play,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/scenes/game_over': {
      'part': 'th08_game_over',
      'sources': th08_play,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/scenes/gameplay': {
      'part': 'th08_gameplay',
      'sources': th08_play,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Builds its data files, and also reads the retail endings in
    # $TH08_DATA, with that test skipped without it.
    'th08/scenes/ending': {
      'part': 'th08_ending',
      'sources': th08_data + ['../audio_backend_fake.c'],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/scenes/music_room': {
      'part': 'th08_music_room',
      'sources': th08_data + ['../audio_backend_fake.c'],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/player': {
      'sources': th08_data + [
        'fakes/bomb.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/gui.c',
        'fakes/item_pool.c',
        'fakes/spell_card.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/player_shot_type': {'sources': th08_data, 'env': ['TEST_DIR']},
    'th08/player_shots': {
      'sources': th08_data + [
        'fakes/bomb.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/gui.c',
        'fakes/item_pool.c',
        'fakes/spell_card.c',
      ],
    },
    'th08/engine_config': {},
    'th08/progress': {},
    'th08/replay': {},
    # Reads the replays in $TH08_REPLAYS, and skips without it.
    'th08/replay/retail': {},
    'th08/replay_chain': {'sources': ['fakes/gui.c']},
    'th08/saves': {'env': ['TEST_DIR']},
    'th08/scene': {},
    'th08/scenes/pause': {
      'part': 'th08_pause',
      'sources': th08_play,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/scenes/scores': {
      'part': 'th08_scores',
      'sources': th08_data + [
        '../audio_backend_fake.c',
        'th08_notes.c',
      ],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th08/scenes/title': {
      'part': 'th08_title',
      'parts': 2,
      'sources': th08_data + [
        '../audio_backend_fake.c',
        'th08_notes.c',
      ],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th08/screen_effect': {'sources': ['../gfx_recorder.c']},
    'th08/session': {},
    # Builds its data files, and also runs the retail stages in $TH08_DATA,
    # with that test skipped without it.
    'th08/stage': {
      'sources': th08_data + [
        'fakes/gui.c',
        'fakes/player.c',
        'fakes/spell_card.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th08/sound': {
      'sources': th08_data + ['../audio_backend_fake.c'],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
}

# Each test's sources beyond its own compile once, into
# th08_test_objects, and the test takes their objects from there. They
# link as objects, ahead of the libraries, as the fakes need.
th08_test_sources = []
foreach name, t : th08_tests
  foreach source : t.get('sources', [])
    if source not in th08_test_sources
      th08_test_sources += source
    endif
  endforeach
endforeach
th08_test_objects = static_library(
  'th08_test_objects',
  th08_test_sources,
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  build_by_default: false,
)
foreach name, t : th08_tests
  part = t.get('part', name.replace('/', '_'))
  t_objects = [th08_test_objects.extract_objects(t.get('sources', []))]
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  t_exe = executable(
    'test_' + part,
    t.get('main', 'test_' + part + '.c'),
    objects: t_objects,
    c_args: t.get('c_args', []),
    implicit_include_directories: false,
    link_with: th08_test_libs,
    dependencies: t.get('deps', [sdl3]),
  )
  t_env = {}
  foreach var : t.get('env', [])
    t_env += {var: var == 'TEST_FONT_DIR' ? test_fonts : tests_tmp / part}
  endforeach
  # 'parts': N runs the test as N tests, each with every N-th case.
  t_parts = t.get('parts', 1)
  if t_parts == 1
    test(name, t_exe, env: t_env, suite: 'unit')
  else
    # Each part runs every t_parts-th case (tests/test.h), with directories
    # of its own: TEST_DIR and XDG_DATA_HOME both.
    foreach k : range(1, t_parts + 1)
      k_env = t_env
      foreach var : ['TEST_DIR', 'XDG_DATA_HOME']
        if var in t_env
          k_env += {var: t_env[var] / k.to_string()}
        endif
      endforeach
      test(
        '@0@/@1@'.format(name, k),
        t_exe,
        args: ['@0@/@1@'.format(k, t_parts)],
        env: k_env,
        suite: 'unit',
      )
    endforeach
  endif
endforeach
