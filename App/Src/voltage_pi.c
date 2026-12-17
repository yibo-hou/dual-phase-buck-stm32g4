#include "voltage_pi.h"

static float clamp(float value, float lower, float upper)
{
    return value < lower ? lower : (value > upper ? upper : value);
}

int VoltagePI_ConfigValid(const VoltagePIConfig *cfg)
{
    /* Comparisons also reject NaNs and unreasonable commissioning parameters. */
    return cfg->kp >= 0.0f && cfg->kp < 100.0f &&
           cfg->ki >= 0.0f && cfg->ki < 100000.0f &&
           cfg->dt > 0.0f && cfg->dt < 1.0f &&
           cfg->soft_start_s >= cfg->dt && cfg->soft_start_s < 1000.0f &&
           cfg->target_v > 0.0f && cfg->target_v < 1000.0f &&
           cfg->duty_min > 0.0f && cfg->duty_min < cfg->duty_max &&
           cfg->duty_max < 0.95f;
}

void VoltagePI_Reset(VoltagePI *pi, const VoltagePIConfig *cfg)
{
    pi->integral = cfg->duty_min;
    pi->reference_v = 0.0f;
    pi->duty_ceiling = cfg->duty_min;
    pi->duty = cfg->duty_min;
}

float VoltagePI_Step(VoltagePI *pi, const VoltagePIConfig *cfg, float voltage_v)
{
    const float ramp = cfg->dt / cfg->soft_start_s;
    pi->reference_v = clamp(pi->reference_v + cfg->target_v * ramp, 0.0f, cfg->target_v);
    pi->duty_ceiling = clamp(pi->duty_ceiling + (cfg->duty_max - cfg->duty_min) * ramp,
                             cfg->duty_min, cfg->duty_max);
    const float error = pi->reference_v - voltage_v;
    const float increment = cfg->ki * cfg->dt * error;
    const float candidate = pi->integral + increment;
    const float unsaturated = cfg->kp * error + pi->integral;

    /* Test the current actuator request, before adding this sample's increment.
     * Testing the candidate instead would stall just short of a limit.
     * Permit integration back out of either static or soft-start saturation. */
    if (!((unsaturated > pi->duty_ceiling && increment > 0.0f) ||
          (unsaturated < cfg->duty_min && increment < 0.0f))) {
        pi->integral = clamp(candidate, cfg->duty_min, cfg->duty_max);
    }
    pi->duty = clamp(cfg->kp * error + pi->integral, cfg->duty_min, pi->duty_ceiling);
    return pi->duty;
}
