#include "power_control.h"
#include "control_config.h"
#include "voltage_pi.h"
#include "stm32g4xx_hal.h"

#define ALL_OUTPUTS (HRTIM_OUTPUT_TA1 | HRTIM_OUTPUT_TA2 | HRTIM_OUTPUT_TB1 | HRTIM_OUTPUT_TB2)
#define ALL_PINS (GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11)
#if CONTROL_HAS_PHASE_B
#define ACTIVE_OUTPUTS ALL_OUTPUTS
#define ACTIVE_PINS ALL_PINS
#define ACTIVE_COUNTERS (HRTIM_TIMERID_MASTER | HRTIM_TIMERID_TIMER_A | HRTIM_TIMERID_TIMER_B)
#define UPDATE_DISABLE_MASK (HRTIM_CR1_TAUDIS | HRTIM_CR1_TBUDIS)
#define SOFTWARE_UPDATE_MASK (HRTIM_CR2_MSWU | HRTIM_CR2_TASWU | HRTIM_CR2_TBSWU)
#else
#define ACTIVE_OUTPUTS (HRTIM_OUTPUT_TA1 | HRTIM_OUTPUT_TA2)
#define ACTIVE_PINS (GPIO_PIN_8 | GPIO_PIN_9)
#define ACTIVE_COUNTERS (HRTIM_TIMERID_MASTER | HRTIM_TIMERID_TIMER_A)
#define UPDATE_DISABLE_MASK HRTIM_CR1_TAUDIS
#define SOFTWARE_UPDATE_MASK (HRTIM_CR2_MSWU | HRTIM_CR2_TASWU)
#endif

volatile ControlDebug g_control_debug;
volatile uint32_t g_control_command;
static HRTIM_HandleTypeDef hhrtim;
static int initialized;

#if CONTROL_HAS_ADC
static ADC_HandleTypeDef hadc;
#endif
#if CONTROL_HAS_PI
static VoltagePI pi;
static uint32_t adc_trigger_active = CONTROL_ADC_TRIGGER_TICKS;
static int sample_on_window;
static float voltage_filt1;
static float voltage_filt2;
static int voltage_filter_seeded;
static const VoltagePIConfig pi_config = {
#if CONTROL_HAS_PHASE_B
    .kp = CONTROL_DUAL_KP, .ki = CONTROL_DUAL_KI,
#else
    .kp = CONTROL_SINGLE_KP, .ki = CONTROL_SINGLE_KI,
#endif
    .dt = CONTROL_TS_S,
    .target_v = CONTROL_TARGET_V,
    .soft_start_s = CONTROL_SOFT_START_S,
    .duty_min = CONTROL_DUTY_MIN,
    .duty_max = CONTROL_DUTY_MAX
};
#endif

static void pins_low(void)
{
    /* Load ODR before changing MODER, including on an emergency path. */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIOA->BSRR = (uint32_t)ALL_PINS << 16U;
    uint32_t mode = GPIOA->MODER;
    mode &= ~(GPIO_MODER_MODE8 | GPIO_MODER_MODE9 | GPIO_MODER_MODE10 | GPIO_MODER_MODE11);
    mode |= GPIO_MODER_MODE8_0 | GPIO_MODER_MODE9_0 | GPIO_MODER_MODE10_0 | GPIO_MODER_MODE11_0;
    GPIOA->MODER = mode;
}

static void pins_to_hrtim(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = ACTIVE_PINS;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLDOWN;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF13_HRTIM1;
    HAL_GPIO_Init(GPIOA, &gpio);
}

void Control_EmergencyOff(void)
{
    if (__HAL_RCC_HRTIM1_IS_CLK_ENABLED()) {
        HRTIM1->sCommonRegs.ODISR = ALL_OUTPUTS;
        CLEAR_BIT(HRTIM1->sMasterRegs.MCR,
                  HRTIM_TIMERID_MASTER | HRTIM_TIMERID_TIMER_A | HRTIM_TIMERID_TIMER_B);
    }
    pins_low();
}

