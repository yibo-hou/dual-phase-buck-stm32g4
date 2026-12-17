#ifndef CONTROL_CONFIG_H
#define CONTROL_CONFIG_H

#define FIXED_DUTY         1
#define SINGLE_VOLTAGE_PI  2
#define DUAL_VOLTAGE_PI    3
#define DUAL_FIXED_DUTY    4

#ifndef CONTROL_MODE
#define CONTROL_MODE FIXED_DUTY
#endif
#if CONTROL_MODE != FIXED_DUTY && CONTROL_MODE != SINGLE_VOLTAGE_PI && \
    CONTROL_MODE != DUAL_VOLTAGE_PI && CONTROL_MODE != DUAL_FIXED_DUTY
#error "Invalid CONTROL_MODE"
#endif
#define CONTROL_HAS_PI (CONTROL_MODE == SINGLE_VOLTAGE_PI || CONTROL_MODE == DUAL_VOLTAGE_PI)
#define CONTROL_HAS_ADC (CONTROL_MODE != FIXED_DUTY)
#define CONTROL_HAS_PHASE_B (CONTROL_MODE == DUAL_VOLTAGE_PI || CONTROL_MODE == DUAL_FIXED_DUTY)

/* Duty is the commanded pulse fraction BEFORE positive dead-time insertion. */
#ifndef CONTROL_PWM_HZ
#define CONTROL_PWM_HZ                 50000UL
#endif
#ifndef CONTROL_FIXED_DUTY
#define CONTROL_FIXED_DUTY             0.100f
#endif
#if CONTROL_PWM_HZ > 50000UL
#define CONTROL_DUTY_MIN               0.030f
#else
#define CONTROL_DUTY_MIN               0.020f
#endif
#define CONTROL_DUTY_MAX               0.750f
#ifndef CONTROL_TARGET_V
#define CONTROL_TARGET_V              2.000f
#endif
#define CONTROL_SOFT_START_S           0.100f

/* Software PA0/output protection (cannot replace external hardware clamping):
 * - OVP trips in 1 PWM cycle (20 us) if Vout >= 2.80 V or raw ADC >= 3.00 V.
 * - Open-feedback trips if duty >= 15% while Vout stays < 0.10 V for 5 ms. */
#define CONTROL_OVP_V                  2.800f
#define CONTROL_ADC_MAX_RAW            3720UL
#define CONTROL_OPEN_FB_DUTY           0.450f
#define CONTROL_OPEN_FB_MIN_V          0.050f
#define CONTROL_OPEN_FB_SAMPLES        2500UL

/* Assumption: 3.3 V VDDA, 12-bit ADC, direct voltage sensing on PA0/ADC1_IN1.
 * Replace these values after measuring VDDA and calibrating the sense path.
 * Vout = raw * CONTROL_ADC_V_PER_COUNT + CONTROL_ADC_OFFSET_V. */
#define CONTROL_ADC_V_PER_COUNT        (3.300f / 4095.0f)
#define CONTROL_ADC_OFFSET_V           0.000f

/* Unvalidated commissioning seeds for a positive-gain buck-like power stage.
 * Kp units: duty/V. Ki units: duty/(V*s). No plant parameters are available.
 * Start with a current-limited source and tune each topology independently. */
#ifndef CONTROL_SINGLE_KP
#define CONTROL_SINGLE_KP              0.008f
#endif
#ifndef CONTROL_SINGLE_KI
#define CONTROL_SINGLE_KI              1.000f
#endif
#ifndef CONTROL_DUAL_KP
#define CONTROL_DUAL_KP                0.001f
#endif
#ifndef CONTROL_DUAL_KI
#define CONTROL_DUAL_KI                0.120f
#endif

/* HSI16 / 4 * 85 / 2 = 170 MHz. HRTIM uses SYSCLK on STM32G474.
 * MUL16 gives 2.72 GHz counter units; MUL32 would overflow the 16-bit period.
 * Dead time has its OWN prescaler: MUL8 gives 1.36 GHz, 272 ticks = 200 ns. */
#define CONTROL_HRTIM_HZ               170000000UL
#define CONTROL_HRTIM_MULTIPLIER        16UL
#define CONTROL_DT_MULTIPLIER           8UL
#define CONTROL_DEADTIME_NS            200UL
#define CONTROL_PERIOD_TICKS           ((CONTROL_HRTIM_HZ / CONTROL_PWM_HZ) * CONTROL_HRTIM_MULTIPLIER)
#define CONTROL_PHASE_TICKS            (CONTROL_PERIOD_TICKS / 2UL)
#define CONTROL_EDGE_OFFSET_TICKS      256UL
#define CONTROL_DEADTIME_TICKS          ((CONTROL_HRTIM_HZ / 1000000UL * CONTROL_DT_MULTIPLIER * CONTROL_DEADTIME_NS + 500UL) / 1000UL)
#define CONTROL_TS_S                   (1.0f / (float)CONTROL_PWM_HZ)

/* One ADC trigger per PWM period, 5 us after the master boundary.
 * Check switching noise on the real circuit before choosing another position. */
#define CONTROL_ADC_TRIGGER_TICKS      (CONTROL_PERIOD_TICKS / 4UL)
#define CONTROL_UPDATE_GUARD_TICKS      (CONTROL_PERIOD_TICKS / 10UL)
#define CONTROL_ADC_TIMEOUT_MS         2UL

#if CONTROL_PERIOD_TICKS > 0xFFDFUL || CONTROL_PERIOD_TICKS < (3UL * CONTROL_HRTIM_MULTIPLIER)
#error "HRTIM period is outside the documented range"
#endif
#if CONTROL_DEADTIME_TICKS > 511UL || CONTROL_DEADTIME_TICKS == 0UL
#error "HRTIM dead-time value is outside its 9-bit range"
#endif
#if (CONTROL_HRTIM_HZ % CONTROL_PWM_HZ) != 0 || (CONTROL_PERIOD_TICKS % 2UL) != 0
#error "PWM frequency and half-period must be exactly representable"
#endif
#if CONTROL_EDGE_OFFSET_TICKS < (3UL * CONTROL_HRTIM_MULTIPLIER)
#error "The set compare must be at least three HRTIM clock periods from reset"
#endif
#if CONTROL_ADC_TRIGGER_TICKS < (3UL * CONTROL_HRTIM_MULTIPLIER) || CONTROL_ADC_TRIGGER_TICKS >= (CONTROL_PERIOD_TICKS - CONTROL_UPDATE_GUARD_TICKS)
#error "ADC trigger is outside the permitted sampling window"
#endif

#endif
