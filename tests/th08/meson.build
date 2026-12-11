# Each runs test_<part>.c, part being its name with underscores for
# slashes, with the extra sources that it lists.
th08_test_libs = [
  th08_lib, stg_chain_lib, stg_pbgz_lib, stg_pbg4_lib, stg_crypt_lib, stg_lzss_lib, stg_translation_lib, core_patch_lib, core_json_lib, core_vfs_lib, core_archive_lib,
  core_config_lib, core_ini_lib, core_io_lib, core_math_lib, core_base_lib, core_gfx_lib, core_image_lib,
]
th08_tests = {
    'th08/buttons': {'deps': [test_deps]},
    # Reads the retail data in $TH08_DATA, and skips without it.
    'th08/data': {'deps': [test_deps]},
}

foreach name, t : th08_tests
  part = t.get('part', name.replace('/', '_'))
  test(
    name,
    executable(
      'test_' + part,
      'test_' + part + '.c',
      t.get('sources', []),
      test_host_fake,
      implicit_include_directories: false,
      link_with: th08_test_libs,
      dependencies: t.get('deps', [sdl3]),
    ),
    suite: 'unit',
  )
endforeach
