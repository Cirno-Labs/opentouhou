"""Tests of the othpatch that packaging puts into the game packages."""

import contextlib
import hashlib
import io
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))

from shared.othpatch_release import pinned_othpatch, unique_url


class PinnedOthpatchTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name)
        (self.root / "src/th06").mkdir(parents=True)
        (self.root / "src/th06/othpatch.txt").write_text("0.1.0\n")
        self.built = self.root / "built-othpatch"
        self.built.write_bytes(b"built")
        self.builds = 0

    def tearDown(self) -> None:
        self.dir.cleanup()

    def build(self) -> Path:
        self.builds += 1
        return self.built

    def write_index(self, programs: dict) -> None:
        (self.root / "releases.json").write_text(
            json.dumps({"format": 1, "programs": programs})
        )

    def release(self, data: bytes, digest: str | None = None) -> dict:
        (self.root / "othpatch-0.1.0-Linux").write_bytes(data)
        return {
            "othpatch": [
                {
                    "version": "0.1.0",
                    "files": {
                        "Linux": {
                            "name": "othpatch-0.1.0-Linux",
                            "url": (self.root / "othpatch-0.1.0-Linux").as_uri(),
                            "sha256": digest or hashlib.sha256(data).hexdigest(),
                        }
                    },
                }
            ]
        }

    def pinned(self, release: bool = False, url: str | None = None) -> tuple[Path, str]:
        env = {
            "RELEASE_INDEX_URL": url or (self.root / "releases.json").as_uri(),
            "OPENTOUHOU_RELEASE": "1" if release else "",
        }
        output = io.StringIO()
        with mock.patch.dict(os.environ, env), contextlib.redirect_stdout(output):
            path = pinned_othpatch("th06", "linux", self.build, self.root)
        return path, output.getvalue()

    def test_released_version_is_downloaded(self) -> None:
        self.write_index(self.release(b"released"))
        path, output = self.pinned()
        self.assertEqual(path.read_bytes(), b"released")
        self.assertEqual(self.builds, 0)
        self.assertIn("othpatch 0.1.0 from its release", output)

    def test_unreleased_version_takes_the_build_of_the_commit(self) -> None:
        self.write_index({})
        path, output = self.pinned()
        self.assertEqual(path, self.built)
        self.assertEqual(self.builds, 1)
        self.assertIn("othpatch of this commit", output)

    def test_release_build_needs_a_released_othpatch(self) -> None:
        self.write_index({})
        with self.assertRaises(SystemExit) as raised:
            self.pinned(release=True)
        self.assertIn("has no othpatch 0.1.0", str(raised.exception.code))
        self.assertEqual(self.builds, 0)

    def test_placeholder_index_takes_the_build_of_the_commit(self) -> None:
        with mock.patch("urllib.request.urlopen") as urlopen:
            path, output = self.pinned(url="https://opentouhou.invalid/releases.json")
        urlopen.assert_not_called()
        self.assertEqual(path, self.built)
        self.assertEqual(self.builds, 1)
        self.assertEqual(len(output.splitlines()), 1)
        self.assertIn("Warning", output)
        self.assertIn("othpatch of this commit", output)

    def test_unreachable_index_takes_the_build_of_the_commit(self) -> None:
        path, output = self.pinned()
        self.assertEqual(path, self.built)
        self.assertEqual(self.builds, 1)
        self.assertIn("Warning: Cannot read the release index", output)

    def test_index_without_a_host_takes_the_build_of_the_commit(self) -> None:
        path, output = self.pinned(url="/releases.json")
        self.assertEqual(path, self.built)
        self.assertIn("Warning", output)

    def test_release_build_needs_the_index(self) -> None:
        for url in ["https://opentouhou.invalid/releases.json", None]:
            with self.subTest(url=url), self.assertRaises(SystemExit) as raised:
                self.pinned(release=True, url=url)
            self.assertIn("needs the index", str(raised.exception.code))
        self.assertEqual(self.builds, 0)

    def test_invalid_index_fails(self) -> None:
        (self.root / "releases.json").write_text("[]")
        with self.assertRaises(SystemExit) as raised:
            self.pinned()
        self.assertIn("is not a release index", str(raised.exception.code))
        self.assertEqual(self.builds, 0)

    def test_release_without_the_platform_fails(self) -> None:
        programs = self.release(b"released")
        del programs["othpatch"][0]["files"]["Linux"]
        self.write_index(programs)
        with self.assertRaises(SystemExit) as raised:
            self.pinned()
        self.assertIn("has no othpatch-0.1.0-Linux", str(raised.exception.code))
        self.assertEqual(self.builds, 0)

    def test_wrong_digest_fails(self) -> None:
        self.write_index(self.release(b"released", "0" * 64))
        with self.assertRaises(SystemExit) as raised:
            self.pinned()
        self.assertIn("SHA-256", str(raised.exception.code))


class UniqueUrlTest(unittest.TestCase):
    def test_http_url_takes_the_digest(self) -> None:
        self.assertEqual(
            unique_url("https://dl.example/othpatch/1.1.0/othpatch", "ab" * 32),
            "https://dl.example/othpatch/1.1.0/othpatch?sha256=" + "ab" * 32,
        )

    def test_existing_query_is_kept(self) -> None:
        self.assertEqual(
            unique_url("https://dl.example/othpatch?a=1", "cd" * 32),
            "https://dl.example/othpatch?a=1&sha256=" + "cd" * 32,
        )

    def test_file_url_is_unchanged(self) -> None:
        self.assertEqual(
            unique_url("file:///tmp/othpatch", "ef" * 32), "file:///tmp/othpatch"
        )


if __name__ == "__main__":
    unittest.main()
