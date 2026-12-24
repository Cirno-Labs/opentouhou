# Each runs test_<part>.c, part being its name with underscores for
# slashes, with the extra sources and libraries that it lists. The
# variables in env point TEST_DIR and XDG_DATA_HOME to its directory under
# tmp, named after part, and TEST_FONT_DIR to the built-in fonts.
test_fonts = meson.project_source_root() / 'data' / 'fonts'
th10_data = [
  'th10_data.c',
  '../tha1_builder.c',
]
th10_menu = th10_data + [
  'th10_anm_builder.c',
  'th10_ecl_builder.c',
  'th10_menu_setup.c',
  '../gfx_recorder.c',
]
th10_test_libs = [
  th10_lib, stg_scene_strategy_lib, stg_angle_lib, stg_random_lib, stg_sse_lib, stg_chain_lib, stg_tha1_lib, stg_crypt_lib, stg_lzss_lib, stg_replay_files_lib, core_json_lib, core_vfs_lib,
  test_engine_file_lib, core_archive_lib, core_config_lib, core_ini_lib, core_io_lib, core_math_lib, core_base_lib,
  core_gfx_lib, core_image_lib, stg_text_font_lib, test_fonts_lib,
  stg_wave_lib, core_audio_lib,
]
th10_tests = {
    # Builds its ANM files, and also runs the retail ones in $TH10_DATA,
    # with that test skipped without it.
    'th10/anm': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/anm_draw': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/anm_text': {
      'sources': ['../gfx_recorder.c'],
      'env': ['TEST_FONT_DIR'],
    },
    'th10/ascii': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Builds the bombs' scripts of bullet.anm.
    'th10/bomb': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        'fakes/item_pool.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/buttons': {'deps': [test_deps]},
    'th10/data': {
      'sources': th10_data,
      'deps': [sdl3],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/bullet_pool': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
        'fakes/item_pool.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Builds its ECL files, and also loads the retail ones in $TH10_DATA,
    # with that test skipped without it.
    'th10/enemy/ecl/file': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        'th10_ecl_builder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/enemy/ecl/move': {
      'sources': th10_data + [
        'th10_ecl_builder.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/enemy/ecl/shots': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        'th10_ecl_builder.c',
        '../gfx_recorder.c',
        'fakes/item_pool.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/enemy/ecl/world': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        'th10_ecl_builder.c',
        '../gfx_recorder.c',
        'fakes/item_pool.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/enemy/ecl/vm': {
      'sources': th10_data + [
        'th10_ecl_builder.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/enemy/pool': {
      'sources': th10_data + [
        'th10_ecl_builder.c',
        'fakes/item_pool.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/engine_config': {},
    'th10/frame_timer': {},
    'th10/gui': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        'th10_ecl_builder.c',
        'th10_msg_builder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Builds its dialogue files, and also reads the retail ones in
    # $TH10_DATA, with that test skipped without it.
    'th10/gui/msg': {
      'sources': th10_data + ['th10_msg_builder.c'],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Also boots the retail data in $TH10_DATA to the title, with that
    # test skipped without it.
    'th10/game': {
      'sources': ['../gfx_recorder.c'],
      'deps': [test_deps],
    },
    'th10/harness': {'libs': [th10_harness_lib, harness_lib]},
    'th10/hint': {},
    'th10/item_pool': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/laser_pool': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
        'fakes/item_pool.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/loading': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/menu': {'deps': [test_deps]},
    # Also loads the replays in the folder that $TH10_REPLAYS names, with
    # that test skipped without it.
    # Builds its shot types, and also loads the retail ones in $TH10_DATA,
    # with that test skipped without it.
    'th10/player': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        'th10_ecl_builder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/progress': {},
    'th10/replay': {},
    'th10/saves': {'env': ['TEST_DIR']},
    # Builds its scripts, and also loads the retail ones in $TH10_DATA,
    # with that test skipped without it.
    'th10/scenes/ending': {
      'part': 'th10_ending',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/scenes/game_over': {
      'part': 'th10_game_over',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/scenes/gameplay': {
      'part': 'th10_gameplay',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/scenes/music_room': {'part': 'th10_music_room'},
    'th10/scenes/pause': {
      'part': 'th10_pause',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/render': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/scenes/options': {
      'part': 'th10_options',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/scenes/replays': {
      'part': 'th10_replays',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/scenes/scores': {
      'part': 'th10_scores',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/scenes/select': {
      'part': 'th10_select',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/scenes/title': {
      'part': 'th10_title',
      'sources': th10_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th10/screen_effect': {'sources': ['../gfx_recorder.c']},
    'th10/session': {},
    'th10/settings': {},
    'th10/sound': {
      'sources': th10_data + ['../audio_backend_fake.c'],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th10/spell_card': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        'th10_ecl_builder.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/stage.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Builds its data files, and also runs the retail stages in $TH10_DATA,
    # with that test skipped without it.
    'th10/stage': {
      'sources': th10_data + [
        'th10_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
}

# Every test loads the game's strings.txt before its cases run.
th10_test_strings = static_library(
  'th10_test_strings',
  '../test_strings.c',
  test_strings_files['th10'],
  th10_strings[0],
  c_args: ['-DTEST_STRINGS_HEADER="th10/strings.h"'],
  implicit_include_directories: false,
  dependencies: [core_dep],
  build_by_default: false,
).extract_all_objects(recursive: false)
foreach name, t : th10_tests
  part = t.get('part', name.replace('/', '_'))
  env = {}
  foreach var : t.get('env', [])
    env += {var: var == 'TEST_FONT_DIR' ? test_fonts : tests_tmp / part}
  endforeach
  test(
    name,
    executable(
      'test_' + part,
      'test_' + part + '.c',
      t.get('sources', []),
      th10_strings[0],
      objects: [test_host_fake, th10_test_strings],
      implicit_include_directories: false,
      link_with: t.get('libs', []) + th10_test_libs,
      dependencies: t.get('deps', [sdl3]),
    ),
    env: env,
    suite: 'unit',
  )
endforeach
