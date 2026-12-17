#ifndef POWER_CONTROL_H
#define POWER_CONTROL_H

#include <stdint.h>

enum { CONTROL_IDLE = 0, CONTROL_RUNNING = 1, CONTROL_FAULT = 2 };
enum { CONTROL_CMD_NONE = 0, CONTROL_CMD_START = 1, CONTROL_CMD_STOP = 2,
       CONTROL_CMD_CLEAR_FAULT = 3 };
enum { CONTROL_FAULT_NONE = 0, CONTROL_FAULT_INIT = 1, CONTROL_FAULT_ADC = 2,
       CONTROL_FAULT_ADC_TIMEOUT = 3, CONTROL_FAULT_DEADLINE = 4,
       CONTROL_FAULT_OVP = 5, CONTROL_FAULT_OPEN_FEEDBACK = 6 };

typedef struct {
    uint32_t mode;
    uint32_t state;
    uint32_t fault;
    uint32_t adc_raw;
    float voltage_v;
    float reference_v;
    float integral;
    float duty_command;
    uint32_t compare_a_pending;
    uint32_t compare_b_pending;
    uint32_t samples;
    uint32_t last_sample_ms;
    uint32_t isr_cycles_max;
    uint32_t update_deadline_misses;
} ControlDebug;

extern volatile ControlDebug g_control_debug;
extern volatile uint32_t g_control_command;

/* Init leaves every output low. Start and Stop are foreground-only APIs. */
int Control_Init(void);
int Control_Start(void);
int Control_Stop(void);
void Control_Poll(void);
void Control_EmergencyOff(void);

#endif
