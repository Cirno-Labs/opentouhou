# Each runs test_<part>.c, part being its name with underscores for
# slashes unless it gives its own, with the extra sources that it lists.
# The variables in env point TEST_DIR and XDG_DATA_HOME to its directory
# under tmp, named after dir or part, and TEST_FONT_DIR to the built-in
# fonts.
th07_data = [
  'th07_anm_builder.c',
  'th07_data.c',
  '../gfx_recorder.c',
]
th07_test_libs = [
  th07_lib, stg_scene_strategy_lib, stg_chain_lib, stg_angle_lib, stg_timer_lib, stg_pbg4_lib, stg_lzss_lib,
  stg_msg_lib, msg_builder_lib, msg_check_lib, test_engine_file_lib, core_json_lib, core_vfs_lib, core_archive_lib, core_audio_lib,
  core_config_lib, core_ini_lib, core_io_lib, core_math_lib, core_base_lib, core_gfx_lib,
  core_image_lib, test_fonts_lib,
]
th07_gui_fakes = [
  'fakes/bullet_pool.c',
  'fakes/enemy.c',
  'fakes/item_pool.c',
  'fakes/player.c',
  'fakes/replay.c',
  'fakes/saves.c',
  'fakes/scene.c',
  'fakes/screen_effect.c',
  'fakes/stage.c',
]
# The modules around the gameplay of th07_play_setup.c.
th07_play_fakes = [
  'fakes/ascii.c',
  'fakes/gui.c',
  'fakes/gui_draw.c',
  'fakes/item_pool.c',
  'fakes/player.c',
  'fakes/replay.c',
  'fakes/saves.c',
  'fakes/scene.c',
  'fakes/screen_effect.c',
  'fakes/stage.c',
]
test_fonts = meson.project_source_root() / 'data' / 'fonts'
th07_tests = {
    'th07/buttons': {'deps': [test_deps]},
    'th07/gui': {
      'sources': th07_data + th07_gui_fakes + [
        'th07_gui_setup.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # The _ms tests run again against MS Gothic where $OPENTOUHOU_MSGOTHIC
    # names a msgothic.ttc.
    'th07/gui/text_image': {
      'part': 'th07_text_image',
      'sources': th07_data,
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
      'dir': 'test_th07_text_image',
    },
    'th07/gui/text_image/ms_gothic': {
      'part': 'th07_text_image_ms',
      'main': 'test_th07_text_image.c',
      'sources': th07_data,
      'c_args': ['-DTEST_MS_GOTHIC'],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
      'dir': 'test_th07_text_image_ms',
    },
    'th07/gui_msg': {
      'sources': th07_data + th07_gui_fakes + [
        'th07_gui_setup.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/replay': {'sources': ['replay_lzss_literals.c'], 'deps': [test_deps]},
    'th07/engine_config': {},
    'th07/progress': {},
    'th07/saves': {
      'sources': [
        'fakes/gameplay.c',
        'replay_lzss_literals.c',
      ],
      'env': ['TEST_DIR'],
    },
    'th07/scenes/scores': {
      'part': 'th07_scores',
      'sources': th07_data + [
        'fakes/gameplay.c',
        'fakes/gui.c',
      ],
      'env': ['TEST_DIR'],
    },
    'th07/scenes/ending': {'part': 'th07_ending', 'sources': th07_data, 'env': ['TEST_DIR']},
    'th07/scenes/music_room': {
      'part': 'th07_music_room',
      'sources': th07_data,
      'env': ['TEST_DIR'],
    },
    'th07/replay_chain': {
      'sources': [
        'fakes/enemy.c',
        'fakes/gameplay.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/player.c',
        'replay_lzss_literals.c',
      ],
    },
    'th07/session': {'sources': [
      'fakes/gui.c',
      'fakes/gui_draw.c',
      'fakes/player.c',
    ]},
    'th07/gameplay': {
      'sources': [
        'fakes/ascii.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/enemy_ecl_file.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/playfield.c',
        'fakes/replay.c',
        'fakes/saves.c',
        'fakes/scene.c',
        'fakes/screen_effect.c',
        'fakes/sound.c',
        'fakes/stage.c',
      ],
    },
    'th07/playfield': {'deps': [test_deps]},
    'th07/scene': {
      'sources': th07_data + ['fakes/gameplay.c'],
      'env': ['TEST_DIR'],
    },
    'th07/anm': {
      'sources': th07_data,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/stage': {
      'sources': th07_data + [
        'fakes/gui.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/anm/vm': {},
    'th07/anm/draw': {
      'sources': ['../gfx_recorder.c'],
      'env': ['TEST_FONT_DIR'],
    },
    'th07/anm/text': {
      'sources': ['../gfx_recorder.c'],
      'env': ['TEST_FONT_DIR'],
    },
    'th07/anm/text/ms_gothic': {
      'part': 'th07_anm_text_ms',
      'main': 'test_th07_anm_text.c',
      'sources': ['../gfx_recorder.c'],
      'c_args': ['-DTEST_MS_GOTHIC'],
      'env': ['TEST_FONT_DIR'],
    },
    'th07/screen_effect': {
      'sources': [
        '../gfx_recorder.c',
        'fakes/gameplay.c',
      ],
    },
    'th07/scenes/title': {
      'part': 'th07_title',
      'sources': th07_data + ['fakes/gameplay.c'],
      'env': ['TEST_DIR', 'TEST_FONT_DIR'],
    },
    'th07/ascii': {
      'sources': th07_data + [
        'fakes/gameplay.c',
        'fakes/player.c',
        'fakes/replay.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/scenes/bonus': {
      'part': 'th07_bonus',
      'sources': th07_data + ['fakes/replay.c'],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/scenes/game_over': {
      'part': 'th07_game_over',
      'sources': th07_data + [
        'fakes/ascii.c',
        'fakes/gui.c',
        'fakes/player.c',
        'fakes/playfield.c',
        'fakes/scene.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/scenes/pause': {
      'part': 'th07_pause',
      'sources': th07_data + [
        'fakes/ascii.c',
        'fakes/gameplay.c',
        'fakes/gui.c',
        'fakes/playfield.c',
        'fakes/scene.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/sound': {
      'sources': [
        '../audio_backend_fake.c',
        'th07_data.c',
      ],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Also rereads the retail dialogue in $TH07_DATA, with that test
    # skipped without it.
    'th07/data': {'sources': ['th07_data.c'], 'env': ['TEST_DIR', 'XDG_DATA_HOME']},
    'th07/effect_pool': {
      'sources': th07_data + [
        'fakes/player.c',
        'fakes/stage.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/player_shot_type': {'sources': ['th07_data.c'], 'env': ['TEST_DIR']},
    'th07/bomb': {
      'sources': th07_data + [
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/item_pool.c',
        'fakes/playfield.c',
        'fakes/replay.c',
        'fakes/scene.c',
        'fakes/screen_effect.c',
        'fakes/stage.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/item_pool': {
      'sources': th07_data + [
        'fakes/ascii.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/player.c',
        'fakes/playfield.c',
        'fakes/replay.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/enemy': {
      'sources': th07_data + [
        'fakes/ascii.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy_ecl.c',
        'fakes/enemy_ecl_file.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/playfield.c',
        'fakes/replay.c',
        'fakes/sound.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/enemy_ecl': {
      'sources': th07_data + th07_play_fakes + [
        'th07_ecl_builder.c',
        'th07_play_setup.c',
      ],
      'env': ['TEST_DIR'],
    },
    'th07/enemy_ecl_patterns': {
      'sources': th07_data + th07_play_fakes + [
        'fakes/enemy_ecl.c',
        'fakes/enemy_ecl_file.c',
        'th07_play_setup.c',
      ],
      'env': ['TEST_DIR'],
    },
    'th07/player': {
      'sources': th07_data + [
        'fakes/bomb.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/item_pool.c',
        'fakes/replay.c',
        'fakes/scene.c',
        'fakes/stage.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th07/bullet_pool': {
      'sources': th07_data + [
        'fakes/ascii.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/scene.c',
        'fakes/sound.c',
      ],
      'env': ['TEST_DIR'],
    },
    'th07/player_shots': {'sources': [
      '../gfx_recorder.c',
      'fakes/bomb.c',
      'fakes/effect_pool.c',
      'fakes/gui.c',
      'fakes/gui_draw.c',
    ]},
}
# Each test's sources beyond its own compile once, into
# th07_test_objects, and the test takes their objects from there. They
# link as objects, ahead of the libraries, as the fakes need.
th07_test_sources = []
foreach name, t : th07_tests
  foreach source : t.get('sources', [])
    if source not in th07_test_sources
      th07_test_sources += source
    endif
  endforeach
endforeach
th07_test_objects = static_library(
  'th07_test_objects',
  th07_test_sources,
  th07_strings[0],
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  build_by_default: false,
)
# Every test loads the game's strings.txt before its cases run.
th07_test_strings = static_library(
  'th07_test_strings',
  '../test_strings.c',
  test_strings_files['th07'],
  th07_strings[0],
  c_args: ['-DTEST_STRINGS_HEADER="th07/strings.h"'],
  implicit_include_directories: false,
  dependencies: [core_dep],
  build_by_default: false,
).extract_all_objects(recursive: false)
foreach name, t : th07_tests
  part = t.get('part', name.replace('/', '_'))
  t_objects = [th07_test_objects.extract_objects(t.get('sources', []))]
  t_objects += th07_test_strings
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  env = {}
  foreach var : t.get('env', [])
    env += {var: var == 'TEST_FONT_DIR' ? test_fonts : tests_tmp / t.get('dir', part)}
  endforeach
  test(
    name,
    executable(
      'test_' + part,
      t.get('main', 'test_' + part + '.c'),
      th07_strings[0],
      objects: t_objects,
      c_args: t.get('c_args', []),
      implicit_include_directories: false,
      link_with: th07_test_libs,
      dependencies: t.get('deps', [sdl3]),
    ),
    env: env,
    suite: 'unit',
  )
endforeach

