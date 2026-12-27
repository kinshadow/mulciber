#!/usr/bin/env python3
"""Builds and tests the core without each mesh operation in turn (MO3), then with all again.

Usage: leave_out_each.py BUILD_FOLDER. Tests that need the missing one skip themselves.
"""

import pathlib
import re
import subprocess
import sys

build = pathlib.Path(sys.argv[1])
TARGET = "mulciber_core_tests"
cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
operations = re.search(r"^MULCIBER_MESH_OPERATIONS:STRING=(.+)$", cache, re.M).group(1).split(";")
if len(operations) < 2:
    sys.exit("This build has fewer than two operations.")


def make(names):
    """Whether it builds with only these."""
    for command in (["cmake", "-B", build, f"-DMULCIBER_MESH_OPERATIONS={';'.join(names)}"],
                    ["cmake", "--build", build, "--target", TARGET]):
        done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if done.returncode != 0:
            print(done.stdout[-5000:])
            return False
    return True


failed = []
try:
    for left_out in operations:
        works = make([name for name in operations if name != left_out])
        if works:
            tests = subprocess.run([build / "tests" / TARGET, "--gtest_brief=1"],
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            works = tests.returncode == 0
            if not works:
                print(tests.stdout[-5000:])
        print(f"without {left_out}: {'works' if works else 'FAILED'}", flush=True)
        if not works:
            failed.append(left_out)
finally:
    if not make(operations):
        failed.append("nothing")
sys.exit(1 if failed else 0)
