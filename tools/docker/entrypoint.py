#!/usr/bin/env python3
"""Build and package opentouhou inside a build image.

package writes the game packages into build/packages/, each with the
othpatch that src/<game>/othpatch.txt names, downloaded as the release
index gives it. Without that release, or outside a release build
without the index, the packages carry the othpatch in
build/<platform>/othpatch/<target>/, which the othpatch image built
from the same commit before. A release build leaves out the games with a
development version. package-othpatch writes the executable of
othpatch there, as its release names it. On the web, package writes the
page, script and wasm of each game with a page, and no othpatch.

Each image runs this script with its platform and the programs that it
builds: the media image the games, the othpatch image othpatch. The web
platform has only a media image. The games build in
build/<platform>/<target>/, othpatch in build/<platform>/othpatch/<target>/.
The repository is mounted at /app.

The environment variable RELEASES_URL, when set, gives the build option
releases_url, and the default in meson.options applies otherwise.
shared/othpatch_release.py names the release index that packaging
reads.
OPENTOUHOU_WERROR=1 makes every compiler warning an error, as in CI.
"""

import argparse
import os
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

from shared.build import check_test_times, compile_programs, run_tests
from shared.othpatch_release import pinned_othpatch
from shared.package_docs import package_documents
from shared.package_files import copy_package_files, package_files
from shared.versioning import (
    games,
    generate_package_name,
    generate_version,
    othpatch_asset_name,
    packaged_games,
    product_name,
    unpackaged_reason,
)

REPO_DIR = Path("/app")
PACKAGING_DIR = REPO_DIR / "tools/packaging"
PACKAGES_DIR = REPO_DIR / "build/packages"
CROSS_FILES = {
    "win": REPO_DIR / "tools/docker/win/meson_cross_x86_64.txt",
    "web": REPO_DIR / "tools/docker/web/meson_cross.txt",
}
EXE_SUFFIXES = {"linux": "", "win": ".exe"}
CAPTURE_CROSS_FILE = REPO_DIR / "tools/docker/win/meson_cross_i686.txt"
COMMAND_PROGRAMS = {
    "package": "games",
    "package-othpatch": "othpatch",
    "replay": "games",
}


def build_dir(platform: str, programs: str, target: str) -> Path:
    if target == "coverage":
        return REPO_DIR / "build" / platform / "coverage"
    if programs == "othpatch":
        return REPO_DIR / "build" / platform / "othpatch" / target
    return REPO_DIR / "build" / platform / target


def run_build(
    platform: str, programs: str, target: str, only: list[str] | None = None
) -> None:
    coverage = target == "coverage"
    compile_programs(
        build_dir(platform, programs, target),
        programs,
        "release" if coverage else target,
        CROSS_FILES.get(platform),
        repo_dir=REPO_DIR,
        options={"b_coverage": True} if coverage else None,
        only=only,
    )


def run_capture_build(game: str) -> None:
    source_dir = REPO_DIR / "replay/retail"
    build_dir = REPO_DIR / "build/retail" / game
    if not (build_dir / "build.ninja").exists():
        # The image sets PKG_CONFIG_PATH for the x86_64 "win" target. It
        # takes priority over the cross file's pkg_config_libdir, which
        # would otherwise make pkg-config resolve the i686 dependencies to
        # the wrong architecture. Clearing it here leaves pkg_config_libdir
        # as the only search path.
        env = dict(os.environ)
        env.pop("PKG_CONFIG_PATH", None)
        subprocess.check_call(
            [
                "meson",
                "setup",
                f"--cross-file={CAPTURE_CROSS_FILE}",
                f"-Dgame={game}",
                str(build_dir),
                str(source_dir),
            ],
            env=env,
        )
    subprocess.check_call(["meson", "compile", "-C", str(build_dir)])


def run_test(
    platform: str,
    programs: str,
    target: str,
    skipped: list[str],
    cached: bool,
    keys: list[str],
    check_times: bool,
) -> None:
    run_build(platform, programs, target)
    root = build_dir(platform, programs, target)
    run_tests(root, skipped, cached=cached, keys=keys)
    if check_times:
        check_test_times(root)


def write_zip(
    output: Path,
    files: list[tuple[Path, str]],
    documents: dict[str, bytes] | None = None,
) -> None:
    """Write files into a zip, keeping the executable bit of each."""
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as handle:
        for source, name in files:
            info = zipfile.ZipInfo.from_file(source, name)
            info.compress_type = zipfile.ZIP_DEFLATED
            handle.writestr(info, source.read_bytes())
        for name, data in (documents or {}).items():
            handle.writestr(name, data)


def package_linux(
    game: str, exe: Path, othpatch: Path, output: Path, version: str
) -> None:
    documents = package_documents(game, REPO_DIR)
    extra_files = package_files(game, REPO_DIR)
    with tempfile.TemporaryDirectory() as tmp:
        app_dir = Path(tmp) / f"{game}.AppDir"
        (app_dir / "usr/bin").mkdir(parents=True)
        doc_dir = app_dir / "usr/share/doc" / game
        doc_dir.mkdir(parents=True)

        shutil.copy2(exe, app_dir / "usr/bin" / product_name(game))
        for name, data in documents.items():
            (doc_dir / name).write_bytes(data)
        copy_package_files(extra_files, doc_dir)
        desktop = (PACKAGING_DIR / game / "game.desktop").read_text()
        (app_dir / f"{game}.desktop").write_text(
            desktop.rstrip("\n") + f"\nX-AppImage-Version={version}\n"
        )
        shutil.copy2(PACKAGING_DIR / game / "icon.png", app_dir / f"{game}.png")
        (app_dir / "AppRun").symlink_to(f"usr/bin/{product_name(game)}")

        subprocess.check_call(
            [
                "appimagetool",
                "--no-appstream",
                "--runtime-file",
                os.environ["APPIMAGE_RUNTIME"],
                str(app_dir),
                str(Path(tmp) / "app.AppImage"),
            ],
            env={**os.environ, "ARCH": "x86_64"},
        )
        write_zip(
            output,
            [
                (Path(tmp) / "app.AppImage", f"{product_name(game)}.AppImage"),
                (othpatch, "othpatch"),
                *extra_files,
            ],
            documents,
        )


