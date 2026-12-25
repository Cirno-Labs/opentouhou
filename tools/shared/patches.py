"""Folders of thcrap patches, as the harness and compare_retail read them.

A patches folder holds each patch as <root>/<repo>/<patch>/ with a
patch.js. Several folders are joined with os.pathsep, as in PATH, and
each patch id comes whole from the first folder that has it: files are
never merged across folders, which is the mod stack's job.
"""

import os
from pathlib import Path


def patch_roots(text: str) -> list[Path]:
    """Returns the patches folders of text, joined with os.pathsep."""
    return [Path(root) for root in text.split(os.pathsep) if root]


def patch_dirs(roots: list[Path]) -> dict[str, Path]:
    """Returns the folder of each patch, by id <repo>/<patch>, in the first
    of roots that has one."""
    dirs: dict[str, Path] = {}
    for root in roots:
        for patch_js in root.glob("*/*/patch.js"):
            patch_id = f"{patch_js.parent.parent.name}/{patch_js.parent.name}"
            dirs.setdefault(patch_id, patch_js.parent)
    return dirs