static void trip(uint32_t reason)
{
    Control_EmergencyOff();
#if CONTROL_HAS_ADC
    if (__HAL_RCC_ADC12_IS_CLK_ENABLED()) ADC1->IER = 0U;
#endif
    g_control_debug.fault = reason;
    g_control_debug.state = CONTROL_FAULT;
}

static uint32_t pulse_ticks(float duty)
{
    return (uint32_t)(duty * (float)CONTROL_PERIOD_TICKS + 0.5f);
}

#if CONTROL_HAS_PI
static uint32_t adc_trigger_ticks_for_width(uint32_t width)
{
#if CONTROL_HAS_PHASE_B
    /* Dual-phase 180-deg interleaved: sample at the midpoint of the widest
     * quiet window in [OFFSET, PHASE + OFFSET] with hysteresis (22% / 28%)
     * so duty sitting near 25% cannot chatter between ON and OFF windows. */
    if (!sample_on_window && width > (CONTROL_PERIOD_TICKS * 28UL) / 100UL) {
        sample_on_window = 1;
    } else if (sample_on_window && width < (CONTROL_PERIOD_TICKS * 22UL) / 100UL) {
        sample_on_window = 0;
    }
    if (!sample_on_window) {
        return CONTROL_EDGE_OFFSET_TICKS + (width + CONTROL_PHASE_TICKS) / 2UL;
    }
    return CONTROL_EDGE_OFFSET_TICKS + width / 2UL;
#else
    /* Single-phase: OFF-time midpoint for low duty (capped at 65% period),
     * ON-time midpoint for higher duty, with 32% / 38% hysteresis. */
    if (!sample_on_window && width > (CONTROL_PERIOD_TICKS * 38UL) / 100UL) {
        sample_on_window = 1;
    } else if (sample_on_window && width < (CONTROL_PERIOD_TICKS * 32UL) / 100UL) {
        sample_on_window = 0;
    }
    if (!sample_on_window) {
        const uint32_t off_mid = (CONTROL_EDGE_OFFSET_TICKS + width + CONTROL_PERIOD_TICKS) / 2UL;
        const uint32_t max_trig = (CONTROL_PERIOD_TICKS * 65UL) / 100UL;
        return off_mid < max_trig ? off_mid : max_trig;
    }
    return CONTROL_EDGE_OFFSET_TICKS + width / 2UL;
#endif
}
#endif

static void stage_duty(float duty)
{
    const uint32_t width = pulse_ticks(duty);
    const uint32_t compare = CONTROL_EDGE_OFFSET_TICKS + width;
#if CONTROL_HAS_PI
    const uint32_t trig = adc_trigger_ticks_for_width(width);
#endif
    /* Block BOTH transfers with one bus write while updating the preloads.
     * Each phase transfers its own preload on its next counter reset
     * (t = 0 for A via MASTER_PER, t = T/2 for B via MASTER_CMP1).
     * No software update is issued while the counters are running. */
    SET_BIT(HRTIM1->sCommonRegs.CR1, UPDATE_DISABLE_MASK | HRTIM_CR1_MUDIS);
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CMP1xR = compare;
#if CONTROL_HAS_PHASE_B
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_B].CMP1xR = compare;
#endif
#if CONTROL_HAS_PI
    HRTIM1->sMasterRegs.MCMP3R = trig;
#endif
    __DMB();
    CLEAR_BIT(HRTIM1->sCommonRegs.CR1, UPDATE_DISABLE_MASK | HRTIM_CR1_MUDIS);
#if CONTROL_HAS_PI
    adc_trigger_active = trig;
#endif
    g_control_debug.duty_command = duty;
    g_control_debug.compare_a_pending = compare;
#if CONTROL_HAS_PHASE_B
    g_control_debug.compare_b_pending = compare;
#endif
}

