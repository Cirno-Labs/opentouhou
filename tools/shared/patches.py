"""Folders of patches, and the pinned copy of the patch server, as the
harness and compare_retail read them.

A patches folder holds the patches of each game as <root>/<game>/<id>.zip,
as othpatch installs them (docs/othpatch), or as a folder
<root>/<game>/<id>/ with a patch.ini, such as a patch being written; a
zip wins over a folder of the same id. Several folders are joined with
os.pathsep, as in PATH, and each patch id comes whole from the first
folder that has it: files are never merged across folders, which is the
mod stack's job.

The patch server (https://patches.opentouhou.org/) lists copies of the
patches as folders: newest/, which othpatch installs, and the pinned
copy that the replay cases are captured against, named <YYYYMMDD>-<6
hex>, such as 20260711-a3f9c1/. opentouhou-cases names the pinned copy
in its patches-pin.txt. Each copy holds a folder per game, such as th06/,
with every patch for that game as <id>.zip: patch.ini at its root, with
the top files and the game's folder. It also holds thcrap/, the thcrap
patches that the copy was built from, laid out as a thcrap server:
<repo>/<patch>/ with a patch.js. A thcrap tree, such as the one
fetch_pinned writes, holds them as <thcrap>/repos/<repo>/<patch>/.
"""

import configparser
import json
import os
import re
import shutil
import time
import urllib.error
import urllib.request
import zipfile
from collections.abc import Callable, Iterable
from html import unescape
from io import BytesIO
from pathlib import Path
from urllib.parse import quote, unquote

SERVER_URL = "https://patches.opentouhou.org/"
PIN_FILE = "patches-pin.txt"
PIN_NAME = re.compile(r"[0-9]{8}-[0-9a-f]{6}")
THCRAP = "thcrap/"
STAMP_FILE = "stamp.txt"
ZIP_SUFFIX = ".zip"
STAMP_SUFFIX = ".stamp"
PART_SUFFIX = ".part"
GAME_NAME = re.compile(r"th[0-9]+")
USER_AGENT = "opentouhou-harness"
RETRIES = 4
LINK = re.compile(r'<a href="([^"]*)">[^<]*</a>([^\n]*)')


def patch_roots(text: str) -> list[Path]:
    """Returns the patches folders of text, joined with os.pathsep."""
    return [Path(root) for root in text.split(os.pathsep) if root]


def patch_dirs(roots: list[Path], game: str) -> dict[str, Path]:
    """Returns the zip or the folder of each patch of game, by id, in the
    first of roots that has one."""
    dirs: dict[str, Path] = {}
    for root in roots:
        found = {
            path.parent.name: path.parent for path in root.glob(f"{game}/*/patch.ini")
        }
        found |= {path.stem: path for path in root.glob(f"{game}/*{ZIP_SUFFIX}")}
        for patch_id, path in found.items():
            dirs.setdefault(patch_id, path)
    return dirs


def read_patch_file(patch: Path, name: str) -> bytes | None:
    """Returns the file name at the root of patch, a zip or a folder, or
    None when it has none."""
    if patch.suffix != ZIP_SUFFIX:
        path = patch / name
        return path.read_bytes() if path.is_file() else None
    with zipfile.ZipFile(patch) as archive:
        try:
            return archive.read(name)
        except KeyError:
            return None


def read_patch_ini(text: str) -> configparser.SectionProxy:
    """Parses the text of a patch.ini."""
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    ini.read_string("[patch]\n" + text)
    return ini["patch"]


def patch_ini(patch: Path) -> configparser.SectionProxy:
    """Returns the keys of the patch.ini of patch, a zip or a folder."""
    data = read_patch_file(patch, "patch.ini")
    if data is None:
        raise FileNotFoundError(f"{patch} has no patch.ini")
    return read_patch_ini(data.decode("utf-8"))


def patch_needs(patch: Path) -> list[str]:
    """Returns the ids that the needs key of the patch.ini of patch lists,
    separated by spaces."""
    return patch_ini(patch).get("needs", "").split()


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


