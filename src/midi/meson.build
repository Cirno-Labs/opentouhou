# MIDI songs and the synths that play them, one library for the
# layer.
midi_lib = static_library(
  'midi',
  'player.c',
  'smf.c',
  'song.c',
  'synth.c',
  'sf2/bank.c',
  'sf2/effects.c',
  'sf2/synth.c',
  'sf2/voice.c',
  implicit_include_directories: false,
  dependencies: [cc_libm],
)

midi_dep = declare_dependency(link_with: [midi_lib])
