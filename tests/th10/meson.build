# Each runs test_<part>.c, part being its name with underscores for
# slashes, with the extra sources that it lists.
th10_test_libs = [
  th10_lib, stg_chain_lib, core_json_lib, core_vfs_lib, core_archive_lib, core_config_lib,
  core_ini_lib, core_io_lib, core_math_lib, core_base_lib, core_gfx_lib, core_image_lib,
]
th10_tests = {
    'th10/buttons': {'deps': [test_deps]},
    'th10/game': {'deps': [test_deps]},
    'th10/settings': {},
}

foreach name, t : th10_tests
  part = t.get('part', name.replace('/', '_'))
  test(
    name,
    executable(
      'test_' + part,
      'test_' + part + '.c',
      t.get('sources', []),
      test_host_fake,
      implicit_include_directories: false,
      link_with: th10_test_libs,
      dependencies: t.get('deps', [sdl3]),
    ),
    suite: 'unit',
  )
endforeach
