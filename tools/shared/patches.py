"""Folders of patches, the patch store and the cases' pin of it, as the
harness and compare_retail read them.

A patches folder holds each patch as <root>/<id>/ with a patch.ini and
a files.txt, as othpatch installs them (docs/othpatch). Several folders
are joined with os.pathsep, as in PATH, and each patch id comes whole
from the first folder that has it: files are never merged across
folders, which is the mod stack's job.

The patch store (https://patches.opentouhou.org/) keeps every version
of each patch: <id>/v/<sha256 of its files.txt>.txt is a manifest, the
lines "SHA256 SIZE PATH" of files.txt, and any path with ?sha256=H is
the body H. Beside our patches it keeps thpatch's own, unlisted, as
thcrap.<repo>.<patch>, for the original games to load under thcrap.

The cases' thpatch-mirror.txt, beside their patches/ folder, pins the
version of the store that the cases were captured against: a version
label, then the manifest of each patch that a case loads from the
store, thcrap.* ones included. An installed patch matches the pin when
the sha256 of its files.txt is the pinned one. A thcrap tree, such as
the one fetch_pinned writes, holds thcrap's patches as
<thcrap>/repos/<repo>/<patch>/, each with a files.txt too.
"""

import configparser
import hashlib
import json
import os
import shutil
import time
import urllib.error
import urllib.request
from collections.abc import Callable, Iterable
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path
from urllib.parse import quote

MIRROR_FILE = "thpatch-mirror.txt"
MIRROR_HEADER = """\
# The version of the patch store that the cases with mods were captured
# against: its label, then a line for each patch that a case loads from
# the store, and for each of thpatch's own patches that the original
# loads under thcrap (thcrap.<repo>.<patch>), with the sha256 of the
# patch's files.txt, which the store keeps as <id>/v/<sha256>.txt.
# tools/harness thpatch-mirror writes this file, fetch-pinned fetches
# the patches it pins, and every run with mods checks them
# (docs/REPLAY.md).
"""
STORE_URL = "https://patches.opentouhou.org/"
THCRAP_PREFIX = "thcrap."
FILES_TXT = "files.txt"
OBJECTS = ".objects"
USER_AGENT = "opentouhou-harness"
RETRIES = 4
FETCH_THREADS = 8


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


def read_patch_ini(text: str) -> configparser.SectionProxy:
    """Parses the text of a patch.ini."""
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    ini.read_string("[patch]\n" + text)
    return ini["patch"]


def patch_ini(patch_dir: Path) -> configparser.SectionProxy:
    """Returns the keys of the patch.ini of patch_dir."""
    return read_patch_ini((patch_dir / "patch.ini").read_text("utf-8"))


def patch_needs(patch_dir: Path) -> list[str]:
    """Returns the ids that the needs key of the patch.ini of patch_dir
    lists, separated by spaces."""
    return patch_ini(patch_dir).get("needs", "").split()


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def manifest_hash(patch_dir: Path) -> str | None:
    """Returns the sha256 of the files.txt of patch_dir, None without one."""
    try:
        return sha256_hex((patch_dir / FILES_TXT).read_bytes())
    except FileNotFoundError:
        return None


def thcrap_ref(patch_id: str) -> str | None:
    """Returns the <repo>/<patch> of a store id thcrap.<repo>.<patch>, or
    None for one of our patches."""
    if not patch_id.startswith(THCRAP_PREFIX):
        return None
    repo, dot, patch = patch_id[len(THCRAP_PREFIX) :].partition(".")
    return f"{repo}/{patch}" if dot and repo and patch else None


def thcrap_id(ref: str) -> str:
    """Returns the store id of thcrap's patch <repo>/<patch>."""
    return THCRAP_PREFIX + ref.replace("/", ".", 1)


def thcrap_dir(thcrap: Path, ref: str) -> Path:
    """Returns the folder of thcrap's patch <repo>/<patch> in a thcrap tree."""
    return thcrap / "repos" / ref


def language_ref(language: str) -> str:
    """Returns thpatch's patch of a language, whose stack thcrap loads."""
    return f"thpatch/lang_{language}"


def thcrap_stack(
    top: str, read: Callable[[str], bytes], repos: Iterable[str] = ()
) -> list[str]:
    """Returns top, a <repo>/<patch>, after every patch that it depends on,
    each after its own, as thcrap stacks them. read returns the patch.js
    of a <repo>/<patch> and raises FileNotFoundError for one that is not
    there. A dependency without a repo is the patch of the same repo, or
    else of the first other repo, by name, that has it, as resolve of
    opentouhou-patches' import_thpatch picks it. The repos searched are
    repos, and those of top and of every dependency that names one."""
    known = set(repos) | {top.split("/")[0]}
    texts: dict[str, bytes | None] = {}

    def patch_js(ref: str) -> bytes | None:
        if ref not in texts:
            try:
                texts[ref] = read(ref)
            except FileNotFoundError:
                texts[ref] = None
        return texts[ref]

    def resolve(ref: str, dependency: str) -> str:
        if "/" in dependency:
            return dependency
        repo = ref.split("/")[0]
        for other in [repo] + sorted(known - {repo}):
            if patch_js(f"{other}/{dependency}") is not None:
                return f"{other}/{dependency}"
        raise FileNotFoundError(f"no repo has {dependency}, which {ref} needs")

    order: list[str] = []

    def add(ref: str, path: list[str]) -> None:
        if ref in order or ref in path:
            return
        text = patch_js(ref)
        if text is None:
            raise FileNotFoundError(f"{ref} has no patch.js")
        dependencies = json.loads(text).get("dependencies") or []
        known.update(d.split("/")[0] for d in dependencies if "/" in d)
        for dependency in dependencies:
            add(resolve(ref, dependency), path + [ref])
        order.append(ref)

    add(top, [])
    return order


