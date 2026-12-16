/*
 * battery.c - napon baterija vozila preko JoyCar kontakta P2 (ADC)
 */
#include "board.h"
#include "tick.h"
#include "adc.h"
#include "battery.h"

#define N_AVG 8

static uint16_t samples[N_AVG];
static uint8_t  idx = 0;
static uint16_t pin_mv = 0;
static uint16_t vbat_mv = 0;
static uint8_t  pct = 0;
static bool     warning = false;
static bool     low = false;
static bool     low_pending = false;
static uint32_t t_sample;
static uint32_t t_low_start;

static uint16_t pin_to_vbat(uint16_t mv)
{
    return (uint16_t)(((uint32_t)mv * BATTERY_RATIO_X1000 + 500UL) / 1000UL);
}

static uint8_t vbat_to_pct(uint16_t mv)
{
    if (mv <= BATTERY_EMPTY_MV) return 0;
    if (mv >= BATTERY_FULL_MV) return 100;
    return (uint8_t)(((uint32_t)(mv - BATTERY_EMPTY_MV) * 100UL) /
                     (BATTERY_FULL_MV - BATTERY_EMPTY_MV));
}

static void evaluate(void)
{
    uint32_t sum = 0;
    for (uint8_t k = 0; k < N_AVG; k++) sum += samples[k];
    vbat_mv = (uint16_t)(sum / N_AVG);
    pct = vbat_to_pct(vbat_mv);

    /* upozorenje sa histerezom */
    if (pct < BATTERY_WARN_PCT) warning = true;
    else if (pct >= BATTERY_WARN_PCT + BATTERY_WARN_HYST) warning = false;

    /* kriticno: uslov mora trajati BATTERY_LOW_HOLD_MS, pa se pamti */
    bool cond = (pct <= BATTERY_LOW_PCT) || (vbat_mv < BATTERY_LOW_MV);
    if (!cond) {
        low_pending = false;
    } else if (!low_pending) {
        low_pending = true;
        t_low_start = tick_ms();
    } else if (tick_elapsed(t_low_start, BATTERY_LOW_HOLD_MS)) {
        low = true;
    }
}

int8_t battery_init(void)
{
    adc_enable_pin(BATTERY_ADC_CH);
    uint16_t mv = adc_read_mv(BATTERY_ADC_CH);
    if (mv == ADC_ERR) return BATTERY_ERR_ADC;
    pin_mv = mv;
    uint16_t v = pin_to_vbat(mv);
    for (uint8_t k = 0; k < N_AVG; k++) samples[k] = v;   /* odmah tacna vrijednost, bez cekanja */
    idx = 0;
    warning = low = low_pending = false;
    t_sample = tick_ms();
    evaluate();
    return 0;
}

int8_t battery_update(void)
{
    if (!tick_elapsed(t_sample, BATTERY_SAMPLE_MS)) return 0;
    t_sample += BATTERY_SAMPLE_MS;

    uint16_t mv = adc_read_mv(BATTERY_ADC_CH);
    if (mv == ADC_ERR) return BATTERY_ERR_ADC;           /* zadrzava se zadnja vrijednost */
    pin_mv = mv;
    samples[idx] = pin_to_vbat(mv);
    idx = (uint8_t)((idx + 1) % N_AVG);
    evaluate();
    return 0;
}

uint16_t battery_get_voltage(void)    { return vbat_mv; }
uint16_t battery_get_pin_mv(void)     { return pin_mv; }
uint8_t  battery_get_percentage(void) { return pct; }
bool     battery_is_warning(void)     { return warning; }
bool     battery_is_low(void)         { return low; }

void battery_clear_low(void)
{
    low = false;
    low_pending = false;
}
