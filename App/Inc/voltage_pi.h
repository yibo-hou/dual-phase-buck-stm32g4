#ifndef VOLTAGE_PI_H
#define VOLTAGE_PI_H

typedef struct {
    float kp;
    float ki;
    float dt;
    float target_v;
    float soft_start_s;
    float duty_min;
    float duty_max;
} VoltagePIConfig;

typedef struct {
    float integral;
    float reference_v;
    float duty_ceiling;
    float duty;
} VoltagePI;

int VoltagePI_ConfigValid(const VoltagePIConfig *cfg);
void VoltagePI_Reset(VoltagePI *pi, const VoltagePIConfig *cfg);
float VoltagePI_Step(VoltagePI *pi, const VoltagePIConfig *cfg, float voltage_v);

#endif
