#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "voltage_pi.h"
#include "control_config.h"

static void exercise(float kp, float ki)
{
    VoltagePIConfig cfg = {kp, ki, CONTROL_TS_S, CONTROL_TARGET_V,
                           CONTROL_SOFT_START_S, CONTROL_DUTY_MIN, CONTROL_DUTY_MAX};
    VoltagePI pi;
    assert(VoltagePI_ConfigValid(&cfg));
    VoltagePI_Reset(&pi, &cfg);
    assert(pi.duty == cfg.duty_min && pi.reference_v == 0.0f);
    float previous_reference = pi.reference_v;
    float previous_ceiling = pi.duty_ceiling;

    /* An absent output drives the controller toward its upper bound. */
    for (int sample = 0; sample < 300000; ++sample) {
        float duty = VoltagePI_Step(&pi, &cfg, 0.0f);
        assert(isfinite(duty));
        assert(duty >= cfg.duty_min && duty <= cfg.duty_max);
        assert(duty <= pi.duty_ceiling);
        assert(pi.reference_v >= previous_reference && pi.reference_v <= cfg.target_v);
        assert(pi.duty_ceiling >= previous_ceiling && pi.duty_ceiling <= cfg.duty_max);
        if (sample == 2499) assert(fabsf(pi.reference_v - 0.5f * cfg.target_v) < 0.001f);
        previous_reference = pi.reference_v;
        previous_ceiling = pi.duty_ceiling;
    }
    assert(pi.reference_v == cfg.target_v);
    assert(pi.duty > cfg.duty_max - 0.001f);
    float integral_at_upper_limit = pi.integral;
    for (int sample = 0; sample < 100000; ++sample) VoltagePI_Step(&pi, &cfg, 0.0f);
    assert(pi.integral == integral_at_upper_limit);

    /* Reverse the error after prolonged saturation: duty must recover. */
    for (int sample = 0; sample < 200000; ++sample) VoltagePI_Step(&pi, &cfg, cfg.target_v + 2.0f);
    assert(pi.duty == cfg.duty_min);
    float integral_at_lower_limit = pi.integral;
    for (int sample = 0; sample < 50000; ++sample) VoltagePI_Step(&pi, &cfg, cfg.target_v + 2.0f);
    assert(pi.integral == integral_at_lower_limit);
    assert(VoltagePI_Step(&pi, &cfg, 0.0f) > cfg.duty_min);
    VoltagePI_Reset(&pi, &cfg);
    assert(pi.reference_v == 0.0f && pi.duty == cfg.duty_min);

    cfg.soft_start_s = 0.0f;
    assert(!VoltagePI_ConfigValid(&cfg));
    cfg.soft_start_s = CONTROL_SOFT_START_S;
    cfg.kp = NAN;
    assert(!VoltagePI_ConfigValid(&cfg));
    cfg.kp = kp;
    cfg.ki = INFINITY;
    assert(!VoltagePI_ConfigValid(&cfg));
}

int main(void)
{
    exercise(CONTROL_SINGLE_KP, CONTROL_SINGLE_KI);
    exercise(CONTROL_DUAL_KP, CONTROL_DUAL_KI);
    assert(CONTROL_PERIOD_TICKS == 54400UL);
    assert(CONTROL_PHASE_TICKS == 27200UL);
    assert(CONTROL_DEADTIME_TICKS == 272UL);
    assert(CONTROL_PERIOD_TICKS <= 0xFFDFUL);
    assert(CONTROL_DEADTIME_TICKS <= 511UL);
    puts("PASS: both PI configurations, soft start, bounds, saturation recovery, restart, invalid parameters, timing counts");
    return 0;
}
