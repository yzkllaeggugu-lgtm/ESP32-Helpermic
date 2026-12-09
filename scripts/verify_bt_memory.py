#!/usr/bin/env python3
"""Check that the final ESP32 firmware keeps Bluetooth controller memory."""
from pathlib import Path
import os
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
pio = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
nm = pio / "packages" / "toolchain-xtensa-esp32" / "bin" / "xtensa-esp32-elf-nm"
elf = root / ".pio" / "build" / "plus2" / "firmware.elf"
if not nm.is_file() or not elf.is_file():
    sys.exit(f"Missing toolchain or firmware ELF: {nm} / {elf}")
result = subprocess.run([str(nm), "--defined-only", str(elf)],
                        text=True, capture_output=True, check=True)
symbols = [parts[1] for line in result.stdout.splitlines()
           if (parts := line.split()) and len(parts) == 3 and parts[2] == "btInUse"]
if symbols != ["T"]:
    sys.exit(f"Expected one strong text symbol btInUse (T); got {symbols!r}")
print("PASS: firmware overrides Arduino weak btInUse; BT memory retained.")
