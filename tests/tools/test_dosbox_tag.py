"""Check that DOSBox-X image tags follow all build inputs."""

import importlib.machinery
import importlib.util
import tempfile
import unittest
from pathlib import Path

LOADER = importlib.machinery.SourceFileLoader(
    "dosbox_tag", str(Path(__file__).resolve().parents[2] / "tools/docker/dosbox_tag")
)
SPEC = importlib.util.spec_from_loader(LOADER.name, LOADER)
assert SPEC is not None
TAG = importlib.util.module_from_spec(SPEC)
LOADER.exec_module(TAG)


class DosboxTagTest(unittest.TestCase):
    def test_each_build_input_changes_the_tag(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            context = Path(directory)
            for name in TAG.INPUTS:
                (context / name).write_text(name)
            original = TAG.image_name(context, "cirno-labs")
            for name in TAG.INPUTS:
                with self.subTest(name=name):
                    (context / name).write_text(name + "changed")
                    self.assertNotEqual(TAG.image_name(context, "cirno-labs"), original)
                    (context / name).write_text(name)
            self.assertEqual(TAG.image_name(context, "cirno-labs"), original)

    def test_owner_names_choose_registry_or_local_images(self) -> None:
        context = Path(__file__).resolve().parents[2] / "replay/dosbox"
        self.assertTrue(
            TAG.image_name(context, "My-Fork").startswith("ghcr.io/my-fork/")
        )
        self.assertTrue(
            TAG.image_name(context, "not/a/namespace").startswith(
                "opentouhou-dosbox-x:"
            )
        )


if __name__ == "__main__":
    unittest.main()
