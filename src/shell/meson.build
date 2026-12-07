if not build_games
  subdir_done()
endif

# The built-in files of the games below builtin. Each game lists the ones
# that it carries, and the build packs them into a zip that is linked into
# that game's programs (see the games in meson.build).
shell_builtin_dir = meson.current_source_dir() / 'builtin'
shell_pack_zip = files('../../tools/meson/pack_zip')
shell_embed_binary = files('../../tools/meson/embed_binary')
