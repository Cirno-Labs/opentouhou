"""Folders of patches, as the harness and compare_retail read them.

A patches folder holds each patch as <root>/<id>/ with a patch.ini, as
othpatch installs them (docs/othpatch). Several folders are joined with
os.pathsep, as in PATH, and each patch id comes whole from the first
folder that has it: files are never merged across folders, which is the
mod stack's job.

The cases' thpatch-mirror.txt, beside their patches/ folder, pins the
thpatch tree that the cases were captured against: the mirror's commit
and, for each thpatch patch that a case loads, a hash of its files.
"""

import configparser
import functools
import hashlib
import os
from collections.abc import Iterable
from dataclasses import dataclass
from pathlib import Path

MIRROR_FILE = "thpatch-mirror.txt"
MIRROR_HEADER = """\
# The thpatch tree that the cases with mods were captured against: the
# commit of the thpatch mirror, then a line for each patch id that a case
# loads from it, with the sha256 of the sorted lines
# "PATH<TAB>SHA256" of every file in the patch's folder, PATH relative to
# it with '/'. tools/harness thpatch-mirror writes this file and every run
# with mods checks it (docs/REPLAY.md).
"""


def patch_roots(text: str) -> list[Path]:
    """Returns the patches folders of text, joined with os.pathsep."""
    return [Path(root) for root in text.split(os.pathsep) if root]


def patch_dirs(roots: list[Path]) -> dict[str, Path]:
    """Returns the folder of each patch, by id, in the first of roots that
    has one."""
    dirs: dict[str, Path] = {}
    for root in roots:
        for patch_ini in root.glob("*/patch.ini"):
            dirs.setdefault(patch_ini.parent.name, patch_ini.parent)
    return dirs


def patch_needs(patch_dir: Path) -> list[str]:
    """Returns the ids that the needs key of the patch.ini of patch_dir
    lists, separated by spaces."""
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    text = (patch_dir / "patch.ini").read_text("utf-8")
    ini.read_string("[patch]\n" + text)
    return ini.get("patch", "needs", fallback="").split()


@functools.cache
def patch_hash(patch_dir: Path) -> str:
    """Returns the hash of the files of patch_dir, as MIRROR_HEADER says.
    A process hashes each folder once."""
    lines = []
    for dirpath, _, filenames in os.walk(patch_dir):
        for name in filenames:
            path = Path(dirpath) / name
            data = hashlib.sha256(path.read_bytes()).hexdigest()
            lines.append(f"{path.relative_to(patch_dir).as_posix()}\t{data}\n")
    lines.sort()
    return hashlib.sha256("".join(lines).encode()).hexdigest()


@dataclass
class Mirror:
    """A thpatch-mirror.txt: the commit and each pinned patch's hash."""

    commit: str
    hashes: dict[str, str]


def find_mirror(case: Path) -> Path | None:
    """Returns where the thpatch-mirror.txt of the cases that case sits
    among belongs, which may be missing: beside the patches/ folder of the
    nearest folder above case that has one. None for a case outside the
    cases."""
    for folder in case.resolve().parents:
        if (folder / "patches").is_dir():
            return folder / MIRROR_FILE
    return None


def read_mirror(path: Path) -> Mirror:
    """Reads a thpatch-mirror.txt."""
    commit = ""
    hashes: dict[str, str] = {}
    for line in path.read_text("utf-8").splitlines():
        fields = line.split("#")[0].split()
        if not fields:
            continue
        if len(fields) != 2:
            raise ValueError(f"{path}: bad line {line!r}")
        if fields[0] == "commit":
            commit = fields[1]
        else:
            hashes[fields[0]] = fields[1]
    if not commit:
        raise ValueError(f"{path}: no commit line")
    return Mirror(commit, hashes)


def format_mirror(mirror: Mirror) -> str:
    """Returns the text of a thpatch-mirror.txt, patches in byte order."""
    lines = [f"commit {mirror.commit}"]
    lines += [
        f"{patch_id} {mirror.hashes[patch_id]}" for patch_id in sorted(mirror.hashes)
    ]
    return MIRROR_HEADER + "\n".join(lines) + "\n"


def mirror_mismatch(
    mirror: Mirror, dirs: dict[str, Path], patch_ids: Iterable[str]
) -> str | None:
    """Returns why the patches of patch_ids, as dirs finds them, differ
    from the tree that mirror pins, or None when the pinned ones match.
    Patches that mirror does not list are not checked."""
    for patch_id in patch_ids:
        pinned = mirror.hashes.get(patch_id)
        if pinned is None:
            continue
        patch_dir = dirs.get(patch_id)
        if patch_dir is None:
            return f"{patch_id} is missing"
        if patch_hash(patch_dir) != pinned:
            return f"{patch_dir} differs"
    return None
