#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

mkdir -p build/tests
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -IApp/Inc \
    tests/test_voltage_pi.c App/Src/voltage_pi.c -lm -o build/tests/test_voltage_pi
./build/tests/test_voltage_pi
"${PYTHON3:-/usr/bin/python3}" tools/check_builds.py
