#!/usr/bin/env python3
"""Flash a merged image while preserving saved settings (the NVS partition).

Usage: tools/flash.py [image] [port]
"""
import pathlib
import subprocess
import sys
import tempfile

NVS_START, NVS_END = 0x9000, 0xE000

image = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "artifacts/stage4f-merged.bin")
port = sys.argv[2] if len(sys.argv) > 2 else "/dev/ttyACM0"
data = image.read_bytes()
with tempfile.TemporaryDirectory() as directory:
    low = pathlib.Path(directory, "low.bin")
    high = pathlib.Path(directory, "high.bin")
    low.write_bytes(data[:NVS_START])
    high.write_bytes(data[NVS_END:])
    sys.exit(subprocess.call(
        ["esptool.py", "--chip", "esp32s3", "--port", port, "--baud", "921600",
         "write_flash", "0x0", str(low), hex(NVS_END), str(high)]))
