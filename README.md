# 100 kHz Dual-Phase Interleaved Synchronous Buck Converter (STM32G474RE)

**University of Illinois Urbana-Champaign — ECE 469 Power Electronics Laboratory Final Project**  
**Authors:** Yibo Hou & Colin Awe

A bare-metal digitally controlled **100 kHz dual-phase 180°-interleaved synchronous buck converter** built on two upgraded ECE 469 Half-Bridge V7 ("Red Board") power stages and an **STM32G474RE (NUCLEO-G474RE)** microcontroller. The repository contains the complete STM32 firmware, host unit tests, Python RK4 switching & closed-loop simulation scripts, IEEE-format final report, and bench oscilloscope captures.

<p align="center">
  <img src="docs/images/fig_schematic.png" alt="Dual-Phase Interleaved Synchronous Buck Schematic" width="88%">
</p>

---

## Specifications & Measured Performance

| Parameter | Target Specification | Measured Prototype Result |
|---|---|---|
| Input Voltage ($V_{\mathrm{in}}$) | $5\text{–}12\;\mathrm{V}$ | $4.86\text{–}12.17\;\mathrm{V}$ verified |
| Output Voltage ($V_{\mathrm{out}}$) | $1\text{–}2\;\mathrm{V}$ | $1.0\;\mathrm{V}$ and $2.0\;\mathrm{V}$ closed-loop setpoints |
| Output Load Current ($I_{\mathrm{out}}$) | $5\text{–}10\;\mathrm{A}$ | $5.0,\;7.5,\;10.0\;\mathrm{A}$ continuous |
| Peak-to-Peak Switching Ripple ($\Delta V_{\mathrm{out,pp}}$) | $\le \pm 0.02\;\mathrm{V}$ ($40\;\mathrm{mV}_{\mathrm{pp}}$) | **$\le 40.0\;\mathrm{mV}_{\mathrm{pp}}$ across all 8 boundary corners (8/8 PASS)** |
| Switching Frequency ($f_{\mathrm{sw}}$) | Designer choice | $100\;\mathrm{kHz}$ per phase ($200\;\mathrm{kHz}$ effective output ripple) |
| Peak Power-Stage Efficiency ($\eta_{\max}$) | Maximize | **$81.45\%$** ($4.99\;\mathrm{V} \to 1.95\;\mathrm{V},\;5.0\;\mathrm{A}$) |

<p align="center">
  <img src="docs/images/fig_efficiency.png" alt="Measured Efficiency vs Calibrated Loss Model" width="88%">
</p>

---

## Hardware Architecture

| Subsystem | Component / Configuration | Key Parameters |
|---|---|---|
| Power Stages | $2\times$ ECE 469 Half-Bridge V7 ("Red Board") | Paralleled half-bridges, $3.3\;\mathrm{m}\Omega$ shunts |
| Power MOSFETs ($4\times$) | Infineon **IRLB3813** (upgraded from IRFI1310N) | $30\;\mathrm{V}$, $260\;\mathrm{A}$, $R_{\mathrm{DS(on)}} = 1.60\;\mathrm{m}\Omega$ typ. ($<0.10\;\mathrm{W}$ total conduction at $10\;\mathrm{A}$) |
| Gate Drivers ($2\times$) | Infineon **IR2181** | $1.9/2.3\;\mathrm{A}$ sink/source, $12\;\mathrm{V}$ $V_{\mathrm{CC}}$, $0.1\;\mu\mathrm{F}$ bootstrap |
| Custom Inductors ($2\times$) | **Micrometals T225-26B** iron-powder toroids | 44 turns, 18 AWG, $L_0 \approx 310\;\mu\mathrm{H}$ ($256\;\mu\mathrm{H}$ / $82.6\%\,\mu_0$ at $5\;\mathrm{A}$), $\mathrm{DCR} \approx 85\;\mathrm{m}\Omega$ |
| Output / Input Capacitors | $6\times 220\;\mu\mathrm{F}$ electrolytic $+ 6\times 10\;\mu\mathrm{F}$ X7R / $12\times 10\;\mu\mathrm{F}$ | $C_{\mathrm{out}} = 1380\;\mu\mathrm{F}$ ($f_0 \approx 379\;\mathrm{Hz}$) / $C_{\mathrm{in}} = 120\;\mu\mathrm{F}$ ($100\;\mathrm{V}$) |
| Controller | **STM32G474RE** (NUCLEO-G474RE) | $170\;\mathrm{MHz}$ Cortex-M4F, HRTIM1 ($2.72\;\mathrm{GHz}$ eq.), 12-bit ADC1 |

