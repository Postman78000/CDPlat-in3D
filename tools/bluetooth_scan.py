#!/usr/bin/env python3
import argparse
import re
import subprocess
import sys
from typing import List, Tuple

DEVICE_RE = re.compile(r"^Device\s+([0-9A-F:]{17})\s+(.+)$")


def run(cmd: List[str], timeout: int) -> str:
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=timeout)
    return result.stdout


def parse_devices(output: str) -> List[Tuple[str, str]]:
    devices = []
    for line in output.splitlines():
        match = DEVICE_RE.match(line.strip())
        if match:
            devices.append((match.group(1), match.group(2)))
    return devices


def main() -> int:
    parser = argparse.ArgumentParser(description="Scan for nearby Bluetooth devices using bluetoothctl.")
    parser.add_argument("--timeout", type=int, default=8, help="Scan duration in seconds (default: 8)")
    args = parser.parse_args()

    # Ensure bluetoothctl is available
    try:
        run(["bluetoothctl", "--version"], timeout=3)
    except (subprocess.TimeoutExpired, FileNotFoundError):
        print("bluetoothctl is not available. Install bluez first.")
        return 1

    # Run a short scan and list devices
    cmd = ["bluetoothctl"]
    try:
        output = run(cmd + ["scan", "on"], timeout=args.timeout)
    except subprocess.TimeoutExpired:
        # Expected when timeout hits during scan
        output = ""

    # Stop scan and list devices
    try:
        output += run(cmd + ["scan", "off"], timeout=3)
        output += run(cmd + ["devices"], timeout=3)
    except subprocess.TimeoutExpired:
        pass

    devices = parse_devices(output)
    if not devices:
        print("No devices found.")
        return 0

    print("Found devices:")
    for addr, name in devices:
        print(f"- {addr}  {name}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
