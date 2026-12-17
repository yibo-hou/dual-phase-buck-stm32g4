#!/bin/sh
set -eu
cd "$(dirname "$0")"

usage() {
    echo "Usage: $0 [duty] [freq_kHz] [--no-flash]" >&2
    echo "  duty: fraction (0.03..0.75) or percentage (3%..75% or 3..75), default 0.10 (10%)" >&2
    echo "  freq_kHz: 100 (default), 80, or 50" >&2
    echo "Examples:" >&2
    echo "  $0               # 10.0% duty, 100 kHz dual-phase open-loop (build + flash)" >&2
    echo "  $0 0.20          # 20.0% duty, 100 kHz dual-phase open-loop (build + flash)" >&2
    echo "  $0 35%           # 35.0% duty, 100 kHz dual-phase open-loop (build + flash)" >&2
    echo "  $0 40 100        # 40.0% duty, 100 kHz dual-phase open-loop (build + flash)" >&2
    echo "  $0 0.25 50       # 25.0% duty,  50 kHz dual-phase open-loop (build + flash)" >&2
    echo "  $0 0.20 --no-flash  # build only without flashing" >&2
    exit 2
}

NO_FLASH=0
DUTY_ARG=""
FREQ_KHZ=""

for arg in "$@"; do
    case "$arg" in
        -h|--help) usage ;;
        --no-flash) NO_FLASH=1 ;;
        *)
            if [ -z "$DUTY_ARG" ]; then
                DUTY_ARG="$arg"
            elif [ -z "$FREQ_KHZ" ]; then
                FREQ_KHZ="$arg"
            else
                usage
            fi
            ;;
    esac
done

DUTY_ARG="${DUTY_ARG:-0.10}"
FREQ_KHZ="${FREQ_KHZ:-100}"

case "$FREQ_KHZ" in
    100) PRESET="DUAL_FIXED_DUTY_100KHZ"; MIN_DUTY="0.030" ;;
    80)  PRESET="DUAL_FIXED_DUTY_80KHZ";  MIN_DUTY="0.030" ;;
    50)  PRESET="DUAL_FIXED_DUTY";        MIN_DUTY="0.020" ;;
    *)
        echo "Error: freq_kHz must be 100, 80, or 50 (got '$FREQ_KHZ')" >&2
        exit 2
        ;;
esac

PARSED="$(/usr/bin/python3 - "$DUTY_ARG" "$MIN_DUTY" <<'PY'
import sys

raw = sys.argv[1].strip()
d_min = float(sys.argv[2])
d_max = 0.750

is_pct = raw.endswith("%")
num_str = raw[:-1].strip() if is_pct else raw
try:
    val = float(num_str)
except ValueError:
    sys.exit(f"Error: duty must be a number or percentage (got '{raw}')")

if is_pct:
    duty = val / 100.0
elif val > 1.0:
    duty = val / 100.0
else:
    duty = val

if not (d_min <= duty <= d_max):
    sys.exit(
        f"Error: duty {duty:.4f} ({duty*100:.2f}%) is outside allowed range "
        f"[{d_min:.3f}, {d_max:.3f}] ([{d_min*100:.1f}%, {d_max*100:.1f}%])"
    )

print(f"{duty:.4f} {duty*100:.2f}")
PY
)"

FORMATTED_DUTY="$(printf '%s\n' "$PARSED" | awk '{print $1}')"
PCT_DUTY="$(printf '%s\n' "$PARSED" | awk '{print $2}')"

echo "==> Configuring & building $PRESET (Open-Loop Dual-Phase 180-deg, Duty = ${FORMATTED_DUTY} [${PCT_DUTY}%], fsw = ${FREQ_KHZ} kHz)..."
cmake --preset "$PRESET" \
    -DCONTROL_FIXED_DUTY="$FORMATTED_DUTY"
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

echo "==> Done! Flashed ${FREQ_KHZ} kHz dual-phase OPEN-LOOP @ ${PCT_DUTY}% duty. Press B1 to start."
echo "    Note: Open-loop mode has NO OVP trip (PA0 ADC is monitor-only). Verify Vin * ${FORMATTED_DUTY} before starting."
