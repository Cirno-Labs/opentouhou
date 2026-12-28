# othpatch changelog

## 1.2.0 (2026-12-28)

- Changed downloads to one zip per patch and game, from the server's
  newest/<game>/ folders, kept packed in patches/<game>/, which the
  games read as they are.
- Changed the patch list and messages to say which games get each
  patch.
- Changed updates to skip a patch whose zip did not change.
- Changed the progress bar to count each zip's bytes.
- Fixed a needed patch, such as latin, blocking games it does not list.

## 1.1.0 (2026-12-27)

- Changed where patches come from: one patch server,
  https://patches.opentouhou.org/, which holds the translations of
  thpatch.net. othpatch no longer contacts thpatch.net or
  any thcrap repository. The server lists its patches in patches.ini;
  each patch has a patch.ini and a files.txt with the SHA-256 and size
  of each file.
- Changed patch names to plain names, such as `en` or `latin`,
  without a repository. A bare argument is a language code or the name
  of a patch.
- Changed updates to replace the patches of the thcrap layout, such as
  thpatch/lang_en, with the server's patch of the same language or
  name, and to remove the old folders. othpatch prints a line for each,
  such as "thpatch/lang_en: removed, replaced by en".
- Changed `--list` to show only the languages for the games beside
  othpatch, and the mods that the server has for them, marking the
  installed ones.
- Fixed `--help` beside a mistyped option, which reported the mistake
  instead of printing the help.

## 1.0.1 (2026-11-20)

- Changed the text of `--help` and of command-line errors to a new
  format.
- Changed `--dir`, `--repo`, `--releases` and `--remove` given twice
  from using the last one to an error.

## 1.0.0 (2026-11-13)

- Added downloads of the thpatch.net translations for the games beside
  it: the language of the system, or the patch named on the command
  line.
- Added updates for the games beside it. othpatch asks first;
  `--update` installs without asking.
- Added updates for othpatch itself.
- Added `--releases <url>` to read another release index.
- Added support for paths longer than 260 characters on Windows.
