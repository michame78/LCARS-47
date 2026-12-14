#!/usr/bin/env python3
"""Runs the Python tests and, if a host C++ compiler exists, the C++ session test.
Usage: python ota_tools/run_tests.py   (exit 0 only if everything that ran passed;
the C++ part is reported as NOT RUN when no compiler is found)."""
import os
import shutil
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
rc = subprocess.call([sys.executable, os.path.join(here, "test_ota47.py")])
cxx = os.environ.get("CXX") or next((c for c in ("g++", "clang++", "c++") if shutil.which(c)), None)
if not cxx:
    print("C++ host test: NOT RUN (no g++/clang++ in PATH; set CXX)")
    sys.exit(rc)
with tempfile.TemporaryDirectory() as td:
    exe = os.path.join(td, "ota47_host_test.exe" if os.name == "nt" else "ota47_host_test")
    subprocess.check_call([cxx, "-std=c++17", "-Wall", "-Wextra", "-o", exe,
                           os.path.join(here, "ota47_host_test.cpp")])
    subprocess.check_call([sys.executable, os.path.join(here, "test_ota47.py"),
                           "--emit-fixtures", os.path.join(td, "fx")])
    rc |= subprocess.call([exe, os.path.join(td, "fx")])
sys.exit(rc)
