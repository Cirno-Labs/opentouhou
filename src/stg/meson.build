stg_angle_lib = static_library(
  'stg_angle',
  'angle.c',
  implicit_include_directories: false,
  link_with: [core_math_lib],
)

stg_chain_lib = static_library(
  'stg_chain',
  'chain.c',
  implicit_include_directories: false,
)

stg_crypt_lib = static_library(
  'stg_crypt',
  'crypt.c',
  implicit_include_directories: false,
)

stg_lzss_lib = static_library(
  'stg_lzss',
  'lzss.c',
  implicit_include_directories: false,
)

stg_msg_lib = static_library(
  'stg_msg',
  'msg.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

stg_anm_image_lib = static_library(
  'stg_anm_image',
  'anm_image.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

stg_translator_lib = static_library(
  'stg_translator',
  'translator/anm.c',
  'translator/script.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_anm_image_lib, stg_msg_lib, core_toml_lib, core_translation_lib,
  ],
)

stg_pbg3_lib = static_library(
  'stg_pbg3',
  'archive/pbg3.c',
  implicit_include_directories: false,
  link_with: [core_archive_lib, stg_lzss_lib],
)

stg_pbg4_lib = static_library(
  'stg_pbg4',
  'archive/pbg4.c',
  implicit_include_directories: false,
  link_with: [core_archive_lib, stg_lzss_lib],
)

stg_pbgz_lib = static_library(
  'stg_pbgz',
  'archive/pbgz.c',
  implicit_include_directories: false,
  link_with: [core_archive_lib, stg_crypt_lib, stg_lzss_lib, stg_pbg4_lib],
)

stg_tha1_lib = static_library(
  'stg_tha1',
  'archive/tha1.c',
  implicit_include_directories: false,
  link_with: [core_archive_lib, stg_crypt_lib, stg_lzss_lib],
)

stg_random_lib = static_library(
  'stg_random',
  'random.c',
  implicit_include_directories: false,
)

stg_scene_strategy_lib = static_library(
  'stg_scene_strategy',
  'scene_strategy.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [stg_chain_lib],
)

stg_sse_lib = static_library(
  'stg_sse',
  'sse.c',
  implicit_include_directories: false,
  link_with: [core_math_lib],
)

stg_timer_lib = static_library(
  'stg_timer',
  'timer.c',
  implicit_include_directories: false,
)

stg_text_font_lib = static_library(
  'stg_text_font',
  'text_font.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

stg_engine_text_lib = static_library(
  'stg_engine_text',
  'engine_text.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

stg_note_lib = static_library(
  'stg_note',
  'note.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [stg_text_font_lib],
)

stg_replay_files_lib = static_library(
  'stg_replay_files',
  'replay_files.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

stg_wave_lib = static_library(
  'stg_wave',
  'wave.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

stg_midi_music_lib = static_library(
  'stg_midi_music',
  'midi_music.c',
  implicit_include_directories: false,
  link_with: [core_audio_lib, core_vfs_lib],
  dependencies: [midi_dep],
)