def parse_listing(html: str) -> dict[str, str]:
    """Returns the entries of a folder listing that nginx's autoindex
    writes, by name, a folder's with a '/' after it: the date and size
    after each link, with runs of blanks as one space."""
    entries = {}
    for href, rest in LINK.findall(html):
        name = unquote(unescape(href))
        if name not in ("../", "") and "/" not in name.rstrip("/"):
            entries[name] = " ".join(rest.split())
    return entries


class Server:
    """The patch server, at a URL or as the folder that it serves."""

    def __init__(self, location: str) -> None:
        self.url = location if "://" in location else None
        if self.url is not None and not self.url.endswith("/"):
            self.url += "/"
        self.folder = None if self.url is not None else Path(location)

    def get(self, path: str) -> bytes:
        """Returns the file at path, a '/' between folders, raising
        FileNotFoundError for one that is not there."""
        if self.folder is not None:
            return (self.folder / path).read_bytes()
        url = self.url + quote(path)
        error: Exception | None = None
        for attempt in range(RETRIES):
            request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            try:
                with urllib.request.urlopen(request, timeout=60) as response:
                    return response.read()
            except urllib.error.HTTPError as exc:
                if exc.code == 404:
                    raise FileNotFoundError(f"{url}: HTTP 404") from None
                if exc.code < 500 and exc.code != 429:
                    raise RuntimeError(f"{url}: HTTP {exc.code}") from None
                error = exc
            except OSError as exc:
                error = exc
            if attempt + 1 < RETRIES:
                time.sleep(2.0**attempt)
        raise RuntimeError(f"{url}: {error}")

    def listing(self, path: str) -> dict[str, str]:
        """Returns the entries of the folder at path, which ends with '/',
        as parse_listing does. A folder on the disk gives each file's size
        as its stamp, as it has no listing."""
        if self.url is not None:
            return parse_listing(self.get(path).decode("utf-8"))
        entries = {}
        for entry in (self.folder / path).iterdir():
            if entry.is_dir():
                entries[entry.name + "/"] = "-"
            else:
                entries[entry.name] = str(entry.stat().st_size)
        return entries


def check_pin(pin: str) -> str:
    """Returns pin, the name of a pinned copy, raising ValueError for one
    that is not <YYYYMMDD>-<6 hex>."""
    if not PIN_NAME.fullmatch(pin):
        raise ValueError(f"{pin!r} is not a pinned copy, such as 20260711-a3f9c1")
    return pin


def read_pin(cases: Path) -> str:
    """Returns the pinned copy that the patches-pin.txt of the cases
    folder cases names."""
    path = cases / PIN_FILE
    try:
        return check_pin(path.read_text("utf-8").strip())
    except FileNotFoundError:
        raise FileNotFoundError(f"{path} is missing") from None


def read_stamp(folder: Path) -> str | None:
    """Returns the stamp that fetch_pinned kept in folder, or None."""
    try:
        return (folder / STAMP_FILE).read_text("utf-8")
    except FileNotFoundError:
        return None


def replace_folder(target: Path, staged: Path, stamp: str) -> None:
    """Writes stamp into staged, then puts staged in the place of target."""
    (staged / STAMP_FILE).write_text(stamp, "utf-8")
    shutil.rmtree(target, ignore_errors=True)
    staged.rename(target)


def read_zip_stamp(game_dir: Path, name: str) -> str | None:
    """Returns the stamp that fetch_pinned kept beside game_dir/name.zip,
    or None."""
    if not (game_dir / f"{name}{ZIP_SUFFIX}").is_file():
        return None
    try:
        return (game_dir / f"{name}{STAMP_SUFFIX}").read_text("utf-8")
    except FileNotFoundError:
        return None


def install_zip(server: Server, path: str, stamp: str, game_dir: Path) -> None:
    """Downloads the zip at path, which has a patch.ini at its root, into
    game_dir under its own name, through a part file, with its stamp
    beside it."""
    name = path.rsplit("/", 1)[-1]
    data = server.get(path)
    with zipfile.ZipFile(BytesIO(data)) as archive:
        if "patch.ini" not in archive.namelist():
            raise ValueError(f"{path} has no patch.ini at its root")
    game_dir.mkdir(parents=True, exist_ok=True)
    target = game_dir / name
    part = target.with_name(name + PART_SUFFIX)
    part.write_bytes(data)
    part.replace(target)
    target.with_suffix(STAMP_SUFFIX).write_text(stamp, "utf-8")


