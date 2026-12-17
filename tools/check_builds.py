"""Inspect linked firmware, not just compiler exit status. No board is required."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
MODES = ("FIXED_DUTY", "SINGLE_VOLTAGE_PI", "DUAL_VOLTAGE_PI")


def inspect(mode):
    folder = ROOT / "build" / mode
    cache = folder / "CMakeCache.txt"
    if not cache.is_file():
        raise SystemExit(f"Build {mode} first with ./build.sh {mode}")
    nm = next((line.partition("=")[2] for line in cache.read_text(encoding="utf-8").splitlines()
               if line.startswith("CMAKE_NM:FILEPATH=")), None)
    if not nm or not Path(nm).is_file():
        raise SystemExit(f"Arm nm is missing from {cache}. Reconfigure {mode} with an Arm GNU toolchain.")
    elf = folder / "final_project.elf"
    if not elf.is_file() or not (folder / "final_project.bin").is_file():
        raise SystemExit(f"Build {mode} first with ./build.sh {mode}")
    raw = (folder / "final_project.bin").read_bytes()
    sp, reset = struct.unpack_from("<II", raw)
    assert sp == 0x20018000, hex(sp)
    assert reset & 1 and 0x08000000 <= reset < 0x08080000, hex(reset)
    symbols = subprocess.check_output([nm, str(elf)], text=True)
    strong_symbols = {line.split()[-1] for line in symbols.splitlines()
                      if len(line.split()) == 3 and line.split()[1] in ("T", "t")}
    assert {"Control_Init", "Control_Start", "Control_Stop", "SysTick_Handler"} <= strong_symbols
    if mode == "FIXED_DUTY":
        assert "VoltagePI_Step" not in strong_symbols
        assert "HAL_ADC_Init" not in strong_symbols
        assert "ADC1_2_IRQHandler" not in strong_symbols
    else:
        assert {"VoltagePI_Step", "HAL_ADC_Init", "ADC1_2_IRQHandler"} <= strong_symbols
        adc_irq, = struct.unpack_from("<I", raw, 4 * (16 + 18))
        irq_line = next(line for line in symbols.splitlines() if line.endswith(" T ADC1_2_IRQHandler"))
        assert adc_irq == (int(irq_line.split()[0], 16) | 1)
    return {"mode": mode, "binary_bytes": len(raw),
            "elf_sha256": hashlib.sha256(elf.read_bytes()).hexdigest(),
            "vector_table": "PASS", "mode_symbols": "PASS"}


if __name__ == "__main__":
    results = [inspect(mode) for mode in MODES]
    output = ROOT / "build" / "verification.json"
    output.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    for result in results:
        print(result["mode"], result["binary_bytes"], "bytes: PASS")