static int configure_phase(uint32_t timer, uint32_t output1, uint32_t output2, uint32_t reset_trigger)
{
    HRTIM_TimeBaseCfgTypeDef base = {0};
    HRTIM_TimerCfgTypeDef cfg = {0};
    HRTIM_CompareCfgTypeDef compare = {0};
    HRTIM_OutputCfgTypeDef output = {0};
    HRTIM_DeadTimeCfgTypeDef deadtime = {0};
    base.Period = CONTROL_PERIOD_TICKS;
    base.PrescalerRatio = HRTIM_PRESCALERRATIO_MUL16;
    base.Mode = HRTIM_MODE_CONTINUOUS;
    if (HAL_HRTIM_TimeBaseConfig(&hhrtim, timer, &base) != HAL_OK) return 0;

    cfg.PreloadEnable = HRTIM_PRELOAD_ENABLED;
    cfg.UpdateGating = HRTIM_UPDATEGATING_INDEPENDENT;
    cfg.DeadTimeInsertion = HRTIM_TIMDEADTIMEINSERTION_ENABLED;
    /* Update on each timer's own reset (CNT == 0) so duty > 50% never causes a
     * mid-pulse compare update on the 180-degree phase-shifted Timer B. */
    cfg.UpdateTrigger = HRTIM_TIMUPDATETRIGGER_NONE;
    cfg.ResetTrigger = reset_trigger;
    cfg.ResetUpdate = HRTIM_TIMUPDATEONRESET_ENABLED;
    cfg.RepetitionUpdate = HRTIM_UPDATEONREPETITION_DISABLED;
    cfg.ReSyncUpdate = HRTIM_TIMERESYNC_UPDATE_UNCONDITIONAL;
    if (HAL_HRTIM_WaveformTimerConfig(&hhrtim, timer, &cfg) != HAL_OK) return 0;

    compare.CompareValue = CONTROL_EDGE_OFFSET_TICKS;
    if (HAL_HRTIM_WaveformCompareConfig(&hhrtim, timer, HRTIM_COMPAREUNIT_2, &compare) != HAL_OK) return 0;
    compare.CompareValue += pulse_ticks(CONTROL_DUTY_MIN);
    if (HAL_HRTIM_WaveformCompareConfig(&hhrtim, timer, HRTIM_COMPAREUNIT_1, &compare) != HAL_OK) return 0;

    deadtime.Prescaler = HRTIM_TIMDEADTIME_PRESCALERRATIO_MUL8;
    deadtime.RisingValue = CONTROL_DEADTIME_TICKS;
    deadtime.FallingValue = CONTROL_DEADTIME_TICKS;
    deadtime.RisingSign = HRTIM_TIMDEADTIME_RISINGSIGN_POSITIVE;
    deadtime.FallingSign = HRTIM_TIMDEADTIME_FALLINGSIGN_POSITIVE;
    if (HAL_HRTIM_DeadTimeConfig(&hhrtim, timer, &deadtime) != HAL_OK) return 0;

    output.Polarity = HRTIM_OUTPUTPOLARITY_HIGH;
    output.SetSource = HRTIM_OUTPUTSET_TIMCMP2;
    output.ResetSource = HRTIM_OUTPUTRESET_TIMCMP1;
    output.IdleMode = HRTIM_OUTPUTIDLEMODE_IDLE;
    output.IdleLevel = HRTIM_OUTPUTIDLELEVEL_INACTIVE;
    output.FaultLevel = HRTIM_OUTPUTFAULTLEVEL_INACTIVE;
    if (HAL_HRTIM_WaveformOutputConfig(&hhrtim, timer, output1, &output) != HAL_OK) return 0;
    /* DTEN derives output 2 from output 1 in hardware. No polarity inversion
     * or second software waveform is used to synthesize the complement. */
    output.SetSource = HRTIM_OUTPUTSET_NONE;
    output.ResetSource = HRTIM_OUTPUTRESET_NONE;
    return HAL_HRTIM_WaveformOutputConfig(&hhrtim, timer, output2, &output) == HAL_OK;
}

