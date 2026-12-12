"""Regression tests for incremental Android/desktop shader builds."""
import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("build_shaders", ROOT / "tools/build_shaders.py")
SHADERS = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(SHADERS)


class ShaderBuildTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)
        self.src = self.write("sample.frag", 1000)
        self.spv = SHADERS.artifact_path(self.src, "spv")
        self.stamp = self.folder / "build-spv.stamp"

    def write(self, name, mtime):
        path = self.folder / name
        path.write_bytes(b"fixture")
        os.utime(path, (mtime, mtime))
        return path

    def run_main(self, formats="spv"):
        argv = ["build_shaders.py", "--shader-dir", str(self.folder),
                "--formats", formats, "--stamp", str(self.stamp)]
        with patch.object(sys, "argv", argv):
            return SHADERS.main()

    def test_fresh_prebuilt_artifacts_do_not_require_tools(self):
        self.write(self.spv.name, 2000)
        with patch.object(SHADERS, "find_tool", side_effect=AssertionError("unexpected tool lookup")):
            self.assertEqual(self.run_main(), 0)
        self.assertTrue(self.stamp.is_file())
        self.assertEqual(self.spv.stat().st_mtime, 2000)

    def test_newer_include_invalidates_artifacts(self):
        self.write(self.spv.name, 2000)
        self.write("shared.glsl", 3000)
        with patch.object(SHADERS, "find_tool", return_value="compiler"), \
             patch.object(SHADERS, "compile_glsl_to_spv") as compile_spv:
            self.assertEqual(self.run_main(), 0)
            compile_spv.assert_called_once_with("compiler", self.src, self.spv)

    def test_only_stale_source_is_rebuilt(self):
        self.write("other.vert", 1000)
        self.write("other.vert.spv", 2000)
        with patch.object(SHADERS, "find_tool", return_value="compiler"), \
             patch.object(SHADERS, "compile_glsl_to_spv") as compile_spv:
            self.assertEqual(self.run_main(), 0)
            compile_spv.assert_called_once_with("compiler", self.src, self.spv)

    def test_missing_tool_fails_without_stamp(self):
        with patch.object(SHADERS, "find_tool", side_effect=FileNotFoundError("missing")):
            self.assertEqual(self.run_main(), 3)
        self.assertFalse(self.stamp.exists())

    def test_failed_compile_does_not_write_stamp(self):
        with patch.object(SHADERS, "find_tool", return_value="compiler"), \
             patch.object(SHADERS, "compile_glsl_to_spv",
                          side_effect=subprocess.CalledProcessError(1, ["compiler"])):
            self.assertEqual(self.run_main(), 4)
        self.assertFalse(self.stamp.exists())

    def test_secondary_formats_depend_on_spirv(self):
        self.write(self.spv.name, 2000)
        self.write("sample.frag.dxil", 1000)
        self.write("sample.frag.msl", 3000)
        self.assertTrue(SHADERS.needs_rebuild(self.src, {"spv", "dxil", "msl"}, 0))
        self.write("sample.frag.dxil", 3000)
        self.assertFalse(SHADERS.needs_rebuild(self.src, {"spv", "dxil", "msl"}, 0))


if __name__ == "__main__":
    unittest.main()