@dataclass
class Pin:
    """A thpatch-mirror.txt: the store's version label and each pinned
    patch's manifest, the sha256 of its files.txt, by store id."""

    version: str
    manifests: dict[str, str]


def find_mirror(case: Path) -> Path | None:
    """Returns where the thpatch-mirror.txt of the cases that case sits
    among belongs, which may be missing: beside the patches/ folder of the
    nearest folder above case that has one. None for a case outside the
    cases."""
    for folder in case.resolve().parents:
        if (folder / "patches").is_dir():
            return folder / MIRROR_FILE
    return None


def read_pin(path: Path) -> Pin:
    """Reads a thpatch-mirror.txt."""
    version = ""
    manifests: dict[str, str] = {}
    for line in path.read_text("utf-8").splitlines():
        fields = line.split("#")[0].split()
        if not fields:
            continue
        if len(fields) != 2:
            raise ValueError(f"{path}: bad line {line!r}")
        if fields[0] == "version":
            version = fields[1]
        else:
            manifests[fields[0]] = fields[1]
    if not version:
        raise ValueError(f"{path}: no version line")
    return Pin(version, manifests)


def format_pin(pin: Pin) -> str:
    """Returns the text of a thpatch-mirror.txt, patches in byte order."""
    lines = [f"version {pin.version}"]
    lines += [
        f"{patch_id} {pin.manifests[patch_id]}" for patch_id in sorted(pin.manifests)
    ]
    return MIRROR_HEADER + "\n".join(lines) + "\n"


def pin_mismatch(
    pin: Pin, dirs: dict[str, Path], patch_ids: Iterable[str]
) -> str | None:
    """Returns why the patches of patch_ids, as dirs finds their folders,
    differ from the versions that pin pins, or None when the pinned ones
    match. Patches that pin does not list are not checked."""
    for patch_id in patch_ids:
        pinned = pin.manifests.get(patch_id)
        if pinned is None:
            continue
        patch_dir = dirs.get(patch_id)
        if patch_dir is None:
            return f"{patch_id} is missing"
        installed = manifest_hash(patch_dir)
        if installed is None:
            return f"{patch_dir} has no {FILES_TXT}"
        if installed != pinned:
            return f"{patch_dir} is another version"
    return None


@dataclass(frozen=True)
class Entry:
    """A line of files.txt."""

    sha256: str
    size: int
    path: str


def parse_files_txt(text: str) -> list[Entry]:
    """Parses files.txt; blank lines and lines starting with '#' are left
    out. A path that leaves its folder fails."""
    entries = []
    for line in text.split("\n"):
        if not line or line.startswith("#"):
            continue
        sha256, _, rest = line.partition(" ")
        size, _, path = rest.partition(" ")
        parts = path.split("/")
        if (
            len(sha256) != 64
            or not size.isdigit()
            or any(p in ("", ".", "..") for p in parts)
        ):
            raise ValueError(f"bad files.txt line {line!r}")
        entries.append(Entry(sha256, int(size), path))
    return entries