---

## Digital Control & Firmware Architecture

The bare-metal firmware (`App/`) supports four build modes (`FIXED_DUTY`, `SINGLE_VOLTAGE_PI`, `DUAL_VOLTAGE_PI`, `DUAL_FIXED_DUTY`) across $50$, $80$, and $100\;\mathrm{kHz}$ switching frequencies:

- **Hardware 180° Interleaving with $D > 50\%$ Support:** HRTIM1 Master, Timer A, and Timer B run at $2.72\;\mathrm{GHz}$ equivalent resolution ($\mathrm{PER} = 27{,}200$ at $100\;\mathrm{kHz}$). Timer A resets on `MASTER_PER` ($0^\circ$) and Timer B resets on `MASTER_CMP1 = PER/2` ($180^\circ$). Independent per-timer `ResetUpdate` preloading prevents mid-pulse Phase-B glitches up to `CONTROL_DUTY_MAX = 75%`.
- **Hardware Dead Time:** Independent $\times 8$ dead-time clock ($1.36\;\mathrm{GHz}$) inserts symmetric **$200\;\mathrm{ns}$** (`272` ticks) positive dead time on all complementary pairs.
- **Quiet-Window Midpoint ADC Sampling:** ADC1 ($42.5\;\mathrm{MHz}$, 12-bit, direct 1:1 on `PA0`) is hardware-triggered by `MASTER_CMP3` at the widest quiet window between switching edges with $22\%/28\%$ duty hysteresis, followed by a two-stage IIR filter ($\alpha = 1/32$).
- **Dominant-Pole Voltage PI & Protection:** Conditional anti-windup PI ($K_p = 0.001\;\mathrm{duty/V}$, $K_i = 0.120\;\mathrm{duty/(V\cdot s)}$), $100\;\mathrm{ms}$ soft start, single-cycle software OVP ($V_{\mathrm{out}} \ge 2.80\;\mathrm{V}$), open-feedback detection, and safe startup (all PWM pins held low until `B1` is pressed).

### NUCLEO-G474RE Pinout

| Function | MCU Pin | Peripheral / Mode | Board Header |
|---|---|---|---|
| Phase A High-Side PWM | `PA8` | `AF13 / HRTIM1_CHA1` | `CN10-23` (Arduino D7) |
| Phase A Low-Side PWM | `PA9` | `AF13 / HRTIM1_CHA2` | `CN10-21` (Arduino D8) |
| Phase B High-Side PWM | `PA10` | `AF13 / HRTIM1_CHB1` | `CN10-33` (Arduino D2) |
| Phase B Low-Side PWM | `PA11` | `AF13 / HRTIM1_CHB2` | `CN10-14` (Morpho) |
| Output Voltage Sense (1:1) | `PA0` | `Analog / ADC1_IN1` | `CN7-28` (Arduino A0) |
| Start / Stop Button (`B1`) | `PC13` | `GPIO Input` | Onboard User Button |
| Run Status LED (`LD2`) | `PA5` | `GPIO Output` | Onboard Green LED |

---

## Quick Start: Build, Test & Flash

### Prerequisites (macOS / Linux)
- **CMake** $\ge 3.22$ and **Ninja**
- **Arm GNU Toolchain** (`arm-none-eabi-gcc`, e.g., 13.3.Rel1 on PATH or in `/Applications/ArmGNUToolchain/13.3.rel1/arm-none-eabi/bin`)
- **OpenOCD** (`brew install openocd`) for flashing via ST-LINK
- **Python 3.9+** (for host verification scripts and simulation plots)

