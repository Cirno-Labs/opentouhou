"""Stamps that let a check skip a run whose inputs did not change.

A run's key is the sha256 of its inputs: the programs it runs, the files
it reads and any text that changes its outcome, such as a data
directory. A stamp file holds the key of the last run that passed. A
check runs again only when the key differs from its stamp, and removes
the stamp first, so a run that fails leaves none and runs next time.

A program's digest leaves out what a build changes on every commit
without changing what the program does: the commit in a development
version, as in 0.1.0-dev+abcdef0, and the GNU build ID, a hash of the
whole file. So a commit that changes only th07 leaves the key of every
other game as it was, even after their programs are linked again.

Large data, such as a disk image of several GB, goes into a key by the
path, size and modification time of each of its files instead of its
contents. A missing input raises MissingInput: a key without it would
not say what the run reads.
"""

import hashlib
import re
from pathlib import Path

# The commit that tools/shared/versioning.py adds to a development
# version, at least seven hex digits after "-dev+".
VERSION_COMMIT = re.compile(rb"(-dev\+)[0-9a-f]{7,40}")
# The ELF note of a GNU build ID: name size 4, SHA-1 ID of 20 bytes,
# type NT_GNU_BUILD_ID (3) and the name "GNU".
BUILD_ID = re.compile(
    rb"(\x04\x00\x00\x00\x14\x00\x00\x00\x03\x00\x00\x00GNU\x00).{20}", re.DOTALL
)
BUILD_ID_BLANK = b"\0" * 20


class MissingInput(Exception):
    """An input of a run that does not exist."""

    def __init__(self, path: Path) -> None:
        super().__init__(f"missing input: {path}")


def encode(text: str) -> bytes:
    """Return the bytes of a text, a file name that is not UTF-8 too, such
    as the Shift-JIS names of a game's files."""
    return text.encode(errors="surrogateescape")


def existing(path: Path) -> Path:
    """Return path, or raise MissingInput when it does not exist."""
    if not path.exists():
        raise MissingInput(path)
    return path


def program_bytes(data: bytes) -> bytes:
    """Return a program's bytes without its version commit and build ID."""
    data = VERSION_COMMIT.sub(rb"\1", data)
    return BUILD_ID.sub(lambda match: match[1] + BUILD_ID_BLANK, data)


def file_digest(path: Path, program: bool = False) -> str:
    """Return the sha256 of a file, of a program as program_bytes gives it."""
    data = existing(path).read_bytes()
    if program:
        data = program_bytes(data)
    return hashlib.sha256(data).hexdigest()


def tree_digest(path: Path) -> str:
    """Return the sha256 of a file, or of a directory's files: their
    paths below it and their contents, in the order of their paths."""
    if existing(path).is_file():
        return file_digest(path)
    digest = hashlib.sha256()
    for file in sorted(path.rglob("*")):
        if file.is_file():
            digest.update(encode(file.relative_to(path).as_posix()) + b"\0")
            digest.update(file_digest(file).encode())
    return digest.hexdigest()


def stat_digest(path: Path) -> str:
    """Return the sha256 of the absolute path, size and modification time
    of a file, or of each file in a directory, in the order of their
    paths."""
    root = existing(path).resolve()
    files = [root] if root.is_file() else sorted(root.rglob("*"))
    digest = hashlib.sha256(encode(root.as_posix()) + b"\0")
    for file in files:
        if file.is_file():
            info = file.stat()
            name = file.relative_to(root).as_posix()
            digest.update(encode(f"{name} {info.st_size} {info.st_mtime_ns}\n"))
    return digest.hexdigest()


def run_key(
    texts: list[str],
    programs: list[Path],
    inputs: list[Path],
    stats: list[Path] | None = None,
) -> str:
    """Return the key of a run from its texts, programs, input files or
    directories, and the files or directories that count by their stat."""
    digest = hashlib.sha256()
    parts = [
        *(f"text {text}" for text in texts),
        *(f"program {file_digest(path, program=True)}" for path in programs),
        *(f"input {tree_digest(path)}" for path in inputs),
        *(f"stat {stat_digest(path)}" for path in stats or []),
    ]
    for part in parts:
        digest.update(encode(part) + b"\n")
    return digest.hexdigest()


def is_fresh(stamp: Path, key: str) -> bool:
    """Return whether the stamp holds the key: a run with it passed."""
    try:
        return stamp.read_text() == key
    except OSError:
        return False


def record(stamp: Path, key: str) -> None:
    """Write the key of a run that passed into its stamp."""
    stamp.parent.mkdir(parents=True, exist_ok=True)
    stamp.write_text(key)


def clear(stamp: Path) -> None:
    """Remove a stamp before its run, so that a failed run has none."""
    stamp.unlink(missing_ok=True)
