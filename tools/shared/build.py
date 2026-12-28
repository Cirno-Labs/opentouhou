"""Configure, compile and test the Meson build directories of the programs.

tools/docker/entrypoint.py and tools/mac/build build through these
functions. A build directory builds one set of programs: games, the
games and their native backends, or othpatch.
"""

import json
import os
import subprocess
import sys
from pathlib import Path

from shared.othpatch_release import build_releases_url
from shared.versioning import REPO_DIR

# Names the Meson suites of the tests that every build has, whatever
# programs it builds.
SHARED_SUITES = ["core", "tools"]


def option_values(
    programs: str, repo_dir: Path = REPO_DIR
) -> dict[str, str | bool | list[str]]:
    """Return the Meson options of a build of programs.

    The environment gives releases_url, as build_releases_url describes,
    and OPENTOUHOU_WERROR=1 makes compiler warnings errors. On macOS this
    goes through c_args instead of werror, because Meson's werror also
    makes linker warnings fatal there, and Apple's linker warns about the
    alignment of FFmpeg's data.
    """
    werror = bool(os.environ.get("OPENTOUHOU_WERROR"))
    values: dict[str, str | bool | list[str]] = {
        "programs": programs,
        "releases_url": build_releases_url(repo_dir),
    }
    if sys.platform == "darwin":
        values["werror"] = False
        values["c_args"] = ["-Werror"] if werror else []
    else:
        values["werror"] = werror
    return values


def format_option(name: str, value: str | bool | list[str]) -> str:
    if isinstance(value, bool):
        value = "true" if value else "false"
    elif isinstance(value, list):
        value = ",".join(value)
    return f"-D{name}={value}"


def changed_options(root: Path, values: dict[str, str | bool | list[str]]) -> list[str]:
    """Return the options of values that the build directory root has with
    another value."""
    path = root / "meson-info/intro-buildoptions.json"
    configured = {
        option["name"]: option["value"] for option in json.loads(path.read_text())
    }
    return [
        format_option(name, value)
        for name, value in values.items()
        if configured.get(name) != value
    ]


def compile_programs(
    root: Path,
    programs: str,
    target: str,
    cross_file: Path | None = None,
    env: dict[str, str] | None = None,
    repo_dir: Path = REPO_DIR,
    options: dict[str, str | bool | list[str]] | None = None,
    only: list[str] | None = None,
) -> None:
    """Configure the build directory root for programs and a target, debug
    or release, then compile it. options adds Meson options to those of
    option_values. only names the Meson targets to compile, all of them
    when it is empty.

    A new directory is set up. An existing one is reconfigured when its
    options differ: one that builds other programs, such as the whole
    tree, which needs libraries that the build may lack, or one with
    another releases_url. Otherwise, when only names targets, its build
    files are regenerated first, so that targets added since its last
    configure are known.
    """
    values = option_values(programs, repo_dir) | (options or {})
    if not (root / "build.ninja").exists():
        command = ["meson", "setup", f"--buildtype={target}"]
        if cross_file is not None:
            command.append(f"--cross-file={cross_file}")
        command += [format_option(name, value) for name, value in values.items()]
        command += [str(root), str(repo_dir)]
        subprocess.check_call(command, env=env)
    else:
        changed = changed_options(root, values)
        if changed:
            subprocess.check_call(["meson", "configure", str(root), *changed], env=env)
        elif only:
            # meson compile looks named targets up in the introspection
            # data of the last configure, so a target added since then is
            # not found: regenerate the build files first.
            subprocess.check_call(["ninja", "-C", str(root), "build.ninja"], env=env)
    subprocess.check_call(["meson", "compile", "-C", str(root), *(only or [])], env=env)


def run_tests(
    root: Path,
    skipped: list[str],
    env: dict[str, str] | None = None,
    cached: bool = False,
    keys: list[str] | None = None,
) -> None:
    """Run the tests of the build directory root with tools/run_tests,
    except those of the Meson suites in skipped. cached runs only those
    whose inputs and keys, texts such as the image, changed since they
    last passed."""
    subprocess.check_call(
        [
            sys.executable,
            str(REPO_DIR / "tools/run_tests"),
            str(root),
            *(f"--no-suite={suite}" for suite in skipped),
            *(["--cached"] if cached else []),
            *(f"--key={key}" for key in keys or []),
        ],
        env=env,
    )


def check_test_times(root: Path) -> None:
    """Fail when a test case of the last run in the build directory root
    took more than half a second of CPU time, also when tools/slow_tests
    runs it again."""
    subprocess.check_call(
        [sys.executable, str(REPO_DIR / "tools/slow_tests"), str(root)]
    )