class Store:
    """The patch store, served at a URL or kept in a folder, the store/
    of a data dir as the receiver writes it."""

    def __init__(self, location: str) -> None:
        self.url = location if "://" in location else None
        if self.url is not None and not self.url.endswith("/"):
            self.url += "/"
        self.folder = None if self.url is not None else Path(location)

    def _get(self, path: str) -> bytes:
        """Returns the body at path, quoted, of the store."""
        if self.folder is not None:
            return (self.folder / path.split("?")[0]).read_bytes()
        error: Exception | None = None
        for attempt in range(RETRIES):
            request = urllib.request.Request(
                self.url + path, headers={"User-Agent": USER_AGENT}
            )
            try:
                with urllib.request.urlopen(request, timeout=60) as response:
                    return response.read()
            except urllib.error.HTTPError as exc:
                if exc.code == 404:
                    raise FileNotFoundError(f"{self.url}{path}: HTTP 404") from None
                if exc.code < 500 and exc.code != 429:
                    raise RuntimeError(f"{self.url}{path}: HTTP {exc.code}") from None
                error = exc
            except OSError as exc:
                error = exc
            if attempt + 1 < RETRIES:
                time.sleep(2.0**attempt)
        raise RuntimeError(f"{self.url}{path}: {error}")

    def listed(self) -> list[str]:
        """Returns the ids of the patches that the store's patches.ini
        names: othpatch's, without thcrap's."""
        text = self._get("patches.ini").decode("utf-8")
        return [
            line.strip()[1:-1]
            for line in text.splitlines()
            if line.strip().startswith("[") and line.strip().endswith("]")
        ]

    def latest(self, patch_id: str, name: str) -> bytes:
        """Returns the latest patch.ini, files.txt or versions.txt of a
        patch."""
        return self._get(f"{quote(patch_id)}/{name}")

    def manifest(self, patch_id: str, sha256: str) -> bytes:
        """Returns the files.txt of a patch whose sha256 is sha256."""
        data = self._get(f"{quote(patch_id)}/v/{sha256}.txt")
        if sha256_hex(data) != sha256:
            raise RuntimeError(
                f"the store's manifest {sha256} of {patch_id} has another sha256"
            )
        return data

    def body(self, patch_id: str, entry: Entry) -> bytes:
        """Returns the body of a line of a patch's files.txt."""
        if self.folder is not None:
            data = (
                self.folder / "objects" / entry.sha256[:2] / entry.sha256
            ).read_bytes()
        else:
            data = self._get(
                f"{quote(patch_id)}/{quote(entry.path)}?sha256={entry.sha256}"
            )
        if sha256_hex(data) != entry.sha256:
            raise RuntimeError(
                f"{patch_id}/{entry.path} from the store has another sha256"
            )
        return data


def version_rows(text: str) -> list[list[str]]:
    """Returns the lines of a versions.txt as fields: "game n date
    game-sha files-sha +added ~changed -removed source"."""
    return [
        line.split(" ")
        for line in text.splitlines()
        if line and not line.startswith("#")
    ]


def label_date(versions: str, label: str) -> str | None:
    """Returns the date of the publish label in the text of a patch's
    versions.txt, or None when it gave the patch no version."""
    dates = [fields[2] for fields in version_rows(versions) if fields[8] == label]
    return max(dates) if dates else None


def pick_version(patch_id: str, versions: str, label: str, date: str) -> str:
    """Returns a patch's manifest at the publish label, which ran on date,
    from the text of its versions.txt: that of its last version of label
    or, for a patch that label left as it was, of its last version up to
    date."""
    rows = version_rows(versions)
    chosen = [fields for fields in rows if fields[8] == label]
    chosen = chosen or [fields for fields in rows if fields[2] <= date]
    if not chosen:
        raise ValueError(f"{patch_id} has no version as old as {label}")
    return chosen[-1][4]


def install_dir(into: Path, patch_id: str) -> Path:
    """Returns where fetch_pinned installs a patch: into/<id>/ for ours,
    into/thcrap/repos/<repo>/<patch>/ for thcrap's."""
    ref = thcrap_ref(patch_id)
    return into / patch_id if ref is None else thcrap_dir(into / "thcrap", ref)


def fetch_pinned(store: Store, pin: Pin, into: Path, log: Callable[[str], None]) -> int:
    """Installs each patch that pin pins, as install_dir places it, with
    its pinned files.txt and its files, and ours with the store's latest
    patch.ini. Bodies are kept by sha256 in into/.objects, so that a
    second run fetches none of them, and a patch already installed at its
    pinned version is left as it is. Returns the bodies fetched."""
    objects = into / OBJECTS
    fetched = 0
    for patch_id in sorted(pin.manifests):
        target = install_dir(into, patch_id)
        if manifest_hash(target) == pin.manifests[patch_id]:
            continue
        listing = store.manifest(patch_id, pin.manifests[patch_id])
        entries = parse_files_txt(listing.decode("utf-8"))

        def cached(entry: Entry, patch_id: str = patch_id) -> int:
            path = objects / entry.sha256[:2] / entry.sha256
            if path.is_file():
                return 0
            path.parent.mkdir(parents=True, exist_ok=True)
            tmp = path.with_suffix(".tmp")
            tmp.write_bytes(store.body(patch_id, entry))
            tmp.replace(path)
            return 1

        unique = list({entry.sha256: entry for entry in entries}.values())
        with ThreadPoolExecutor(FETCH_THREADS) as pool:
            fetched += sum(pool.map(cached, unique))
        tmp = target.with_name(target.name + ".tmp")
        shutil.rmtree(tmp, ignore_errors=True)
        for entry in entries:
            dest = tmp / entry.path
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(objects / entry.sha256[:2] / entry.sha256, dest)
        tmp.mkdir(parents=True, exist_ok=True)
        if thcrap_ref(patch_id) is None:
            (tmp / "patch.ini").write_bytes(store.latest(patch_id, "patch.ini"))
        (tmp / FILES_TXT).write_bytes(listing)
        shutil.rmtree(target, ignore_errors=True)
        tmp.rename(target)
        log(f"{patch_id}: {len(entries)} files")
    return fetched
