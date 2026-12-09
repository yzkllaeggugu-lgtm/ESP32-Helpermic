#!/usr/bin/env python3
"""Compile and run the firmware Wi-Fi policy regression tests on the host."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main() -> int:
    compiler = shutil.which("g++")
    if compiler is None:
        print("g++ is required to run the Wi-Fi regression tests", file=sys.stderr)
        return 1

    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(prefix="helpermic-wifi-tests-") as temporary:
        executable = Path(temporary) / "wifi_connection_test"
        subprocess.run(
            [
                compiler,
                "-std=c++11",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-pedantic",
                "-I",
                str(root / "include"),
                str(root / "tests" / "wifi_connection_test.cpp"),
                "-o",
                str(executable),
            ],
            check=True,
            cwd=root,
        )
        subprocess.run([str(executable)], check=True, cwd=root)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