static int configure_hrtim(void)
{
    HRTIM_TimeBaseCfgTypeDef base = {0};
    HRTIM_TimerCfgTypeDef cfg = {0};
    __HAL_RCC_HRTIM1_CLK_ENABLE();
    __HAL_RCC_HRTIM1_FORCE_RESET();
    __HAL_RCC_HRTIM1_RELEASE_RESET();
    HRTIM1->sCommonRegs.ODISR = ALL_OUTPUTS;
    hhrtim.Instance = HRTIM1;
    if (HAL_HRTIM_Init(&hhrtim) != HAL_OK) return 0;
    if (HAL_HRTIM_DLLCalibrationStart(&hhrtim, HRTIM_CALIBRATIONRATE_3) != HAL_OK) return 0;
    if (HAL_HRTIM_PollForDLLCalibration(&hhrtim, 10U) != HAL_OK) return 0;
    base.Period = CONTROL_PERIOD_TICKS;
    base.PrescalerRatio = HRTIM_PRESCALERRATIO_MUL16;
    base.Mode = HRTIM_MODE_CONTINUOUS;
    if (HAL_HRTIM_TimeBaseConfig(&hhrtim, HRTIM_TIMERINDEX_MASTER, &base) != HAL_OK) return 0;
    cfg.PreloadEnable = HRTIM_PRELOAD_ENABLED;
    cfg.RepetitionUpdate = HRTIM_UPDATEONREPETITION_ENABLED;
    /* RepetitionCounter = 0: the master updates every 20 us. */
    if (HAL_HRTIM_WaveformTimerConfig(&hhrtim, HRTIM_TIMERINDEX_MASTER, &cfg) != HAL_OK) return 0;
    if (!configure_phase(HRTIM_TIMERINDEX_TIMER_A, HRTIM_OUTPUT_TA1, HRTIM_OUTPUT_TA2,
                         HRTIM_TIMRESETTRIGGER_MASTER_PER)) return 0;
#if CONTROL_HAS_PHASE_B
    {
        HRTIM_CompareCfgTypeDef phase_cmp = {0};
        phase_cmp.CompareValue = CONTROL_PHASE_TICKS;
        if (HAL_HRTIM_WaveformCompareConfig(&hhrtim, HRTIM_TIMERINDEX_MASTER,
                                            HRTIM_COMPAREUNIT_1, &phase_cmp) != HAL_OK) return 0;
    }
    if (!configure_phase(HRTIM_TIMERINDEX_TIMER_B, HRTIM_OUTPUT_TB1, HRTIM_OUTPUT_TB2,
                         HRTIM_TIMRESETTRIGGER_MASTER_CMP1)) return 0;
#endif
#if CONTROL_HAS_ADC
    HRTIM_CompareCfgTypeDef compare = {0};
    HRTIM_ADCTriggerCfgTypeDef adc_trigger = {0};
    compare.CompareValue = CONTROL_ADC_TRIGGER_TICKS;
    if (HAL_HRTIM_WaveformCompareConfig(&hhrtim, HRTIM_TIMERINDEX_MASTER, HRTIM_COMPAREUNIT_3, &compare) != HAL_OK) return 0;
    adc_trigger.UpdateSource = HRTIM_ADCTRIGGERUPDATE_MASTER;
    adc_trigger.Trigger = HRTIM_ADCTRIGGEREVENT13_MASTER_CMP3;
    if (HAL_HRTIM_ADCTriggerConfig(&hhrtim, HRTIM_ADCTRIGGER_1, &adc_trigger) != HAL_OK) return 0;
#endif
    HRTIM1->sCommonRegs.CR2 = SOFTWARE_UPDATE_MASK;
    return 1;
}

