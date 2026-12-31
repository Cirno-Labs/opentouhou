th11_data_sources = [
  'th11_data.c',
  '../tha1_builder.c',
]
th11_enemy_test = {
  'sources': th11_data_sources + [
    'th11_ecl_builder.c',
    'th11_enemy_setup.c',
    'th11_anm_builder.c',
    '../gfx_recorder.c',
    'fakes/bomb.c',
    'fakes/log.c',
    'fakes/player.c',
    'fakes/replay.c',
  ],
  'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
  'libs': [test_fonts_lib],
}
th11_tests = {
  'th11/gameplay': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
      'fakes/bomb.c',
      'fakes/bullet_pool.c',
      'fakes/enemy_pool.c',
      'fakes/gui.c',
      'fakes/hint.c',
      'fakes/item_pool.c',
      'fakes/laser_pool.c',
      'fakes/log.c',
      'fakes/pause.c',
      'fakes/player.c',
      'fakes/popup_pool.c',
      'fakes/spell_card.c',
      'fakes/stage.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/anm_patches': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    'libs': [mods_lib, stg_translator_lib, stg_anm_image_lib],
  },
  'th11/pause': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/laser_pool': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/bomb': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/bullet_pool': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/ending': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/enemy_callbacks': th11_enemy_test,
  'th11/enemy_ecl_anm': th11_enemy_test,
  'th11/enemy_ecl_move': th11_enemy_test,
  'th11/enemy_ecl_lasers': th11_enemy_test,
  'th11/enemy_ecl_self': th11_enemy_test,
  'th11/enemy_ecl_shots': th11_enemy_test,
  'th11/enemy_ecl_spawn': th11_enemy_test,
  'th11/enemy_ecl_world': th11_enemy_test,
  'th11/enemy_pool': th11_enemy_test,
  'th11/spell_time': {},
  'th11/spell_card': {
    'sources': th11_data_sources + [
      'th11_ecl_builder.c',
      'th11_anm_builder.c',
      '../gfx_recorder.c',
      'fakes/bomb.c',
      'fakes/log.c',
      'fakes/player.c',
      'fakes/replay.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/item_pool': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/gui': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/gui/msg': {
    'sources': th11_data_sources + ['th11_msg_builder.c'],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/angle': {},
  'th11/popup_pool': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/player_shots': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/player_character': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
      'fakes/bomb.c',
      'fakes/log.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/player_movement': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/shot_type': {
    'sources': th11_data_sources,
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/session': {},
  'th11/playfield': {},
  'th11/stage': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/replays': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/score_entry': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/scores': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/music_room': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/options': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/title': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/menu': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/loading': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/replay': {'sources': th11_data_sources},
  'th11/replay_runtime': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/hint': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/screen_effect': {'sources': ['../gfx_recorder.c']},
  'th11/anm_text': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/anm_text_native': {
    'sources': ['../gfx_recorder.c'],
    'env': ['TEST_FONT_DIR'],
    'libs': [test_fonts_lib],
  },
  'th11/ascii': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/anm_draw': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/render': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/anm_texture': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/d3dx': {},
  'th11/anm_file': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/anm_vm': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/anm_lists': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/buttons': {},
  'th11/chain': {},
  'th11/data': {
    'sources': th11_data_sources,
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/enemy_ecl_vm': {
    'sources': th11_data_sources + [
      'th11_ecl_builder.c',
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/enemy_ecl_file': {
    'sources': th11_data_sources + [
      'th11_ecl_builder.c',
      'th11_anm_builder.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/frame_timer': {},
  'th11/frame_timing': {},
  'th11/game': {},
  'th11/harness': {'libs': [th11_harness_lib, harness_lib]},
  'th11/main': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../gfx_recorder.c',
    ],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/random': {},
  'th11/saves': {'env': ['TEST_DIR', 'XDG_DATA_HOME']},
  'th11/progress': {'env': ['TEST_DIR', 'XDG_DATA_HOME']},
  'th11/settings': {},
  'th11/sound': {
    'sources': th11_data_sources + [
      'th11_anm_builder.c',
      'th11_loading.c',
      '../audio_backend_fake.c',
      '../gfx_recorder.c',
    ],
    'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
    'env': ['TEST_DIR', 'XDG_DATA_HOME'],
  },
  'th11/strings': {},
  'th11/scene_strategy': {},
  'th11/engine_config': {},
}
th11_test_libs = [
  th11_lib,
  th11_main_lib,
  stg_tha1_lib,
  stg_crypt_lib,
  stg_lzss_lib,
  stg_wave_lib,
  core_audio_lib,
  core_archive_lib,
  core_gfx_lib,
  core_image_lib,
  stg_text_font_lib,
  stg_replay_files_lib,
  core_scene_lib,
  test_engine_file_lib,
  core_json_lib,
  core_config_lib,
  core_ini_lib,
  core_vfs_lib,
  core_io_lib,
  core_math_lib,
  core_base_lib,
]
# Every test links TestStrings_Load (tests/test_strings.h).
th11_test_strings = static_library(
  'th11_test_strings',
  '../test_strings.c',
  c_args: ['-DTEST_STRINGS_HEADER="th11/strings.h"'],
  implicit_include_directories: false,
  dependencies: [core_dep],
  build_by_default: false,
).extract_all_objects(recursive: false)
foreach name, t : th11_tests
  part = name.replace('/', '_')
  env = {}
  foreach var : t.get('env', [])
    env += {var: var == 'TEST_FONT_DIR' ? meson.project_source_root() / 'data' / 'fonts' : tests_tmp / part}
  endforeach
  test(
    name,
    executable(
      'test_' + part,
      'test_' + part + '.c',
      t.get('sources', []),
      objects: [test_host_fake, th11_test_strings],
      implicit_include_directories: false,
      link_with: t.get('libs', []) + th11_test_libs,
      dependencies: t.get('deps', [sdl3, avcodec, avutil, avformat, swresample, cc_libm]),
    ),
    env: env,
    suite: 'unit',
  )
endforeach
th11_ecl_invalid = executable(
  'test_th11_enemy_ecl_vm_invalid',
  'test_th11_enemy_ecl_vm_invalid.c',
  th11_data_sources + [
    'th11_ecl_builder.c',
    'th11_anm_builder.c',
    '../gfx_recorder.c',
  ],
  objects: [test_host_fake],
  implicit_include_directories: false,
  link_with: th11_test_libs,
  dependencies: [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
)
foreach part, invalid : {
  'invalid': ['vm->pc >= 0', {}],
  'trace_invalid': ['memchr(text,', {'TH11_ECL_INVALID_TRACE': '1'}],
}
  test(
    'th11/enemy_ecl_vm_' + part,
    python,
    args: [expect_fatal, invalid[0], th11_ecl_invalid],
    env: {
      'TEST_DIR': tests_tmp / ('th11_enemy_ecl_vm_' + part),
      'XDG_DATA_HOME': tests_tmp / ('th11_enemy_ecl_vm_' + part),
    } + invalid[1],
    suite: 'unit',
  )
endforeach

th11_enemy_callbacks_invalid = executable(
  'test_th11_enemy_callbacks_invalid',
  'test_th11_enemy_callbacks_invalid.c',
  objects: [test_host_fake],
  implicit_include_directories: false,
  link_with: th11_test_libs,
  dependencies: [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
)
foreach name, invalid : {
  'update_past_end': ['update', '13', 'update hook 13 does not exist'],
  'damage_past_end': ['damage', '2', 'damage hook 2 does not exist'],
  'contact_negative': ['contact', '-1', 'contact hook -1 does not exist'],
}
  test(
    'th11/enemy_callbacks_' + name,
    python,
    args: [expect_fatal, invalid[2], th11_enemy_callbacks_invalid],
    env: {
      'TH11_ENEMY_HOOK_TABLE': invalid[0],
      'TH11_ENEMY_HOOK_INDEX': invalid[1],
    },
    suite: 'unit',
  )
endforeach
