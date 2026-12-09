#!/usr/bin/env python3
"""Run firmware Bluetooth policy/codec tests against shared Android fixtures."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main() -> int:
    root = Path(__file__).resolve().parents[1]
    compiler = shutil.which("g++")
    headers = root / ".pio/libdeps/plus2/ArduinoJson/src"
    if compiler is None or not (headers / "ArduinoJson.h").is_file():
        print("Install g++ and run pio run first to obtain the pinned ArduinoJson headers", file=sys.stderr)
        return 1
    with tempfile.TemporaryDirectory(prefix="helpermic-bluetooth-tests-") as temporary:
        executable = Path(temporary) / "bluetooth_protocol_test"
        subprocess.run([
            compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror", "-pedantic",
            "-I", str(root / "include"), "-isystem", str(headers),
            str(root / "tests/bluetooth_protocol_test.cpp"), "-o", str(executable),
        ], check=True, cwd=root)
        subprocess.run([
            str(executable), str(root / "android/app/src/test/resources/bluetooth"),
        ], check=True, cwd=root)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