#if CONTROL_HAS_ADC
static int configure_adc(void)
{
    GPIO_InitTypeDef gpio = {0};
    ADC_ChannelConfTypeDef channel = {0};
    __HAL_RCC_ADC12_CONFIG(RCC_ADC12CLKSOURCE_SYSCLK);
    __HAL_RCC_ADC12_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_0;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &gpio);
    hadc.Instance = ADC1;
    /* ADC = 170 / 4 = 42.5 MHz. Acquisition = 47.5 cycles = 1.118 us;
     * 12-bit conversion adds 12.5 cycles, total approximately 1.412 us. */
    hadc.Init.ClockPrescaler = ADC_CLOCK_ASYNC_DIV4;
    hadc.Init.Resolution = ADC_RESOLUTION_12B;
    hadc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc.Init.ScanConvMode = ADC_SCAN_DISABLE;
    hadc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    hadc.Init.NbrOfConversion = 1U;
    hadc.Init.ExternalTrigConv = ADC_EXTERNALTRIG_HRTIM_TRG1;
    hadc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING;
    hadc.Init.Overrun = ADC_OVR_DATA_PRESERVED;
    if (HAL_ADC_Init(&hadc) != HAL_OK) return 0;
    channel.Channel = ADC_CHANNEL_1;
    channel.Rank = ADC_REGULAR_RANK_1;
#if CONTROL_PWM_HZ >= 100000UL
    channel.SamplingTime = ADC_SAMPLETIME_24CYCLES_5;
#else
    channel.SamplingTime = ADC_SAMPLETIME_47CYCLES_5;
#endif
    channel.SingleDiff = ADC_SINGLE_ENDED;
    channel.OffsetNumber = ADC_OFFSET_NONE;
    if (HAL_ADC_ConfigChannel(&hadc, &channel) != HAL_OK) return 0;
    if (HAL_ADCEx_Calibration_Start(&hadc, ADC_SINGLE_ENDED) != HAL_OK) return 0;
    HAL_NVIC_SetPriority(ADC1_2_IRQn, 0U, 0U);
    HAL_NVIC_EnableIRQ(ADC1_2_IRQn);
    return 1;
}

/* This IRQ belongs to App. The .ioc reserves PA0 as analog GPIO and does not
 * generate an ADC IRQ, so CubeMX will not replace this handler. */
void ADC1_2_IRQHandler(void)
{
    const uint32_t start_cycles = DWT->CYCCNT;
    const uint32_t flags = ADC1->ISR;
    if ((flags & ADC_ISR_OVR) != 0U) {
        ADC1->ISR = ADC_ISR_OVR;
        trip(CONTROL_FAULT_ADC);
        return;
    }
    if ((flags & ADC_ISR_EOC) == 0U) return;
    const uint32_t raw = ADC1->DR;
    ADC1->ISR = ADC_ISR_EOS;
    if (g_control_debug.state != CONTROL_RUNNING) return;
    const float voltage = (float)raw * CONTROL_ADC_V_PER_COUNT + CONTROL_ADC_OFFSET_V;
    g_control_debug.adc_raw = raw;
    g_control_debug.voltage_v = voltage;
#if CONTROL_HAS_PI
    if (voltage >= CONTROL_OVP_V || raw >= CONTROL_ADC_MAX_RAW) {
        trip(CONTROL_FAULT_OVP);
        return;
    }
    /* Two-stage cascaded IIR low-pass (alpha = 1/32 per stage, ~250-500 Hz
     * corner, -40 dB/dec) strongly rejects switching spikes and multi-kHz
     * chatter while adding < 1 deg phase lag to the ~1 Hz voltage PI loop. */
    if (!voltage_filter_seeded) {
        voltage_filt1 = voltage;
        voltage_filt2 = voltage;
        voltage_filter_seeded = 1;
    } else {
        voltage_filt1 += 0.03125f * (voltage - voltage_filt1);
        voltage_filt2 += 0.03125f * (voltage_filt1 - voltage_filt2);
    }
    g_control_debug.voltage_v = voltage_filt2;
    const float duty = VoltagePI_Step(&pi, &pi_config, voltage_filt2);
    const uint32_t count = HRTIM1->sMasterRegs.MCNTR;
    /* Refuse a late result rather than silently applying an extra-cycle delay.
     * The final 2 us are reserved for a bounded pair of preload writes. */
    if (count < adc_trigger_active ||
        count >= CONTROL_PERIOD_TICKS - CONTROL_UPDATE_GUARD_TICKS) {
        ++g_control_debug.update_deadline_misses;
        trip(CONTROL_FAULT_DEADLINE);
        return;
    }
    stage_duty(duty);
    g_control_debug.reference_v = pi.reference_v;
    g_control_debug.integral = pi.integral;
#endif
    ++g_control_debug.samples;
    g_control_debug.last_sample_ms = HAL_GetTick();
    const uint32_t cycles = DWT->CYCCNT - start_cycles;
    if (cycles > g_control_debug.isr_cycles_max) g_control_debug.isr_cycles_max = cycles;
}
#endif