def package_win(game: str, exe: Path, othpatch: Path, output: Path) -> None:
    documents = package_documents(game, REPO_DIR)
    extra_files = package_files(game, REPO_DIR)
    files = [
        (exe, f"{product_name(game)}.exe"),
        (othpatch, "othpatch.exe"),
        *extra_files,
    ]
    write_zip(output, files, documents)


def package_web(game: str, target: str, output: Path) -> None:
    stem = build_dir("web", "games", target) / product_name(game)
    files = [
        (stem.with_suffix(suffix), f"{product_name(game)}{suffix}")
        for suffix in (".html", ".js", ".wasm", ".png")
    ]
    write_zip(output, files, package_documents(game, REPO_DIR))


def built_othpatch(platform: str, target: str) -> Path:
    path = build_dir(platform, "othpatch", target) / f"othpatch{EXE_SUFFIXES[platform]}"
    if not path.exists():
        raise SystemExit(
            f"{path.relative_to(REPO_DIR)} does not exist. Build othpatch"
            f" first: just build-{platform} {target}"
        )
    return path


def run_package(platform: str, target: str) -> None:
    PACKAGES_DIR.mkdir(parents=True, exist_ok=True)
    packaged = packaged_games(REPO_DIR)
    for game in sorted(set(games(REPO_DIR)) - set(packaged)):
        print(f"Left out {game}: {unpackaged_reason(game, REPO_DIR)}.")
    for game in packaged:
        version = generate_version(game, REPO_DIR)
        output = PACKAGES_DIR / f"{generate_package_name(game, version, platform)}.zip"
        if platform == "web":
            page = build_dir(platform, "games", target) / f"{product_name(game)}.html"
            if not page.exists():
                print(f"Left out {game}: it has no web page.")
                continue
            package_web(game, target, output)
        else:
            othpatch = pinned_othpatch(
                game, platform, lambda: built_othpatch(platform, target), REPO_DIR
            )
            name = f"{product_name(game)}{EXE_SUFFIXES[platform]}"
            exe = build_dir(platform, "games", target) / name
            if platform == "linux":
                package_linux(game, exe, othpatch, output, version)
            else:
                package_win(game, exe, othpatch, output)
        print(f"Created {output.relative_to(REPO_DIR)}")


def run_package_othpatch(platform: str, target: str) -> None:
    PACKAGES_DIR.mkdir(parents=True, exist_ok=True)
    name = f"othpatch{EXE_SUFFIXES[platform]}"
    exe = build_dir(platform, "othpatch", target) / name
    version = generate_version("othpatch")
    output = PACKAGES_DIR / othpatch_asset_name(version, platform)
    shutil.copy2(exe, output)
    print(f"Created {output.relative_to(REPO_DIR)}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--platform", choices=["linux", "win", "web"], required=True)
    parser.add_argument("--programs", choices=["games", "othpatch"], required=True)
    subparsers = parser.add_subparsers(dest="command", required=True)
    for name in ["build", "test", "check-times", "package", "package-othpatch"]:
        subparser = subparsers.add_parser(name)
        # A coverage build is a release build that records the lines it
        # runs, in build/<platform>/coverage/.
        targets = ["debug", "release"] + (["coverage"] if name == "build" else [])
        subparser.add_argument("--target", choices=targets, default="debug")
    subparsers.choices["build"].add_argument(
        "--only",
        action="append",
        default=[],
        help="compile only this Meson target, such as oth05",
    )
    subparsers.choices["test"].add_argument(
        "--no-suite",
        action="append",
        default=[],
        dest="skipped",
        help="leave out the tests of a Meson suite",
    )
    subparsers.choices["test"].add_argument(
        "--cached",
        action="store_true",
        help="run only the tests whose inputs changed since they last passed",
    )
    subparsers.choices["test"].add_argument(
        "--key",
        action="append",
        default=[],
        dest="keys",
        help="with --cached, a text that changes every outcome, such as the image",
    )
    subparsers.choices["test"].add_argument(
        "--no-check-times",
        action="store_false",
        dest="check_times",
        help="leave the durations to a later check-times",
    )
    capture_parser = subparsers.add_parser("replay")
    capture_parser.add_argument("game")
    args = parser.parse_args()
    needed = COMMAND_PROGRAMS.get(args.command, args.programs)
    if needed != args.programs:
        parser.error(f"{args.command} runs in the image of {needed}")
    if args.platform == "web" and args.command not in ("build", "package"):
        parser.error("the web image only builds and packages the games")

    if args.command == "build":
        run_build(args.platform, args.programs, args.target, args.only)
    elif args.command == "test":
        run_test(
            args.platform,
            args.programs,
            args.target,
            args.skipped,
            args.cached,
            args.keys,
            args.check_times,
        )
    elif args.command == "check-times":
        check_test_times(build_dir(args.platform, args.programs, args.target))
    elif args.command == "replay":
        run_capture_build(args.game)
    elif args.command == "package-othpatch":
        run_package_othpatch(args.platform, args.target)
    else:
        run_package(args.platform, args.target)


if __name__ == "__main__":
    main()
