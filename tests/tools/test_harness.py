"""Tests of tools/harness without a game."""

import contextlib
import importlib.machinery
import importlib.util
import io
import json
import os
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path
from types import ModuleType
from unittest import mock

TOOLS_DIR = Path(__file__).resolve().parents[2] / "tools"


def load(name: str) -> ModuleType:
    loader = importlib.machinery.SourceFileLoader(name, str(TOOLS_DIR / name))
    spec = importlib.util.spec_from_loader(name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


harness = load("harness")

# Loading the harness put tools/ on sys.path.
from shared.patches import parse_listing, patch_ini  # noqa: E402

# The pinned copy that the cases of the fetch-pinned tests name.
PIN = "20260711-a3f9c1"


def write_capture(
    command: list[str], env: dict[str, str] | None = None
) -> subprocess.CompletedProcess[str]:
    Path(command[2]).write_bytes(b"captured case")
    return subprocess.CompletedProcess(command, 0)


class HarnessTest(unittest.TestCase):
    def setUp(self) -> None:
        # resolve: on macOS the temporary folder lies behind a symlink.
        self.dir = Path(tempfile.mkdtemp()).resolve()

    def test_a_capture_passes_the_command_line_to_the_program(self) -> None:
        commands = []

        def run(
            command: list[str], env: dict[str, str] | None = None
        ) -> subprocess.CompletedProcess[str]:
            commands.append(command)
            return write_capture(command, env)

        script = self.dir / "inputs.txt"
        script.write_text("frames 1\n")
        rpy = self.dir / "x.rpy"
        program = self.dir / "th06native"
        program.touch()
        argv = ["capture", "th06", str(self.dir / "c.othtc"), "--data"]
        argv += [str(self.dir), "--script", str(script), "--headless"]
        argv += ["--file", f"{rpy}=replay/a.rpy", "--program", str(program)]
        with mock.patch.object(harness.subprocess, "run", run):
            self.assertEqual(harness.main(argv), 0)
        command = commands[0]
        self.assertEqual(command[0], str(program))
        self.assertEqual(command[1], "capture")
        self.assertEqual(Path(command[2]).name, "c.othtc")
        self.assertEqual(Path(command[2]).parent.parent, self.dir)
        self.assertIn("--headless", command)
        self.assertEqual(command[command.index("--script") + 1], str(script))
        self.assertEqual(command[command.index("--file") + 1], f"{rpy}=replay/a.rpy")

    def test_a_capture_keeps_selected_screenshots_in_its_output(self) -> None:
        program = self.dir / "th04native"
        program.touch()
        script = self.dir / "inputs.txt"
        script.write_text("frames 1\n")
        shots = self.dir / "frames.txt"
        shots.write_text("0\n")
        out = self.dir / "screenshots"
        argv = ["capture", "th04", str(self.dir / "c.othtc")]
        argv += ["--data", str(self.dir), "--script", str(script)]
        argv += ["--out", str(out), "--shots", "@" + str(shots)]
        argv += ["--fast"]
        argv += ["--program", str(program)]
        with mock.patch.object(harness.subprocess, "run") as run:
            run.side_effect = write_capture
            self.assertEqual(harness.main(argv), 0)
        command = run.call_args.args[0]
        self.assertEqual(command[command.index("--out") + 1], str(out))
        self.assertEqual(command[command.index("--shots") + 1], "@" + str(shots))
        self.assertIn("--fast", command)

    def test_capture_screenshots_require_a_persistent_output(self) -> None:
        argv = ["capture", "th04", str(self.dir / "c.othtc")]
        argv += ["--data", str(self.dir), "--shots", "0"]
        with self.assertRaises(SystemExit):
            harness.main(argv)

    def test_capture_replaces_its_destination_only_after_success(self) -> None:
        program = self.dir / "th06native"
        program.touch()
        case = self.dir / "c.othtc"
        argv = ["capture", "th06", str(case), "--data", str(self.dir)]
        argv += ["--program", str(program)]
        for status, content in [(0, None), (0, b""), (1, b"partial")]:
            with self.subTest(status=status, content=content):
                case.write_bytes(b"old case")

                def run(
                    command: list[str],
                    env: dict[str, str] | None = None,
                    *,
                    content: bytes | None = content,
                    status: int = status,
                ) -> subprocess.CompletedProcess[str]:
                    if content is not None:
                        Path(command[2]).write_bytes(content)
                    return subprocess.CompletedProcess(command, status)

                with (
                    mock.patch.object(harness.subprocess, "run", run),
                    mock.patch("sys.stderr", new_callable=io.StringIO),
                ):
                    self.assertEqual(harness.main(argv), status or 2)
                self.assertEqual(case.read_bytes(), b"old case")
                self.assertEqual(list(self.dir.glob(".harness-capture-*")), [])
        with mock.patch.object(harness.subprocess, "run", write_capture):
            self.assertEqual(harness.main(argv), 0)
        self.assertEqual(case.read_bytes(), b"captured case")

    def test_capture_requires_a_new_case_file(self) -> None:
        program = self.dir / "th06native"
        program.touch()
        case = self.dir / "c.othtc"
        argv = ["capture", "th06", str(case), "--data", str(self.dir)]
        argv += ["--program", str(program)]
        with (
            mock.patch.object(harness.subprocess, "run") as run,
            mock.patch("sys.stderr", new_callable=io.StringIO) as stderr,
        ):
            run.return_value.returncode = 0
            self.assertEqual(harness.main(argv), 2)
        self.assertIn("capture produced no case", stderr.getvalue())
        self.assertFalse(case.exists())

    def test_batch_keeps_the_log_when_no_case_was_written(self) -> None:
        sources = self.dir / "sources"
        sources.mkdir()
        (sources / "menu.txt").write_text("frames 1\n")
        out = self.dir / "captured"
        argv = ["capture-batch", "th06", str(sources), str(out)]
        argv += ["--data", str(self.dir), "--jobs", "1"]
        with (
            mock.patch.object(harness.subprocess, "run") as run,
            mock.patch("sys.stdout", new_callable=io.StringIO) as stdout,
        ):
            run.return_value.returncode = 0
            self.assertEqual(harness.main(argv), 1)
        self.assertIn("FAIL menu", stdout.getvalue())
        self.assertTrue((out / "menu.log").is_file())

    def test_a_dosbox_run_starts_a_container_with_its_paths(self) -> None:
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

        case = self.dir / "cases" / "c.othtc"
        case.parent.mkdir()
        case.touch()
        data = self.dir / "data"
        data.mkdir()
        out = self.dir / "out"
        program = self.dir / "bin" / "th01dosbox"
        program.parent.mkdir()
        program.touch()
        argv = ["replay", str(case), "--backend", "dosbox", "--data", str(data)]
        argv += ["--out", str(out), "--program", str(program)]
        with (
            mock.patch.object(harness.subprocess, "run", run),
            mock.patch.object(harness, "read_manifest") as manifest,
            mock.patch.object(harness.shutil, "which", return_value=None),
        ):
            manifest.return_value = {"case": {"game": "th01"}}
            self.assertEqual(harness.main(argv), 0)
        command = commands[0]
        self.assertEqual(command[:4], ["docker", "run", "--rm", "--init"])
        self.assertIn(f"{data}:{data}:ro", command)
        self.assertIn(f"{out}:{out}", command)
        self.assertIn(f"{case.parent}:{case.parent}:ro", command)
        self.assertIn(f"{program.parent}:{program.parent}:ro", command)
        image = command.index(harness.dosbox_image())
        self.assertEqual(command[image + 1 : image + 3], [str(program), "replay"])
        self.assertTrue(out.is_dir())

    def test_dosbox_live_mounts_only_its_display_socket(self) -> None:
        self.check_live_display_socket(Path("/tmp/.X11-unix/X364"))

    def test_dosbox_live_accepts_a_private_display_socket(self) -> None:
        self.check_live_display_socket(self.dir / "X364")

    def check_live_display_socket(self, source: Path) -> None:
        program = self.dir / "th01dosbox"
        program.touch()
        out = self.dir / "out"
        argv = ["capture", "th01", str(self.dir / "c.othtc"), "--data"]
        argv += [str(self.dir), "--live", "--backend", "dosbox"]
        argv += ["--program", str(program), "--out", str(out)]
        with (
            mock.patch.dict(
                harness.os.environ,
                {
                    "DISPLAY": ":364",
                    "XAUTHORITY": "",
                    "OPENTOUHOU_X11_SOCKET": str(source),
                },
            ),
            mock.patch.object(harness.shutil, "which", return_value=None),
            mock.patch.object(Path, "is_socket", return_value=True),
            mock.patch.object(harness.subprocess, "run") as run,
        ):

            def capture(
                command: list[str], env: dict[str, str] | None = None
            ) -> subprocess.CompletedProcess[str]:
                index = command.index(str(program))
                return write_capture(command[index:], env)

            run.side_effect = capture
            self.assertEqual(harness.main(argv), 0)
        command = run.call_args.args[0]
        self.assertIn("--live", command)
        self.assertIn("DISPLAY=:364", command)
        self.assertIn("SDL_VIDEODRIVER=x11", command)
        self.assertIn(f"{source.resolve()}:/tmp/.X11-unix/X364:ro", command)
        self.assertNotIn("/tmp/.X11-unix:/tmp/.X11-unix", command)

    def test_dosbox_live_needs_a_local_display(self) -> None:
        program = self.dir / "th01dosbox"
        program.touch()
        argv = ["capture", "th01", str(self.dir / "c.othtc"), "--data", str(self.dir)]
        argv += ["--live", "--backend", "dosbox", "--program", str(program)]
        with (
            mock.patch.dict(harness.os.environ, {"DISPLAY": "remote:0"}),
            mock.patch.object(harness.shutil, "which", return_value=None),
            mock.patch.object(harness.subprocess, "run") as run,
        ):
            self.assertEqual(harness.main(argv), 2)
        run.assert_not_called()

    def test_window_needs_the_retail_backend(self) -> None:
        argv = ["capture", "th06", str(self.dir / "c.othtc"), "--data"]
        argv += [str(self.dir), "--live", "--window"]
        with self.assertRaises(SystemExit):
            harness.main(argv)

    def write_patch(
        self, patch_id: str, needs: list[str], root: str = "patches"
    ) -> None:
        """Writes the folder <root>/th06/<patch_id> with a patch.ini."""
        patch = self.dir / root / "th06" / patch_id
        patch.mkdir(parents=True)
        (patch / "patch.ini").write_text(
            f"title = {patch_id}\nneeds = {' '.join(needs)}\n"
        )

    def write_patch_zip(
        self, patch_id: str, needs: list[str], root: str = "patches"
    ) -> None:
        """Writes <root>/th06/<patch_id>.zip with a patch.ini."""
        game_dir = self.dir / root / "th06"
        game_dir.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(game_dir / f"{patch_id}.zip", "w") as archive:
            ini = f"title = {patch_id} zip\nneeds = {' '.join(needs)}\n"
            archive.writestr("patch.ini", ini)

    def test_patches_load_after_what_they_need(self) -> None:
        self.write_patch("en", ["base_tsa", "script_latin"])
        self.write_patch("script_latin", ["base_tsa"])
        self.write_patch("base_tsa", [])
        self.write_patch("de", [])
        self.write_patch_zip("fr", ["base_tsa"])
        (self.dir / "patches/th06/notes").mkdir()
        (self.dir / "patches/th07/it").mkdir(parents=True)
        (self.dir / "patches/th07/it/patch.ini").write_text("")
        patches = [self.dir / "patches"]
        installed = harness.installed_patches(patches, "th06")
        self.assertEqual(installed, ["base_tsa", "de", "en", "fr", "script_latin"])
        self.assertEqual(harness.installed_patches(patches, "th07"), ["it"])
        self.assertEqual(harness.resolve_patch(installed, "en"), "en")
        self.assertEqual(
            harness.load_order(patches, "th06", "en"),
            ["base_tsa", "script_latin", "en"],
        )
        self.assertEqual(harness.load_order(patches, "th06", "fr"), ["base_tsa", "fr"])
        with self.assertRaises(SystemExit):
            harness.resolve_patch(installed, "it")
        with self.assertRaises(SystemExit) as raised:
            harness.resolve_patch(installed, "thpatch/lang_en")
        self.assertIn("thcrap", str(raised.exception))

    def write_case(self, path: str, patches: str = "") -> Path:
        """Writes the case file path, of th06, with patches in [backend],
        into a cases repository rooted at cases/."""
        (self.dir / "cases").mkdir(exist_ok=True)
        (self.dir / "cases/patches-pin.txt").write_text("pin\n")
        case = self.dir / path
        case.parent.mkdir(parents=True, exist_ok=True)
        ini = "[case]\ngame = th06\n"
        if patches:
            ini += f"[backend]\npatches = {patches}\n"
        with zipfile.ZipFile(case, "w") as archive:
            archive.writestr("case.ini", ini)
        return case

    def test_a_case_adds_its_repositorys_patches_after_the_given(self) -> None:
        case = self.write_case("cases/th06/run/a.othtc")
        own = self.dir / "cases/patches"
        own.mkdir()
        main = self.dir / "patches"
        roots = harness.cases_patches_roots([main], case)
        self.assertEqual(roots, [main, own])

    def test_a_case_keeps_its_repositorys_patches_where_given(self) -> None:
        case = self.write_case("cases/th06/run/a.othtc")
        own = self.dir / "cases/patches"
        own.mkdir()
        main = self.dir / "patches"
        roots = harness.cases_patches_roots([own, main], case)
        self.assertEqual(roots, [own, main])

    def test_a_repository_without_patches_adds_no_folder(self) -> None:
        case = self.write_case("cases/th06/run/a.othtc")
        self.assertEqual(harness.cases_patches_roots(None, case), [])

    def test_a_case_outside_a_repository_adds_no_folder(self) -> None:
        self.write_case("cases/th06/run/a.othtc")
        (self.dir / "cases/patches").mkdir()
        loose = self.write_case("loose.othtc")
        main = self.dir / "patches"
        self.assertEqual(harness.cases_patches_roots([main], loose), [main])

    def test_replay_names_a_patch_that_no_folder_has(self) -> None:
        case = self.write_case("cases/th06/run/a_en.othtc", patches="en")
        self.write_patch("de", [], root="cases/patches")
        argv = ["replay", str(case), "--data", str(self.dir)]
        argv += ["--out", str(self.dir / "out")]
        argv += ["--patches", str(self.dir / "patches")]
        with (
            mock.patch.object(harness.subprocess, "run") as run,
            self.assertRaises(SystemExit) as raised,
        ):
            harness.main(argv)
        self.assertIn("the patch en is not installed", str(raised.exception))
        run.assert_not_called()

    def test_patches_come_from_the_first_folder_that_has_them(self) -> None:
        self.write_patch("fix", ["base_tsa"], root="cases")
        self.write_patch("base_tsa", [], root="cases")
        (self.dir / "cases/th06/base_tsa/extra.js").write_text("{}")
        self.write_patch("base_tsa", [])
        self.write_patch("en", ["base_tsa"])
        self.write_patch_zip("en", ["base_tsa"])
        roots = harness.patch_roots(
            os.pathsep.join([str(self.dir / "patches"), "", str(self.dir / "cases")])
        )
        self.assertEqual(roots, [self.dir / "patches", self.dir / "cases"])
        dirs = harness.patch_dirs(roots, "th06")
        self.assertEqual(dirs["base_tsa"], self.dir / "patches/th06/base_tsa")
        self.assertEqual(dirs["en"], self.dir / "patches/th06/en.zip")
        self.assertEqual(dirs["fix"], self.dir / "cases/th06/fix")
        self.assertEqual(patch_ini(dirs["en"])["title"], "en zip")
        order = harness.load_order(roots, "th06", "fix,en")
        self.assertEqual(order, ["base_tsa", "en", "fix"])
        self.assertEqual(harness.merged_patches(tuple(roots[:1]), "th06"), roots[0])
        merged = harness.merged_patches(tuple(roots), "th06")
        self.assertEqual(harness.installed_patches([merged], "th06"), sorted(dirs))
        for patch in dirs.values():
            self.assertEqual((merged / "th06" / patch.name).resolve(), patch.resolve())
        self.assertFalse((merged / "th06/base_tsa/extra.js").exists())
        self.assertIs(harness.merged_patches(tuple(roots), "th06"), merged)
        with mock.patch.object(Path, "symlink_to", side_effect=OSError):
            copied = harness.merged_patches.__wrapped__(tuple(roots), "th06")
        self.assertEqual(harness.installed_patches([copied], "th06"), sorted(dirs))
        self.assertFalse((copied / "th06/base_tsa").is_symlink())
        self.assertTrue((copied / "th06/en.zip").is_file())
        self.assertFalse((copied / "th06/base_tsa/extra.js").exists())

    def write_zip(
        self, name: str, files: dict[str, str], pin: str = PIN, game: str = "th06"
    ) -> None:
        """Writes the pinned copy's <game>/<name>.zip, which holds files."""
        game_dir = self.dir / "server" / pin / game
        game_dir.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(game_dir / f"{name}.zip", "w") as archive:
            for path, text in files.items():
                archive.writestr(path, text)

    def write_thcrap(self, ref: str, dependencies: list[str], files_js: str) -> None:
        """Writes the pinned copy's thcrap patch ref, a <repo>/<patch>."""
        patch = self.dir / "server" / PIN / "thcrap" / ref
        (patch / "th06").mkdir(parents=True, exist_ok=True)
        (patch / "patch.js").write_text(json.dumps({"dependencies": dependencies}))
        (patch / "files.js").write_text(files_js)
        (patch / "th06/msg1.jdiff").write_text("{}")

    def write_server(self) -> None:
        """Writes a cases folder that names the pinned copy PIN, and a
        server folder whose PIN holds, for th06, lang_en, which needs latin,
        and lang_de, lang_en for th07, and the thcrap patches of their
        languages."""
        (self.dir / "cases").mkdir(exist_ok=True)
        (self.dir / "cases/patches-pin.txt").write_text(f"{PIN}\n")
        en_ini = "title = English\nlanguage = en\nneeds = latin\n"
        self.write_zip("lang_en", {"patch.ini": en_ini, "th06/msg.toml": "one"})
        self.write_zip("latin", {"patch.ini": "title = Latin\n"})
        de_ini = "title = Deutsch\nlanguage = de\n"
        self.write_zip("lang_de", {"patch.ini": de_ini})
        th07_ini = "title = English\nlanguage = en\n"
        self.write_zip("lang_en", {"patch.ini": th07_ini}, game="th07")
        self.write_thcrap("thpatch/lang_en", ["base_tsa"], "{}")
        self.write_thcrap("thpatch/lang_de", ["nmlgc/base_tsa"], "{}")
        self.write_thcrap("nmlgc/base_tsa", [], "{}")

    def fetch_argv(self, *args: str) -> list[str]:
        """Returns the arguments of fetch-pinned into self.dir/pinned, from
        the cases and server folders of write_server, then args."""
        argv = ["fetch-pinned", str(self.dir / "pinned")]
        argv += ["--server", str(self.dir / "server")]
        return argv + ["--cases", str(self.dir / "cases"), *args]

    def fetch(self, *args: str) -> str:
        """Runs fetch-pinned with args; returns its log."""
        with contextlib.redirect_stderr(io.StringIO()) as log:
            self.assertEqual(harness.main(self.fetch_argv(*args)), 0)
        return log.getvalue()

    def fetch_error(self, *args: str) -> str:
        """Runs fetch-pinned with args, which fails; returns its message."""
        with self.assertRaises(SystemExit) as raised:
            harness.main(self.fetch_argv(*args))
        return str(raised.exception)

    def test_a_listing_gives_the_stamp_after_each_link(self) -> None:
        html = (
            '<html><body><pre><a href="../">../</a>\n'
            '<a href="de.zip">de.zip</a>     27-Dec-2026 10:00    1234\n'
            '<a href="thcrap/">thcrap/</a>   27-Dec-2026 09:00    -\n'
            '<a href="a%20b.zip">a b.zip</a>\n'
        )
        self.assertEqual(
            parse_listing(html),
            {
                "de.zip": "27-Dec-2026 10:00 1234",
                "thcrap/": "27-Dec-2026 09:00 -",
                "a b.zip": "",
            },
        )

    def test_fetch_pinned_installs_a_language_once(self) -> None:
        self.write_server()
        log = self.fetch("lang_en")
        into = self.dir / "pinned"
        self.assertIn("th06/lang_en: downloaded", log)
        self.assertIn("th06/latin: downloaded", log)
        self.assertIn("th07/lang_en: downloaded", log)
        self.assertIn("9 files fetched", log)
        th06 = into / "th06"
        with zipfile.ZipFile(th06 / "lang_en.zip") as archive:
            self.assertEqual(archive.read("th06/msg.toml"), b"one")
        self.assertTrue((th06 / "latin.stamp").is_file())
        self.assertFalse((th06 / "lang_en.zip.part").exists())
        self.assertFalse((th06 / "lang_de.zip").exists())
        repos = into / "thcrap/repos"
        self.assertTrue((repos / "thpatch/lang_en/th06/msg1.jdiff").is_file())
        self.assertTrue((repos / "nmlgc/base_tsa/patch.js").is_file())
        self.assertFalse((repos / "thpatch/lang_de").exists())
        self.assertIn(", 0 files fetched", self.fetch("lang_en"))
        en_ini = "title = English\nlanguage = en\n"
        self.write_zip("lang_en", {"patch.ini": en_ini, "th06/a.toml": "two"})
        self.write_thcrap("nmlgc/base_tsa", [], "{} ")
        log = self.fetch("lang_en")
        self.assertIn("th06/lang_en: downloaded", log)
        self.assertNotIn("latin", log)
        self.assertNotIn("th07", log)
        self.assertIn("thcrap nmlgc/base_tsa: 3 files", log)
        self.assertNotIn("lang_en: 3 files", log)
        self.assertEqual(patch_ini(th06 / "lang_en.zip").get("needs"), None)

    def test_fetch_pinned_installs_every_patch_by_default(self) -> None:
        self.write_server()
        self.fetch()
        into = self.dir / "pinned"
        installed = harness.installed_patches([into], "th06")
        self.assertEqual(installed, ["lang_de", "lang_en", "latin"])
        self.assertEqual(harness.installed_patches([into], "th07"), ["lang_en"])
        self.assertTrue((into / "thcrap/repos/thpatch/lang_de/patch.js").is_file())
        self.assertIn("no lang_fr", self.fetch_error("lang_fr"))

    def test_fetch_pinned_installs_the_pin_that_the_cases_name(self) -> None:
        self.write_server()
        other = "20261201-0b1c2d"
        self.write_zip("lang_en", {"patch.ini": "title = Other\n"}, other)
        self.assertIn(f"patches {PIN} in", self.fetch("latin"))
        log = self.fetch("--pin", other, "lang_en")
        self.assertIn(f"patches {other} in", log)
        into = self.dir / "pinned"
        self.assertEqual(patch_ini(into / "th06/lang_en.zip")["title"], "Other")
        (self.dir / "cases/patches-pin.txt").write_text("20270101-ffffff\n")
        self.assertIn("the pin moved", self.fetch_error())
        self.assertIn("is not a pinned copy", self.fetch_error("--pin", "pinned"))
        (self.dir / "cases/patches-pin.txt").unlink()
        self.assertIn("patches-pin.txt is missing", self.fetch_error())

    def test_a_bare_thcrap_dependency_may_sit_in_another_repo(self) -> None:
        patches = {
            "thpatch/lang_en": {"dependencies": ["nmlgc/base_tsa", "script_latin"]},
            "nmlgc/base_tsa": {},
            "nmlgc/script_latin": {"dependencies": ["base_tsa"]},
        }

        def read(ref: str) -> bytes:
            if ref not in patches:
                raise FileNotFoundError(ref)
            return json.dumps(patches[ref]).encode()

        stack = harness.thcrap_stack("thpatch/lang_en", read)
        self.assertEqual(
            stack, ["nmlgc/base_tsa", "nmlgc/script_latin", "thpatch/lang_en"]
        )
        patches["thpatch/script_latin"] = {}
        stack = harness.thcrap_stack("thpatch/lang_en", read)
        self.assertEqual(
            stack, ["nmlgc/base_tsa", "thpatch/script_latin", "thpatch/lang_en"]
        )
        patches["thpatch/lang_en"] = {"dependencies": ["fonts"]}
        with self.assertRaises(FileNotFoundError):
            harness.thcrap_stack("thpatch/lang_en", read)

    def test_a_retail_replay_with_mods_gets_a_thcrap_configuration(self) -> None:
        self.write_patch("en", ["latin"])
        with (self.dir / "patches/th06/en/patch.ini").open("a") as ini:
            ini.write("language = en\n")
        self.write_patch_zip("latin", [])
        self.write_patch("nofix", [])
        (self.dir / "patches/th06/nofix/patch.js").write_text("{}")
        repos = self.dir / "thcrap/repos"
        for ref, dependencies in (
            ("thpatch/lang_en", ["nmlgc/base_tsa"]),
            ("nmlgc/base_tsa", []),
        ):
            (repos / ref).mkdir(parents=True)
            patch_js = json.dumps({"dependencies": dependencies})
            (repos / ref / "patch.js").write_text(patch_js)
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

        program = self.dir / "th06retail.exe"
        program.write_bytes(b"")
        out = self.dir / "out"
        manifest = {"case": {"game": "th06"}, "backend": {"patches": "en,nofix"}}
        argv = ["replay", str(self.dir / "c.othtc"), "--data", str(self.dir)]
        argv += ["--out", str(out), "--backend", "retail", "--program", str(program)]
        argv += ["--patches", str(self.dir / "patches")]
        argv += ["--thcrap", str(self.dir / "thcrap")]
        with (
            mock.patch.object(harness, "read_manifest", return_value=manifest),
            mock.patch.object(harness, "under_wine", return_value=False),
            mock.patch.object(harness.subprocess, "run", run),
        ):
            self.assertEqual(harness.main(argv), 0)
        config = json.loads((out / "thcrap.js").read_text())
        archives = [patch["archive"] for patch in config["patches"]]
        self.assertEqual(len(archives), 3)
        self.assertTrue(archives[0].endswith("base_tsa\\"))
        self.assertTrue(archives[1].endswith("lang_en\\"))
        self.assertTrue(archives[2].endswith("nofix\\"))
        self.assertIn("--thcrap-config", commands[0])

    def test_a_replay_passes_its_draw_dump_frame_to_the_program(self) -> None:
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

        program = self.dir / "th06.exe"
        program.write_bytes(b"")
        manifest = {"case": {"game": "th06"}}
        argv = ["replay", str(self.dir / "c.othtc"), "--data", str(self.dir)]
        argv += ["--out", str(self.dir / "out"), "--program", str(program)]
        argv += ["--dump-draws", "1616"]
        with (
            mock.patch.object(harness, "read_manifest", return_value=manifest),
            mock.patch.object(harness, "under_wine", return_value=False),
            mock.patch.object(harness.subprocess, "run", run),
        ):
            self.assertEqual(harness.main(argv), 0)
        command = commands[0]
        index = command.index("--dump-draws")
        self.assertEqual(command[index + 1], "1616")

    def test_cycles_pass_from_the_case_or_script_to_the_program(self) -> None:
        commands = []

        def run(command, env=None):
            commands.append(command)
            return mock.Mock(returncode=0)

        program = self.dir / "th02dosbox"
        program.touch()
        manifest = {"case": {"game": "th02"}, "backend": {"cycles": "1000000"}}
        argv = ["replay", str(self.dir / "c.othtc"), "--data", str(self.dir)]
        argv += ["--out", str(self.dir / "out"), "--program", str(program)]
        with (
            mock.patch.object(harness, "read_manifest", return_value=manifest),
            mock.patch.object(harness.subprocess, "run", run),
        ):
            self.assertEqual(harness.main(argv), 0)
        index = commands[0].index("--cycles")
        self.assertEqual(commands[0][index + 1], "1000000")
        script = self.dir / "s.txt"
        script.write_text("frames 9\nbackend cycles 2000  # fast\n")
        self.assertEqual(harness.script_backend(script, "cycles"), "2000")
        self.assertIsNone(harness.script_backend(script, "mods"))

    def test_a_check_replays_each_case_on_its_backend(self) -> None:
        program = self.dir / "th04dosbox"
        program.touch()
        cases = self.dir / "cases"
        cases.mkdir()
        (cases / "a.othtc").touch()
        argv = ["check", "th04", str(cases), "--data", str(self.dir)]
        argv += ["--backend", "dosbox", "--program", str(program)]
        with mock.patch.object(harness.subprocess, "run") as run:
            run.return_value.returncode = 0
            run.return_value.stdout = ""
            harness.main(argv)
        command = run.call_args.args[0]
        self.assertEqual(command[2], "replay")
        self.assertEqual(command[command.index("--backend") + 1], "dosbox")

    def test_a_drawing_check_prints_what_view_pairing_could_not_do(self) -> None:
        program = self.dir / "th06native"
        program.touch()
        cases = self.dir / "cases"
        cases.mkdir()
        (cases / "a.othtc").touch()
        (cases / "b.othtc").touch()
        argv = ["check", "th06", str(cases), "--data", str(self.dir), "--draw"]
        argv += ["--program", str(program)]
        steps = iter(("1.5", "4"))

        def run(command: list[str], **kwargs: object) -> mock.Mock:
            self.assertNotIn("--headless", command)
            out = Path(command[command.index("--out") + 1])
            report = "rows = 3\nunpaired_views = 1\nlargest_camera_step = "
            worlds = "paired_worlds = 10\nzero_scale_worlds = 1\n"
            worlds += "sheared_worlds = 2\nflipped_worlds = 3\n"
            (out / "report.ini").write_text(report + next(steps) + "\n" + worlds)
            return mock.Mock(returncode=0, stdout="")

        output = io.StringIO()
        with (
            mock.patch.object(harness.subprocess, "run", side_effect=run),
            contextlib.redirect_stdout(output),
        ):
            harness.main([*argv, "--jobs", "1"])
        lines = output.getvalue().splitlines()
        self.assertIn("unpaired_views = 1  largest_camera_step = 1.5", lines[0])
        self.assertEqual(
            lines[-1],
            "2 cases, 0 failed, 2 unpaired views, largest camera step 4,"
            " 20 paired worlds (2 zero scale, 4 sheared, 6 flipped)",
        )

    def test_capture_rpy_stages_into_the_games_slot(self) -> None:
        program = self.dir / "th06native"
        program.touch()
        rpy = self.dir / "x.rpy"
        rpy.touch()
        argv = [
            "capture",
            "th06",
            str(self.dir / "c.othtc"),
            "--data",
            str(self.dir),
            "--rpy",
            str(rpy),
            "--headless",
            "--program",
            str(program),
        ]
        with mock.patch.object(harness.subprocess, "run") as run:
            run.side_effect = write_capture
            self.assertEqual(harness.main(argv), 0)
        command = run.call_args.args[0]
        self.assertEqual(command[1], "capture")
        self.assertEqual(Path(command[2]).name, "c.othtc")
        self.assertIn(f"{rpy}=replay/th6_01.rpy", command)
        self.assertIn("--headless", command)


if __name__ == "__main__":
    unittest.main()
