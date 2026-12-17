"""Restore pinned HAL and CMSIS sources into this workspace (Python stdlib only)."""
import hashlib
from pathlib import Path
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PACKAGES = [
    ("cmsis-device-g4", "https://github.com/STMicroelectronics/cmsis-device-g4/archive/refs/tags/v1.2.5.zip",
     "d62c8d66d752b5bdac011e1fd733979ad63afdba1302af5cf2e109c10e8e5377", "Drivers"),
    ("stm32g4xx-hal-driver", "https://github.com/STMicroelectronics/stm32g4xx-hal-driver/archive/refs/tags/v1.2.7.zip",
     "07acc145eb11ab7582341eeaed4e84d2ebb900f503344d12529942d73f96b3a4", "Drivers"),
    ("CMSIS_5", "https://github.com/ARM-software/CMSIS_5/archive/refs/tags/5.9.0.zip",
     "3d4bfaf8783c633149510d098630a9d2f273dc090ea5e807103cc9b7acbb6708", "Drivers"),
]


def restore(name, url, digest, destination):
    archive = ROOT / "tools" / (name + ".zip")
    if not archive.exists():
        print("Downloading", name, flush=True)
        with urllib.request.urlopen(url, timeout=60) as response, archive.open("wb") as output:
            while chunk := response.read(1024 * 1024):
                output.write(chunk)
    with archive.open("rb") as source:
        checksum = hashlib.sha256()
        while chunk := source.read(1024 * 1024):
            checksum.update(chunk)
    if checksum.hexdigest() != digest:
        raise ValueError(f"Checksum mismatch: {archive}")
    target = (ROOT / destination).resolve()
    with zipfile.ZipFile(archive) as package:
        for member in package.infolist():
            relative = member.filename.split("/", 1)[-1]
            if name == "CMSIS_5" and not (relative.startswith("CMSIS/Core/Include/") or relative in ("LICENSE.txt", "README.md")):
                continue
            path = (target / member.filename).resolve()
            if not path.is_relative_to(target):
                raise ValueError(f"Unsafe archive path: {member.filename}")
            package.extract(member, target)
    print("Verified and restored", name, flush=True)


if __name__ == "__main__":
    for package in PACKAGES:
        restore(*package)
