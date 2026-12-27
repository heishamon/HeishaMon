"""Compile and run the exposed (!) rules globals helper tests on the host."""

from pathlib import Path
import os
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
OUT = HERE / "build"
OUT.mkdir(parents=True, exist_ok=True)

# macOS ships a g++ stub without the command line tools, so clang++ comes first
compiler = os.environ.get("CXX") or shutil.which("clang++") or shutil.which("g++")
if not compiler:
    raise SystemExit("clang++ or g++ is required")
executable = OUT / "test_exposed"
subprocess.run([compiler, "-std=c++17", "-Wall", str(HERE / "test_exposed.cpp"),
                str(ROOT / "HeishaMon/src/common/exposed.cpp"), str(ROOT / "HeishaMon/src/common/number.cpp"),
                str(ROOT / "HeishaMon/src/common/uint32float.cpp"), "-o", str(executable)], check=True)
subprocess.run([str(executable)], check=True)