def copy_tree(server: Server, path: str, into: Path) -> int:
    """Copies the files under the server's folder path into into; returns
    how many."""
    into.mkdir(parents=True)
    copied = 0
    for name in server.listing(path):
        if name.endswith("/"):
            copied += copy_tree(server, path + name, into / name.rstrip("/"))
        else:
            (into / name).write_bytes(server.get(path + name))
            copied += 1
    return copied


def install_thcrap(server: Server, pin: str, ref: str, thcrap: Path) -> int:
    """Installs the thcrap patch ref, a <repo>/<patch>, of the pinned copy
    pin into the thcrap tree thcrap, unless the stamp of its files.js is
    the one kept; returns the files copied."""
    path = f"{pin}/{THCRAP}{ref}/"
    try:
        listing = server.listing(path)
    except FileNotFoundError:
        raise FileNotFoundError(f"the pinned thcrap patches have no {ref}") from None
    stamp = listing.get("files.js", "")
    target = thcrap_dir(thcrap, ref)
    if stamp and read_stamp(target) == stamp:
        return 0
    staging = target.with_name(target.name + ".new")
    shutil.rmtree(staging, ignore_errors=True)
    copied = copy_tree(server, path, staging)
    replace_folder(target, staging, stamp)
    return copied


def fetch_pinned(
    server: Server,
    pin: str,
    into: Path,
    languages: Iterable[str],
    log: Callable[[str], None],
) -> int:
    """Installs the patches of languages from the pinned copy pin, every
    one when languages is empty, with the patches that they need, into
    the patches folder into, for every game that has them. The thcrap
    patches that the original loads for each of their languages go into
    the thcrap tree into/thcrap. A zip whose stamp, the date and size that
    the listing gives for it, is the one kept beside it is left as it is.
    Returns the files fetched."""
    try:
        listing = server.listing(f"{pin}/")
    except FileNotFoundError:
        raise FileNotFoundError(
            f"the server has no {pin}/: the pin moved, and the cases need"
            " recapturing against the new one"
        ) from None
    wanted = list(languages)
    games = sorted(
        name.rstrip("/")
        for name in listing
        if name.endswith("/") and GAME_NAME.fullmatch(name.rstrip("/"))
    )
    fetched = 0
    found: set[str] = set()
    language_refs: list[str] = []
    for game in games:
        zips = {
            name.removesuffix(ZIP_SUFFIX): stamp
            for name, stamp in server.listing(f"{pin}/{game}/").items()
            if name.endswith(ZIP_SUFFIX)
        }
        pending = [name for name in wanted if name in zips]
        if not wanted:
            pending = sorted(zips)
        found |= set(pending)
        game_dir = into / game
        done: set[str] = set()
        while pending:
            name = pending.pop(0)
            if name in done:
                continue
            done.add(name)
            if name not in zips:
                raise FileNotFoundError(f"the pinned patches have no {name} for {game}")
            if read_zip_stamp(game_dir, name) != zips[name]:
                install_zip(
                    server, f"{pin}/{game}/{name}{ZIP_SUFFIX}", zips[name], game_dir
                )
                log(f"{game}/{name}: downloaded")
                fetched += 1
            patch = game_dir / f"{name}{ZIP_SUFFIX}"
            pending += patch_needs(patch)
            language = patch_ini(patch).get("language")
            if language and language_ref(language) not in language_refs:
                language_refs.append(language_ref(language))
    missing = [name for name in wanted if name not in found]
    if missing:
        raise FileNotFoundError(f"the pinned patches have no {' '.join(missing)}")
    if not language_refs:
        return fetched
    thcrap = into / "thcrap"
    repos = [name.rstrip("/") for name in server.listing(f"{pin}/{THCRAP}")]
    installed: set[str] = set()

    def patch_js(ref: str) -> bytes:
        nonlocal fetched
        if ref not in installed:
            copied = install_thcrap(server, pin, ref, thcrap)
            if copied:
                log(f"thcrap {ref}: {copied} files")
            fetched += copied
            installed.add(ref)
        return (thcrap_dir(thcrap, ref) / "patch.js").read_bytes()

    for ref in language_refs:
        thcrap_stack(ref, patch_js, repos)
    return fetched