### Build & Run Host Tests

```sh
./build.sh                       # Build default FIXED_DUTY preset
./build.sh DUAL_VOLTAGE_PI       # Build 50 kHz dual-phase PI preset
./build.sh ALL                   # Build core presets
./tools/test.sh                  # Run host PI unit tests & ELF/symbol checks
```

### Build & Flash 100 kHz Dual-Phase Closed-Loop PI

```sh
./flash_100k.sh                  # 2.000 V, 100 kHz dual-phase PI (build + flash)
./flash_100k.sh 1.0              # 1.000 V, 100 kHz dual-phase PI (build + flash)
./flash_100k.sh 2.0 80           # 2.000 V,  80 kHz dual-phase PI (build + flash)
./flash_100k.sh 2.0 100 --no-flash   # Build only without flashing
```

### Build & Flash 100 kHz Dual-Phase Open-Loop (Fixed Duty)

```sh
./flash_openloop.sh 0.20         # 20.0% duty, 100 kHz dual-phase open-loop
./flash_openloop.sh 35%          # 35.0% duty, 100 kHz dual-phase open-loop
./flash_openloop.sh 0.25 100 --no-flash  # Build only without flashing
```

> **Safety Note:** After reset, all four PWM outputs (`PA8`–`PA11`) remain low (`CONTROL_IDLE`). Press **B1** to start/stop output. Open-loop mode does not trip software OVP; verify $V_{\mathrm{in}} \cdot D$ before enabling power.

---

## Repository Structure

```text
.
├── App/                         # Application firmware (HRTIM1, ADC1, PI, state machine)
│   ├── Inc/control_config.h     # Centralized timing, PI, and protection parameters
│   ├── Src/power_control.c      # HRTIM1 180° interleaving, ADC ISR, fault protection
│   └── Src/voltage_pi.c         # Discrete-time PI controller with anti-windup
├── Core/                        # STM32CubeMX-generated startup, clocks, and IRQ hooks
├── Drivers/                     # Pinned STM32G4xx HAL and CMSIS drivers
├── cmake/                       # Arm GCC toolchain CMake configuration
├── tests/                       # Host-side C unit tests for the PI controller
├── tools/                       # Build verification, test runner, and .ioc validation scripts
├── docs/                        # Build/flash validation records and README figures
├── REPORT/
│   ├── ECE469_Final_Project_Report.pdf   # Final IEEE-format report (7-page body + Appendix A)
│   ├── ECE469_Final_Project_Report.tex   # LaTeX source
│   ├── scripts/simulate_and_generate_figs.py  # RK4 switching & closed-loop simulator + figure generator
│   ├── figures/                 # Generated TikZ/PGFPlots vector figures
│   └── Data&Notes/              # Bench oscilloscope captures & raw efficiency logs
├── flash_100k.sh                # One-command build & flash for 100/80/50 kHz closed-loop PI
├── flash_openloop.sh            # One-command build & flash for 100/80/50 kHz dual-phase open-loop
├── build.sh                     # CMake preset build wrapper
├── CMakeLists.txt               # Top-level CMake build definition
├── CMakePresets.json            # Presets for 50/80/100 kHz open-loop & closed-loop builds
└── final_project.ioc            # STM32CubeMX pinout & clock configuration
```

---

## Documentation & Simulation

- **Final Report:** [REPORT/ECE469_Final_Project_Report.pdf](REPORT/ECE469_Final_Project_Report.pdf) — full design derivation, nonlinear T225-26B inductor saturation analysis, RK4 switching and closed-loop transient simulations, 18-point efficiency & loss breakdown, 8-corner ripple verification, troubleshooting log, and original lab notebook appendix.
- **Simulation & Figure Generation:** Run `python3 REPORT/scripts/simulate_and_generate_figs.py` to reproduce the $50\;\mathrm{ns}$-step RK4 steady-state waveforms, closed-loop load-step response, inductor bias curves, and calibrated loss breakdown.
