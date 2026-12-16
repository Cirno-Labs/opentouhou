#!/usr/bin/env python3
"""Run GPU or CPU lockstep replays on a remote desktop via SSH.

Reads connection and path settings from a git-excluded INI config file
(default: .replay-remote.ini), syncs the current working tree to the
remote WSL build directory, builds the retail + native release binaries,
and runs `tools/screen_grid/screen_grid lockstep` on the remote host.

Modes:
  win      Native Windows Session 0 (DXVK enumerateByDisplays=False + GL)
  wsl-gpu  WoW64 Wine + Linux native on GALLIUM_DRIVER=d3d12
  wsl-cpu  WoW64 Wine + Linux native on GALLIUM_DRIVER=llvmpipe
"""

import argparse
import base64
import configparser
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPO_DIR = Path(__file__).resolve().parents[2]
SSH_NOISE = ("post-quantum", "store now", "pq.html")


def filter_ssh_noise(text: str) -> str:
    return "\n".join(
        line
        for line in text.splitlines()
        if not any(token in line for token in SSH_NOISE)
    )


def run_win(ssh_host: str, cmd: str, check: bool = True) -> subprocess.CompletedProcess:
    proc = subprocess.run(
        ["ssh", "-o", "BatchMode=yes", ssh_host, cmd],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    out = filter_ssh_noise(proc.stdout)
    if out:
        print(out, flush=True)
    if check and proc.returncode != 0:
        raise SystemExit(proc.returncode)
    return proc


def run_wsl(
    ssh_host: str, distro: str, bash_cmd: str, check: bool = True
) -> subprocess.CompletedProcess:
    encoded = base64.b64encode(bash_cmd.encode("utf-8")).decode("ascii")
    win_cmd = f'wsl -d {distro} -- bash -lc "echo {encoded} | base64 -d | bash -l"'
    return run_win(ssh_host, win_cmd, check=check)


def sync_source(
    ssh_host: str,
    distro: str,
    wsl_src: str,
    win_work: str,
    wsl_win_work: str,
    wsl_git_mirror: str,
) -> None:
    print(f"Syncing working tree to {ssh_host}:{wsl_src} ...", flush=True)
    run_win(ssh_host, f'if not exist "{win_work}" mkdir "{win_work}"')
    with tempfile.NamedTemporaryFile(suffix=".tar.gz", delete=False) as tmp:
        tar_path = Path(tmp.name)
    try:
        subprocess.run(
            [
                "tar",
                "-czf",
                str(tar_path),
                "--exclude=./.git",
                "--exclude=./.claude",
                "--exclude=./build",
                "--exclude=./game",
                "--exclude=./blob",
                "--exclude=*.log",
                "--exclude=__pycache__",
                "-C",
                str(REPO_DIR),
                ".",
            ],
            check=True,
        )
        remote_tar = win_work.replace("\\", "/") + "/src.tar.gz"
        scp = subprocess.run(
            [
                "scp",
                "-q",
                "-o",
                "BatchMode=yes",
                str(tar_path),
                f"{ssh_host}:{remote_tar}",
            ],
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
        )
        out = filter_ssh_noise(scp.stdout)
        if out:
            print(out, flush=True)
        if scp.returncode != 0:
            raise SystemExit(scp.returncode)
    finally:
        tar_path.unlink(missing_ok=True)
    init_git = (
        f'if [ ! -d "{wsl_src}/.git" ]; then '
        f'rm -rf "{wsl_src}" && git clone -q "{wsl_git_mirror}" "{wsl_src}"; fi'
        if wsl_git_mirror
        else f'mkdir -p "{wsl_src}"'
    )
    extract = (
        f'{init_git} && tar -xzf "{wsl_win_work}/src.tar.gz" -C "{wsl_src}" '
        f'&& rm -f "{wsl_win_work}/src.tar.gz"'
    )
    run_wsl(ssh_host, distro, extract)


def load_config(path: Path) -> configparser.ConfigParser:
    if not path.is_file():
        raise SystemExit(
            f"remote_lockstep: config {path} not found.\n"
            "Create a git-excluded .replay-remote.ini with [remote] settings."
        )
    cfg = configparser.ConfigParser()
    cfg.read(path, encoding="utf-8")
    return cfg


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", help="game id, e.g. th08")
    parser.add_argument(
        "cases",
        nargs="+",
        help="case paths relative to wsl_cases_root/<game>",
    )
    parser.add_argument(
        "--config",
        type=Path,
        default=REPO_DIR / ".replay-remote.ini",
        help="path to git-excluded remote config INI",
    )
    parser.add_argument(
        "--action",
        choices=("lockstep", "capture"),
        default="lockstep",
        help="run visual lockstep or headless .othtc minting (default: lockstep)",
    )
    parser.add_argument(
        "--kind",
        choices=("scripts", "rpy"),
        default="scripts",
        help="for --action capture: mint from .txt/.othtc or .rpy files",
    )
    parser.add_argument(
        "--out",
        type=Path,
        help="for --action capture: pull minted .othtc files to this local dir",
    )
    parser.add_argument(
        "--mode",
        choices=("win", "wsl-gpu", "wsl-cpu"),
        default="win",
        help="execution mode (default: win)",
    )
    parser.add_argument("--jobs", type=int, default=1, help="parallel cases")
    parser.add_argument(
        "--lp-threads", type=int, default=2, help="LP_NUM_THREADS for wsl-cpu"
    )
    parser.add_argument("--tolerance", type=int, default=1)
    parser.add_argument("--max-pairs", type=int, default=100)
    parser.add_argument("--timeout", type=int, default=180)
    parser.add_argument(
        "--no-sync", action="store_true", help="skip syncing source tree"
    )
    parser.add_argument(
        "--no-build", action="store_true", help="skip rebuilding binaries"
    )
    parser.add_argument(
        "--grid-name", default="grid", help="subdirectory under work dir"
    )
    args = parser.parse_args(argv)

    cfg = load_config(args.config)
    r = cfg["remote"]
    ssh_host = r["ssh_host"]
    distro = r.get("wsl_distro", "Ubuntu")
    wsl_work = r["wsl_work_dir"].rstrip("/")
    wsl_git_mirror = r.get("wsl_git_mirror", "").rstrip("/")
    win_work = r["win_work_dir"].rstrip("\\")
    win_python = r["win_python"]
    wsl_data_root = r["wsl_data_root"].rstrip("/")
    wsl_cases_root = r["wsl_cases_root"].rstrip("/")
    wsl_wine_bin = r.get("wsl_wine_bin", "").rstrip("/")
    wsl_wine_prefix = r.get("wsl_wine_prefix_template", "").rstrip("/")
    wsl_dxvk_x32 = r.get("wsl_dxvk_x32", f"{wsl_work}/dxvk/x32").rstrip("/")

    game_section = f"game.{args.game}"
    data_subdir = (
        cfg[game_section]["data_subdir"]
        if game_section in cfg and "data_subdir" in cfg[game_section]
        else args.game
    )

    wsl_src = f"{wsl_work}/src"
    wsl_win_work = "/mnt/" + win_work[0].lower() + win_work[2:].replace("\\", "/")

    if not args.no_sync:
        sync_source(ssh_host, distro, wsl_src, win_work, wsl_win_work, wsl_git_mirror)

    if args.action == "capture":
        if not args.no_build:
            print(f"Building Windows retail for {args.game} ...", flush=True)
            build_cmd = (
                f'set -euo pipefail\ncd "{wsl_src}"\njust replay::build {args.game}\n'
            )
            run_wsl(ssh_host, distro, build_cmd)

        quoted_src = " ".join(f'"{c}"' for c in args.cases)
        win_data_wsl = f"{wsl_win_work}/data/{data_subdir}"
        stage_lines = [
            "set -euo pipefail",
            f'mkdir -p "{wsl_win_work}/build/retail/{args.game}" '
            f'"{wsl_win_work}/tools/shared" '
            f'"{wsl_win_work}/replay/{args.game}" '
            f'"{wsl_win_work}/mint-in" '
            f'"{wsl_win_work}/mint-out"',
            f'cp -f "{wsl_src}/build/retail/{args.game}/{args.game}retail.exe" '
            f'"{wsl_src}/build/retail/{args.game}/{args.game}retail.dll" '
            f'"{wsl_win_work}/build/retail/{args.game}/"',
            f'cp -f "{wsl_src}/tools/harness" "{wsl_win_work}/tools/harness"',
            f'cp -f "{wsl_src}/tools/shared/stamps.py" '
            f'"{wsl_win_work}/tools/shared/stamps.py"',
            f'cp -f "{wsl_src}/replay/{args.game}/rpy."* '
            f'"{wsl_win_work}/replay/{args.game}/" 2>/dev/null || true',
            f'if [ ! -d "{win_data_wsl}" ]; then',
            f'    mkdir -p "{wsl_win_work}/data"',
            f'    cp -a "{wsl_data_root}/{data_subdir}" "{win_data_wsl}"',
            "fi",
            f'if [ -f "{wsl_dxvk_x32}/d3d8.dll" ]; then',
            f'    cp -f "{wsl_dxvk_x32}/d3d8.dll" "{wsl_dxvk_x32}/d3d9.dll" '
            f'"{win_data_wsl}/"',
            '    printf "d3d9.enumerateByDisplays = False\\n'
            f'd3d9.presentInterval = 0\\n" > "{win_data_wsl}/dxvk.conf"',
            "fi",
            f'rm -rf "{wsl_win_work}/mint-in/"* "{wsl_win_work}/mint-out/"*',
            f"for rel in {quoted_src}; do",
            f'    src="{wsl_cases_root}/{args.game}/$rel"',
            '    [ -e "$src" ] || src="$rel"',
            f'    cp -f "$src" "{wsl_win_work}/mint-in/$(basename "$src")"',
            "done",
        ]
        run_wsl(ssh_host, distro, "\n".join(stage_lines) + "\n")

        win_data = f"{win_work}\\data\\{data_subdir}"
        win_cmd = (
            f'"{win_python}" "{win_work}\\tools\\harness" capture-batch '
            f'{args.game} "{win_work}\\mint-in" "{win_work}\\mint-out" '
            f"--kind {args.kind} --backend retail "
            f'--data "{win_data}" --headless '
            f"--jobs {args.jobs} --timeout {args.timeout}"
        )
        print(
            f"Minting {len(args.cases)} {args.game} case(s) headless on "
            f"native Windows Session 0 (jobs={args.jobs}) ...",
            flush=True,
        )
        t0 = time.monotonic()
        proc = run_win(ssh_host, win_cmd, check=False)
        elapsed = time.monotonic() - t0
        print(f"Total remote mint wall time: {elapsed:.2f} s", flush=True)
        if proc.returncode == 0 and args.out is not None:
            args.out.mkdir(parents=True, exist_ok=True)
            run_wsl(
                ssh_host,
                distro,
                f'tar -cf "{wsl_win_work}/mint-out.tar" -C "{wsl_win_work}/mint-out" .',
            )
            remote_tar = win_work.replace("\\", "/") + "/mint-out.tar"
            with tempfile.NamedTemporaryFile(suffix=".tar", delete=False) as tmp:
                local_tar = Path(tmp.name)
            try:
                subprocess.run(
                    [
                        "scp",
                        "-q",
                        "-o",
                        "BatchMode=yes",
                        f"{ssh_host}:{remote_tar}",
                        str(local_tar),
                    ],
                    check=True,
                )
                subprocess.run(
                    ["tar", "-xf", str(local_tar), "-C", str(args.out)],
                    check=True,
                )
            finally:
                local_tar.unlink(missing_ok=True)
            print(f"Pulled minted cases to {args.out}", flush=True)
        return proc.returncode

    if args.mode in ("wsl-gpu", "wsl-cpu"):
        if not args.no_build:
            print(
                f"Building retail + Linux native release for {args.game} ...",
                flush=True,
            )
            build_cmd = (
                f'set -euo pipefail\ncd "{wsl_src}"\n'
                f"just replay::build {args.game}\n"
                "just _docker_build linux media\n"
                "just _docker_run linux media build --target release "
                f"--only {args.game}native\n"
            )
            run_wsl(ssh_host, distro, build_cmd)

        driver = "d3d12" if args.mode == "wsl-gpu" else "llvmpipe"
        lp_env = (
            f"export LP_NUM_THREADS={args.lp_threads}" if args.mode == "wsl-cpu" else ""
        )
        wine_path = f'export PATH="{wsl_wine_bin}:$PATH"' if wsl_wine_bin else ""
        wine_pfx = f'export WINEPREFIX="{wsl_wine_prefix}"' if wsl_wine_prefix else ""
        case_args = " ".join(f'"{wsl_cases_root}/{args.game}/{c}"' for c in args.cases)
        grid_dir = f"{wsl_work}/{args.grid_name}-{args.mode}"
        pfx_dir = f"{wsl_work}/prefixes"
        native_bin = f"{wsl_src}/build/linux/release/{args.game}native"
        run_cmd = (
            f'set -euo pipefail\ncd "{wsl_src}"\n'
            f"{wine_path}\n{wine_pfx}\n"
            f"export GALLIUM_DRIVER={driver}\n{lp_env}\n"
            f'rm -rf "{grid_dir}"\n'
            f'python3 tools/screen_grid/screen_grid lockstep "{grid_dir}" '
            f"{case_args} \\\n"
            f'    --data "{wsl_data_root}/{data_subdir}" \\\n'
            f'    --native-program "{native_bin}" \\\n'
            f'    --prefixes "{pfx_dir}" \\\n'
            f"    --jobs {args.jobs} \\\n"
            f"    --tolerance {args.tolerance} \\\n"
            f"    --max-pairs {args.max_pairs} \\\n"
            f"    --timeout {args.timeout}\n"
        )
        print(
            f"Running {args.mode} ({driver}) lockstep "
            f"({len(args.cases)} case(s), jobs={args.jobs}) ...",
            flush=True,
        )
        t0 = time.monotonic()
        run_wsl(ssh_host, distro, run_cmd)
        print(f"Total remote wall time: {time.monotonic() - t0:.2f} s", flush=True)
        return 0

    # Native Windows Session 0 mode (DXVK enumerateByDisplays=False + GL).
    if not args.no_build:
        print(
            f"Building Windows retail + native release for {args.game} ...",
            flush=True,
        )
        build_cmd = (
            f'set -euo pipefail\ncd "{wsl_src}"\n'
            f"just replay::build {args.game}\n"
            "just _docker_build win media\n"
            "just _docker_run win media build --target release "
            f"--only {args.game}native\n"
        )
        run_wsl(ssh_host, distro, build_cmd)

    quoted_cases = " ".join(f'"{c}"' for c in args.cases)
    win_data_wsl = f"{wsl_win_work}/data/{data_subdir}"
    stage_lines = [
        "set -euo pipefail",
        f'mkdir -p "{wsl_win_work}/build/retail/{args.game}" '
        f'"{wsl_win_work}/build/win/release" '
        f'"{wsl_win_work}/tools/screen_grid" '
        f'"{wsl_win_work}/cases"',
        f'cp -f "{wsl_src}/build/retail/{args.game}/{args.game}retail.exe" '
        f'"{wsl_src}/build/retail/{args.game}/{args.game}retail.dll" '
        f'"{wsl_win_work}/build/retail/{args.game}/"',
        f'cp -f "{wsl_src}/build/win/release/{args.game}native.exe" '
        f'"{wsl_win_work}/build/win/release/"',
        f'cp -f "{wsl_src}/build/win/release/"*.dll '
        f'"{wsl_win_work}/build/win/release/" 2>/dev/null || true',
        f'cp -f "{wsl_src}/tools/harness" "{wsl_win_work}/tools/harness"',
        f'cp -f "{wsl_src}/tools/screen_grid/screen_grid" '
        f'"{wsl_win_work}/tools/screen_grid/screen_grid"',
        f'cp -f "{wsl_src}/tools/screen_grid/browser.html" '
        f'"{wsl_win_work}/tools/screen_grid/browser.html"',
        f'if [ ! -d "{win_data_wsl}" ]; then',
        f'    mkdir -p "{wsl_win_work}/data"',
        f'    cp -a "{wsl_data_root}/{data_subdir}" "{win_data_wsl}"',
        "fi",
        f'if [ -f "{wsl_dxvk_x32}/d3d8.dll" ]; then',
        f'    cp -f "{wsl_dxvk_x32}/d3d8.dll" "{wsl_dxvk_x32}/d3d9.dll" '
        f'"{win_data_wsl}/"',
        '    printf "d3d9.enumerateByDisplays = False\\n'
        f'd3d9.presentInterval = 0\\n" > "{win_data_wsl}/dxvk.conf"',
        "fi",
        f'rm -rf "{wsl_win_work}/cases/"*',
        f"for rel in {quoted_cases}; do",
        f'    cp -f "{wsl_cases_root}/{args.game}/$rel" '
        f'"{wsl_win_work}/cases/$(basename "$rel")"',
        "done",
    ]
    run_wsl(ssh_host, distro, "\n".join(stage_lines) + "\n")

    win_cases = " ".join(f'"{win_work}\\cases\\{Path(c).name}"' for c in args.cases)
    win_grid = f"{win_work}\\{args.grid_name}-win"
    win_data = f"{win_work}\\data\\{data_subdir}"
    win_native = f"{win_work}\\build\\win\\release\\{args.game}native.exe"
    win_cmd = (
        f'"{win_python}" "{win_work}\\tools\\screen_grid\\screen_grid" '
        f'lockstep "{win_grid}" {win_cases} '
        f'--data "{win_data}" '
        f'--native-program "{win_native}" '
        f"--jobs {args.jobs} "
        f"--tolerance {args.tolerance} "
        f"--max-pairs {args.max_pairs} "
        f"--timeout {args.timeout}"
    )
    print(
        f"Running native Windows Session 0 GPU lockstep "
        f"({len(args.cases)} case(s), jobs={args.jobs}) ...",
        flush=True,
    )
    t0 = time.monotonic()
    proc = run_win(ssh_host, win_cmd, check=False)
    print(f"Total remote wall time: {time.monotonic() - t0:.2f} s", flush=True)
    return proc.returncode


if __name__ == "__main__":
    sys.exit(main())