int Control_Init(void)
{
    Control_EmergencyOff();
    g_control_debug.mode = CONTROL_MODE;
    if (HAL_RCC_GetSysClockFreq() != CONTROL_HRTIM_HZ ||
        HAL_RCC_GetHCLKFreq() != CONTROL_HRTIM_HZ ||
        HAL_RCC_GetPCLK2Freq() != CONTROL_HRTIM_HZ ||
        !(CONTROL_DUTY_MIN > 0.0f && CONTROL_DUTY_MAX < 0.95f && CONTROL_DUTY_MIN < CONTROL_DUTY_MAX) ||
        pulse_ticks(CONTROL_DUTY_MIN) < 3UL * CONTROL_HRTIM_MULTIPLIER +
            CONTROL_DEADTIME_TICKS * CONTROL_HRTIM_MULTIPLIER / CONTROL_DT_MULTIPLIER ||
        CONTROL_EDGE_OFFSET_TICKS + pulse_ticks(CONTROL_DUTY_MAX) >=
            CONTROL_PERIOD_TICKS - 3UL * CONTROL_HRTIM_MULTIPLIER -
            CONTROL_DEADTIME_TICKS * CONTROL_HRTIM_MULTIPLIER / CONTROL_DT_MULTIPLIER) {
        trip(CONTROL_FAULT_INIT);
        return 0;
    }
#if CONTROL_HAS_PI
    if (!VoltagePI_ConfigValid(&pi_config) || !(CONTROL_ADC_V_PER_COUNT > 0.0f && CONTROL_ADC_V_PER_COUNT < 1.0f) ||
        !(CONTROL_ADC_OFFSET_V > -1000.0f && CONTROL_ADC_OFFSET_V < 1000.0f) ||
        !(CONTROL_OVP_V > CONTROL_TARGET_V) || CONTROL_ADC_MAX_RAW > 4095UL) {
        trip(CONTROL_FAULT_INIT);
        return 0;
    }
#else
    if (!(CONTROL_FIXED_DUTY >= CONTROL_DUTY_MIN && CONTROL_FIXED_DUTY <= CONTROL_DUTY_MAX)) {
        trip(CONTROL_FAULT_INIT);
        return 0;
    }
#endif
    if (!configure_hrtim()) {
        trip(CONTROL_FAULT_INIT);
        return 0;
    }
#if CONTROL_HAS_ADC
    if (!configure_adc()) {
        trip(CONTROL_FAULT_INIT);
        return 0;
    }
#endif
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    initialized = 1;
    g_control_debug.state = CONTROL_IDLE;
    return 1;
}

