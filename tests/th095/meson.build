# Each runs test_<part>.c, part being its name with underscores for
# slashes, with the extra sources that it lists. The variables in env
# point TEST_DIR and XDG_DATA_HOME to its directory under tmp, named
# after part, and TEST_FONT_DIR to the built-in fonts.
test_fonts = meson.project_source_root() / 'data' / 'fonts'
th095_data = [
  'th095_data.c',
  '../tha1_builder.c',
]
th095_menu = th095_data + [
  'th095_anm_builder.c',
  'th095_menu_setup.c',
  '../gfx_recorder.c',
]
th095_player = th095_data + [
  'th095_anm_builder.c',
  'th095_player_data.c',
  '../gfx_recorder.c',
]
th095_test_libs = [
  th095_lib, stg_angle_lib, stg_chain_lib, stg_random_lib, stg_scene_strategy_lib, stg_sse_lib, core_scene_lib, stg_tha1_lib, stg_crypt_lib, stg_lzss_lib, stg_replay_files_lib, core_json_lib, core_vfs_lib,
  test_engine_file_lib, core_archive_lib, core_config_lib, core_ini_lib, core_io_lib, core_math_lib, core_base_lib,
  core_gfx_lib, core_image_lib, stg_text_font_lib, test_fonts_lib,
  stg_wave_lib, core_audio_lib,
]
th095_ecl_file = th095_data + ['th095_ecl_builder.c']
th095_ecl = th095_player + ['th095_ecl_builder.c']
th095_tests = {
    'th095/anm': {
      'sources': th095_data + ['th095_anm_builder.c'],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/anm_draw': {
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/anm_text': {
      'sources': ['../gfx_recorder.c'],
      'env': ['TEST_FONT_DIR'],
    },
    'th095/ascii': {
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/bullet_pool': {
      'sources': th095_player,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/buttons': {'deps': [test_deps]},
    'th095/camera': {
      'sources': th095_ecl,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/data': {
      'sources': th095_data,
      'deps': [sdl3],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Each builds its ECL files; the ecl ones run them on one enemy, the
    # pool one on the pool's.
    'th095/enemy/ecl/file': {
      'sources': th095_ecl_file,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/enemy/ecl/move': {
      'sources': th095_ecl_file,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/enemy/ecl/patterns': {
      'sources': th095_ecl,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/enemy/ecl/shots': {
      'sources': th095_ecl,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/enemy/ecl/vm': {
      'sources': th095_ecl_file,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/enemy/ecl/world': {
      'sources': th095_ecl_file,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/enemy/pool': {
      'sources': th095_ecl,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/engine_config': {},
    'th095/frame_timer': {},
    'th095/game': {
      'sources': [
        'fakes/loading.c',
        'fakes/scene.c',
      ],
      'deps': [test_deps],
    },
    'th095/gui': {
      'sources': th095_player,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/item_pool': {
      'sources': th095_player,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/laser_pool': {
      'sources': th095_player,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/loading': {
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/menu': {'deps': [test_deps]},
    'th095/scenes/music_room': {'part': 'th095_music_room'},
    'th095/photo/print': {
      'sources': th095_player,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/photo/score': {
      'sources': th095_ecl,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/progress': {'env': ['TEST_DIR']},
    'th095/replay': {},
    'th095/replay_save': {'env': ['TEST_DIR']},
    'th095/result_menu': {
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/render': {
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/scenes/title': {
      'part': 'th095_title',
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/scenes/gameplay': {
      'part': 'th095_gameplay',
      'sources': th095_ecl,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/scenes/pause': {
      'part': 'th095_pause',
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th095/scenes/result': {
      'part': 'th095_result',
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/scenes/help': {
      'part': 'th095_help',
      'sources': th095_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th095/scenes/replays': {
      'part': 'th095_replays',
      'sources': th095_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th095/scenes/select': {
      'part': 'th095_select',
      'sources': th095_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th095/scenes/options': {
      'part': 'th095_options',
      'sources': th095_menu,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    'th095/player': {
      'sources': th095_player,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/saves': {'env': ['TEST_DIR']},
    'th095/screen_effect': {'sources': ['../gfx_recorder.c']},
    'th095/session': {},
    'th095/settings': {},
    # Builds its data files, and also runs the retail worlds in $TH095_DATA,
    # with that test skipped without it.
    'th095/spell_card': {
      'sources': th095_player,
      'deps': [sdl3, test_deps],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/stage': {
      'sources': th095_data + [
        'th095_anm_builder.c',
        '../gfx_recorder.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th095/sound': {
      'sources': th095_data + ['../audio_backend_fake.c'],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
}

# Every test links TestStrings_Load (tests/test_strings.h).
th095_test_strings = static_library(
  'th095_test_strings',
  '../test_strings.c',
  c_args: ['-DTEST_STRINGS_HEADER="th095/strings.h"'],
  implicit_include_directories: false,
  dependencies: [core_dep],
  build_by_default: false,
).extract_all_objects(recursive: false)
foreach name, t : th095_tests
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
      objects: [test_host_fake, th095_test_strings],
      implicit_include_directories: false,
      link_with: th095_test_libs,
      dependencies: t.get('deps', [sdl3]),
    ),
    env: env,
    suite: 'unit',
  )
endforeach
