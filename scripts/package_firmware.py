#!/usr/bin/env python3
"""Package the built firmware, including a complete image flashed at offset 0."""
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
version_match = re.search(r'constexpr char VERSION\[\] = "(\d+\.\d+\.\d+)";', (ROOT / "src/main.cpp").read_text(encoding="utf-8"))
if not version_match:
    raise SystemExit("Firmware VERSION was not found in src/main.cpp")
VERSION = version_match.group(1)
BUILD = ROOT / ".pio/build/plus2"
PIO = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
OUT = ROOT / "dist/firmware"
OUT.mkdir(parents=True, exist_ok=True)
APP = OUT / f"HelperMic-{VERSION}.bin"
FULL = OUT / f"HelperMic-{VERSION}-full.bin"
shutil.copy2(BUILD / "firmware.bin", APP)
esptool = PIO / "packages/tool-esptoolpy/esptool.py"
boot_app = PIO / "packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
subprocess.run([
    sys.executable, str(esptool), "--chip", "esp32", "merge_bin",
    "-o", str(FULL), "--flash_mode", "dio", "--flash_freq", "40m", "--flash_size", "8MB",
    "0x1000", str(BUILD / "bootloader.bin"), "0x8000", str(BUILD / "partitions.bin"),
    "0xe000", str(boot_app), "0x10000", str(APP),
], check=True)
full = FULL.read_bytes()
app = APP.read_bytes()
assert app[0] == 0xE9, "Invalid ESP32 application image"
assert full[0x10000:0x10000 + len(app)] == app, "Merged image has wrong application offset"
assert full[0x1000] == 0xE9, "Missing ESP32 bootloader"
(OUT / "SHA256SUMS.txt").write_text("".join(
    f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n" for path in [APP, FULL]
), encoding="utf-8")
(OUT / "FLASH.txt").write_text(
    f"HelperMic {VERSION} — M5StickC PLUS2\n\n"
    f"HelperMic-{VERSION}-full.bin: complete image; flash at 0x0000.\n"
    f"HelperMic-{VERSION}.bin: application only; flash at 0x10000, keep existing huge_app partition table.\n"
    "The complete image overwrites the NVS area: pair the stick again after flashing it.\n"
    "For an application-only update, leave erase-all OFF to preserve settings and pairing.\n"
    "Hold B for 2.5 seconds for Bluetooth pairing; compare the six-digit codes on both devices.\n"
    "Bluetooth numeric comparison: M5 accepts, B rejects. Compare the code on both devices.\n"
    "Use HelperMic Android 0.6.2 over Bluetooth. Wi-Fi setup and direct API mode were removed from firmware 0.6.1.\n",
    encoding="utf-8",
)
print(f"Application: {len(app):,} bytes; complete flash: {len(full):,} bytes")