__attribute__((noinline)) int Control_Start(void)
{
    if (!initialized || g_control_debug.state != CONTROL_IDLE) return 0;
    Control_EmergencyOff();
#if CONTROL_HAS_PI
    VoltagePI_Reset(&pi, &pi_config);
    sample_on_window = 0;
    voltage_filt1 = 0.0f;
    voltage_filt2 = 0.0f;
    voltage_filter_seeded = 0;
    stage_duty(CONTROL_DUTY_MIN);
    g_control_debug.reference_v = 0.0f;
    g_control_debug.integral = pi.integral;
#else
    stage_duty(CONTROL_FIXED_DUTY);
#endif
#if CONTROL_HAS_ADC
    g_control_debug.samples = 0U;
    g_control_debug.isr_cycles_max = 0U;
    g_control_debug.last_sample_ms = HAL_GetTick();
    /* Stop clears HAL state as well as any conversion left by an IRQ trip. */
    if (HAL_ADC_Stop_IT(&hadc) != HAL_OK || HAL_ADC_Start_IT(&hadc) != HAL_OK) {
        trip(CONTROL_FAULT_ADC);
        return 0;
    }
#endif
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    HRTIM1->sCommonRegs.CR2 = SOFTWARE_UPDATE_MASK;
    /* Reset the reference latches while outputs are still disabled. */
    SET_BIT(HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].RSTx1R, HRTIM_RST1R_SRT);
#if CONTROL_HAS_PHASE_B
    SET_BIT(HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_B].RSTx1R, HRTIM_RST1R_SRT);
#endif
    /* Start near the end of a period, so the first A pulse precedes B. All
     * counters start in ONE MCR write. The preamble is not a full PWM cycle. */
    const uint32_t initial_count = CONTROL_PERIOD_TICKS - CONTROL_UPDATE_GUARD_TICKS;
    HRTIM1->sMasterRegs.MCNTR = initial_count;
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_A].CNTxR = initial_count;
#if CONTROL_HAS_PHASE_B
    /* Timer B lags Master by CONTROL_PHASE_TICKS (180 deg). Subtract a small
     * guard so Timer B does not self-rollover before MASTER_CMP1 resets it. */
    HRTIM1->sTimerxRegs[HRTIM_TIMERINDEX_TIMER_B].CNTxR =
        initial_count - CONTROL_PHASE_TICKS - 64U;
#endif
    pins_to_hrtim();
    g_control_debug.state = CONTROL_RUNNING;
    HRTIM1->sCommonRegs.OENR = ACTIVE_OUTPUTS;
    SET_BIT(HRTIM1->sMasterRegs.MCR, ACTIVE_COUNTERS);
    __set_PRIMASK(primask);
    return 1;
}

__attribute__((noinline)) int Control_Stop(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    Control_EmergencyOff();
    if (g_control_debug.state != CONTROL_FAULT) g_control_debug.state = CONTROL_IDLE;
    __set_PRIMASK(primask);
#if CONTROL_HAS_ADC
    if (initialized && HAL_ADC_Stop_IT(&hadc) != HAL_OK) {
        trip(CONTROL_FAULT_ADC);
        return 0;
    }
#endif
    return 1;
}

void Control_Poll(void)
{
    const uint32_t command = g_control_command;
    g_control_command = CONTROL_CMD_NONE;
    if (command == CONTROL_CMD_STOP) (void)Control_Stop();
    if (command == CONTROL_CMD_CLEAR_FAULT && initialized && Control_Stop()) {
        g_control_debug.fault = CONTROL_FAULT_NONE;
        g_control_debug.state = CONTROL_IDLE;
    }
    if (command == CONTROL_CMD_START) (void)Control_Start();
#if CONTROL_HAS_PI
    if (g_control_debug.state == CONTROL_RUNNING &&
        HAL_GetTick() - g_control_debug.last_sample_ms > CONTROL_ADC_TIMEOUT_MS) {
        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        if (g_control_debug.state == CONTROL_RUNNING &&
            HAL_GetTick() - g_control_debug.last_sample_ms > CONTROL_ADC_TIMEOUT_MS) {
            trip(CONTROL_FAULT_ADC_TIMEOUT);
        }
        __set_PRIMASK(primask);
    }
#endif
}
