import os
import re
import subprocess
from pathlib import Path

REPO_DIR = Path(__file__).resolve().parents[2]
VERSION = re.compile(r"\d+\.\d+\.\d+")
# Marks a development version, such as 0.1.0-dev: the version of a
# program in development, which is never released.
DEV_SUFFIX = "-dev"
PROGRAM_VERSION = re.compile(VERSION.pattern + f"(?:{DEV_SUFFIX})?")
# Names the environment variable that makes a build a release build.
RELEASE_ENV = "OPENTOUHOU_RELEASE"


def version_path(program: str, repo_dir: Path = REPO_DIR) -> Path:
    """Return the path of a program's version file, src/<program>/version.txt."""
    return repo_dir / "src" / program / "version.txt"


def othpatch_pin_path(game: str, repo_dir: Path = REPO_DIR) -> Path:
    """Return the path of the file that names the othpatch version of a
    game's packages, src/<game>/othpatch.txt."""
    return repo_dir / "src" / game / "othpatch.txt"


def read_version(path: Path) -> str:
    """Return the version in a one-line file, such as 1.2.0.

    Raises ValueError when the line is not three numbers separated by
    dots.
    """
    text = path.read_text().strip()
    if not VERSION.fullmatch(text):
        raise ValueError(f"{path} holds {text!r} instead of a version X.Y.Z")
    return text


def is_dev(version: str) -> bool:
    """Return whether a version is a development version, such as
    0.1.0-dev."""
    return version.endswith(DEV_SUFFIX)


def program_version(program: str, repo_dir: Path = REPO_DIR) -> str:
    """Return the version in src/<program>/version.txt: a version X.Y.Z,
    or a development version X.Y.Z-dev.

    Raises ValueError when the file holds anything else.
    """
    path = version_path(program, repo_dir)
    text = path.read_text().strip()
    if not PROGRAM_VERSION.fullmatch(text):
        raise ValueError(
            f"{path} holds {text!r} instead of a version X.Y.Z or X.Y.Z{DEV_SUFFIX}"
        )
    return text


def programs(repo_dir: Path = REPO_DIR) -> list[str]:
    """Return the programs that have a version file, in name order."""
    return sorted(path.parent.name for path in (repo_dir / "src").glob("*/version.txt"))


def games(repo_dir: Path = REPO_DIR) -> list[str]:
    """Return the games: the programs other than othpatch, in name order."""
    return [program for program in programs(repo_dir) if program != "othpatch"]


def is_release_build() -> bool:
    """Return whether the environment variable OPENTOUHOU_RELEASE makes
    this build a release build."""
    return os.environ.get(RELEASE_ENV) == "1"


def generate_version(program: str, repo_dir: Path = REPO_DIR) -> str:
    """Return the version that a build of a program reports.

    A release build, with the environment variable OPENTOUHOU_RELEASE set
    to 1, reports the version of src/<program>/version.txt, such as 1.2.0.
    Every other build adds -dev and the short commit, as in
    1.2.0-dev+abcdef0, or -dev alone when git cannot name the commit. A
    development version, such as 0.1.0-dev, gets the commit alone, as in
    0.1.0-dev+abcdef0.

    Raises ValueError for a development version in a release build: it
    has no release.
    """
    version = program_version(program, repo_dir)
    if is_release_build():
        if is_dev(version):
            raise ValueError(
                f"{program} {version} is a development version, so it has no"
                " release build. Set its release version with tools/bump first."
            )
        return version
    return dev_version(version, repo_dir)


def build_version(program: str, repo_dir: Path = REPO_DIR) -> str:
    """Return the version that a program's executable reports.

    It is generate_version's, except that a release build gives a
    program with a development version that version alone, such as
    0.1.0-dev. Such a program compiles with the release builds of the
    others, and packaged_games leaves it out.
    """
    version = program_version(program, repo_dir)
    if is_release_build() and is_dev(version):
        return version
    return generate_version(program, repo_dir)


def has_package_resources(game: str, repo_dir: Path = REPO_DIR) -> bool:
    """Return whether tools/packaging/<game> holds the game's readme and
    icon, the last of the package resources a port gets."""
    resources = repo_dir / "tools/packaging" / game
    readme = resources / f"o{game}_readme.txt"
    icon = resources / "icon.png"
    return readme.is_file() and icon.is_file()


