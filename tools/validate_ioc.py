"""Export CubeMX pin reservations using an expendable copy of the source IOC."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("app", nargs="?", type=Path,
                    default=Path("/Applications/STMicroelectronics/STM32CubeMX.app"),
                    help="path to the STM32CubeMX app bundle")
cube = parser.parse_args().app.expanduser().resolve() / "Contents/Resources/STM32CubeMX"
if not cube.is_file():
    parser.error(f"STM32CubeMX executable not found at {cube}")

build = ROOT / "build"
build.mkdir(exist_ok=True)
source = ROOT / "final_project.ioc"
before = hashlib.sha256(source.read_bytes()).hexdigest()
copy = build / "ioc_check_input.ioc"
shutil.copyfile(source, copy)
script = build / "validate_ioc.txt"
pinout = build / "ioc_pinout.csv"
pinout.unlink(missing_ok=True)
script.write_text(f'config load "{copy.as_posix()}"\ncsv pinout "{pinout.as_posix()}"\nexit\n', encoding="utf-8")
with (build / "ioc_validation.log").open("w", encoding="utf-8") as log:
    result = subprocess.run([str(cube), "-q", str(script)], cwd=cube.parent,
                            stdout=log, stderr=subprocess.STDOUT, timeout=120)
assert hashlib.sha256(source.read_bytes()).hexdigest() == before, "CubeMX modified the source IOC"
assert result.returncode == 0, "CubeMX failed; inspect build/ioc_validation.log"
messages = [line.strip() for line in (build / "ioc_validation.log").read_text(encoding="utf-8").splitlines()
            if "OptionalMessage_ERROR" in line]
unexpected = [line for line in messages if "(VP_RIF_VS_RIF1) cannot be retrieved for this MCU" not in line]
assert not unexpected, "Unexpected CubeMX import diagnostics: " + "\n".join(unexpected)
with pinout.open(newline="", encoding="utf-8-sig") as table:
    pins = {row["Name"]: row["Signal"] for row in csv.DictReader(table)}
for name in ("PA8", "PA9", "PA10", "PA11"):
    assert pins[name] == "GPIO_Output", name
assert pins["PA0"] == "GPIO_Analog"
assert pins["PC13"] == "GPIO_Input"
(build / "ioc_verification.json").write_text(json.dumps({
    "source_ioc_sha256": before, "source_unchanged": True,
    "pin_reservations": "PASS", "cubemx_optional_diagnostics": messages,
    "full_code_regeneration_tested": False
}, indent=2) + "\n", encoding="utf-8")
print("PASS: CubeMX pin reservations; source IOC unchanged")
for message in messages:
    print("CubeMX RC diagnostic:", message)
