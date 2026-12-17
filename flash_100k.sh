#!/bin/sh
set -eu
cd "$(dirname "$0")"

usage() {
    echo "Usage: $0 [voltage_V] [freq_kHz] [--no-flash]" >&2
    echo "Examples:" >&2
    echo "  $0             # 2.000 V, 100 kHz dual-phase PI (build + flash)" >&2
    echo "  $0 1.0         # 1.000 V, 100 kHz dual-phase PI (build + flash)" >&2
    echo "  $0 1.5         # 1.500 V, 100 kHz dual-phase PI (build + flash)" >&2
    echo "  $0 2.0 80      # 2.000 V,  80 kHz dual-phase PI (build + flash)" >&2
    echo "  $0 2.0 50      # 2.000 V,  50 kHz dual-phase PI (build + flash)" >&2
    echo "  KP=0.002 KI=0.3 $0 2.0 80  # optional custom Kp/Ki" >&2
    exit 2
}

NO_FLASH=0
TARGET_V=""
FREQ_KHZ=""

for arg in "$@"; do
    case "$arg" in
        -h|--help) usage ;;
        --no-flash) NO_FLASH=1 ;;
        *)
            if [ -z "$TARGET_V" ]; then
                TARGET_V="$arg"
            elif [ -z "$FREQ_KHZ" ]; then
                FREQ_KHZ="$arg"
            else
                usage
            fi
            ;;
    esac
done

TARGET_V="${TARGET_V:-2.0}"
FREQ_KHZ="${FREQ_KHZ:-100}"
KP_VAL="${KP:-0.001}"
KI_VAL="${KI:-0.120}"

FORMATTED_V="$(/usr/bin/python3 - "$TARGET_V" <<'PY'
import sys
try:
    v = float(sys.argv[1])
except ValueError:
    sys.exit("Error: voltage must be a number (e.g. 1.0, 1.5, 2.0)")
if not (0.5 <= v <= 2.5):
    sys.exit(f"Error: voltage {v} V is outside safe range [0.50, 2.50] V (OVP is 2.80 V)")
print(f"{v:.3f}")
PY
)"

FORMATTED_KP="$(/usr/bin/python3 - "$KP_VAL" <<'PY'
import sys
try:
    v = float(sys.argv[1])
except ValueError:
    sys.exit("Error: KP must be a number")
if not (0.0 <= v <= 0.1):
    sys.exit(f"Error: KP={v} outside safe range [0.0, 0.1]")
print(f"{v:.6f}")
PY
)"

FORMATTED_KI="$(/usr/bin/python3 - "$KI_VAL" <<'PY'
import sys
try:
    v = float(sys.argv[1])
except ValueError:
    sys.exit("Error: KI must be a number")
if not (0.0 <= v <= 10.0):
    sys.exit(f"Error: KI={v} outside safe range [0.0, 10.0]")
print(f"{v:.6f}")
PY
)"

case "$FREQ_KHZ" in
    100) PRESET="DUAL_VOLTAGE_PI_100KHZ" ;;
    80)  PRESET="DUAL_VOLTAGE_PI_80KHZ" ;;
    50)  PRESET="DUAL_VOLTAGE_PI" ;;
    *)
        echo "Error: freq_kHz must be 100, 80, or 50 (got '$FREQ_KHZ')" >&2
        exit 2
        ;;
esac

echo "==> Configuring & building $PRESET (Vout = ${FORMATTED_V} V, fsw = ${FREQ_KHZ} kHz, Kp = ${FORMATTED_KP}, Ki = ${FORMATTED_KI})..."
cmake --preset "$PRESET" \
    -DCONTROL_TARGET_V="$FORMATTED_V" \
    -DCONTROL_DUAL_KP="$FORMATTED_KP" \
    -DCONTROL_DUAL_KI="$FORMATTED_KI"
cmake --build --preset "$PRESET"

HEX="build/${PRESET}/final_project.hex"
if [ "$NO_FLASH" -eq 1 ]; then
    echo "==> Build complete (--no-flash): $HEX"
    exit 0
fi

echo "==> Flashing $HEX to NUCLEO-G474RE..."
openocd -f board/st_nucleo_g4.cfg \
    -c 'reset_config srst_only srst_nogate connect_assert_srst' \
    -c "program ${HEX} verify reset exit"

echo "==> Done! Flashed ${FREQ_KHZ} kHz dual-phase PI @ ${FORMATTED_V} V. Press B1 to start."