def unpackaged_reason(game: str, repo_dir: Path = REPO_DIR) -> str:
    """Return why packaged_games leaves a game out."""
    if not has_package_resources(game, repo_dir):
        return "it has no package resources yet"
    return "a release build has no development versions"


def packaged_games(repo_dir: Path = REPO_DIR) -> list[str]:
    """Return the games that a build packages: every game with package
    resources, but in a release build only those without a development
    version."""
    with_resources = [
        game for game in games(repo_dir) if has_package_resources(game, repo_dir)
    ]
    if not is_release_build():
        return with_resources
    return [
        game for game in with_resources if not is_dev(program_version(game, repo_dir))
    ]


def dev_version(version: str, repo_dir: Path = REPO_DIR) -> str:
    """Return the version of a build that is not a release build: version
    with -dev, when it has none, and the short commit."""
    if not is_dev(version):
        version += DEV_SUFFIX
    try:
        result = subprocess.run(
            ["git", "rev-parse", "--short=7", "HEAD"],
            cwd=repo_dir,
            capture_output=True,
            text=True,
        )
    except OSError:
        return version
    commit = result.stdout.strip()
    if result.returncode != 0 or not commit:
        return version
    return f"{version}+{commit}"


def product_name(program: str) -> str:
    """Return the name that a program is published under: othpatch, or
    for a game the game id with an o before it, such as oth06.

    The program's executable and its files carry this name. A game's
    executable sits in the original game's folder by default, so its name
    must differ from the original's, such as th06.exe.
    """
    return program if program == "othpatch" else f"o{program}"


def file_version(version: str) -> str:
    """Return a version as a file name can hold it.

    A + in a URL can stand for a space, so a development version such as
    1.2.0-dev+abcdef0 becomes 1.2.0-dev-abcdef0.
    """
    return version.replace("+", "-")


PLATFORM_NAMES = {"linux": "Linux", "win": "Windows", "mac": "macOS", "web": "Web"}


def generate_package_name(game: str, version: str, platform: str) -> str:
    """Return the name of a game's package without .zip, such as
    oth06-1.2.0-Linux."""
    return f"{product_name(game)}-{file_version(version)}-{PLATFORM_NAMES[platform]}"


def othpatch_asset_name(version: str, platform: str) -> str:
    """Return the name of othpatch's executable in its release, such as
    othpatch-1.2.0-Windows.exe."""
    suffix = ".exe" if platform == "win" else ""
    return f"othpatch-{file_version(version)}-{PLATFORM_NAMES[platform]}{suffix}"


# The longest subject of a commit, as tools/lint/check_commit_msg checks.
MAX_SUBJECT = 50
RELEASE_PREFIX = "release: "


def series_order(names: list[str]) -> list[str]:
    """Return programs in the order of the series: the games by number,
    then othpatch."""
    return sorted(names, key=lambda name: (name == "othpatch", name))


def game_number(name: str) -> int | None:
    """Return the number of a game in the series, such as 6 for th06, or
    None for othpatch."""
    return int(name[2:]) if name.startswith("th") else None


def release_subject(names: list[str]) -> str:
    """Return the subject of the commit that releases programs, such as
    "release: th01-th04, th06, th07, othpatch".

    Three or more games of consecutive numbers collapse to a range. A
    subject over MAX_SUBJECT characters becomes "release: multiple
    programs".
    """
    runs: list[list[str]] = []
    for name in series_order(names):
        number = game_number(name)
        if runs and number is not None and game_number(runs[-1][-1]) == number - 1:
            runs[-1].append(name)
        else:
            runs.append([name])
    parts: list[str] = []
    for run in runs:
        parts += [f"{run[0]}-{run[-1]}"] if len(run) >= 3 else run
    subject = RELEASE_PREFIX + ", ".join(parts)
    if len(subject) > MAX_SUBJECT:
        return RELEASE_PREFIX + "multiple programs"
    return subject


def release_message(versions: dict[str, str]) -> str:
    """Return the message of the commit that releases programs at the
    given versions: the subject, then one "program version" line each, in
    the order of the series."""
    names = series_order(list(versions))
    lines = [f"{name} {versions[name]}" for name in names]
    return release_subject(names) + "\n\n" + "\n".join(lines) + "\n"
