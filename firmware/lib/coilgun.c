/*
 * coilgun.c - top HU-064A: punjenje (CHARGE), mjerenje napona C1 (ADC), ispaljivanje (FIRE)
 */
#include "board.h"
#include "tick.h"
#include "adc.h"
#include "coilgun.h"

static coilgun_state_t state = COILGUN_OFF;
static coilgun_error_t err = COILGUN_ERR_NONE;
static bool     charge_req = false;      /* korisnik trazi da top bude napunjen */
static bool     fired_once = false;
static uint16_t v_dv = 0;                /* napon C1, 0.1 V */
static uint16_t pin_mv = 0;
static uint16_t v_at_start = 0;
static uint32_t t_sample, t_charge_start, t_fire, t_last_fire;
static bool     pulse_on = false;

static void charge_pin(bool on) { COIL_CHARGE_LAT = on ? 1 : 0; }
static void fire_pin(bool on)   { COIL_FIRE_LAT = on ? 1 : 0; }

static void fail(coilgun_error_t e)
{
    charge_pin(false);
    fire_pin(false);
    pulse_on = false;
    charge_req = false;
    err = e;
    state = COILGUN_ERROR;
}

/* napon C1 u 0.1 V iz napona pina u mV */
static uint16_t pin_to_dv(uint16_t mv)
{
    uint32_t dv = ((uint32_t)mv * COILGUN_RATIO_X1000 + 50000UL) / 100000UL;
    return (dv > 0xFFFFUL) ? 0xFFFFU : (uint16_t)dv;
}

static bool measure(void)
{
    uint32_t sum = 0;
    for (uint8_t k = 0; k < 4; k++) {
        uint16_t mv = adc_read_mv(COIL_ADC_CH);
        if (mv == ADC_ERR) return false;
        sum += mv;
    }
    pin_mv = (uint16_t)(sum / 4);
    v_dv = pin_to_dv(pin_mv);
    return true;
}

static void begin_charge(void)
{
    v_at_start = v_dv;
    t_charge_start = tick_ms();
    charge_pin(true);
    state = COILGUN_CHARGING;
}

void coilgun_init(void)
{
    charge_pin(false);
    fire_pin(false);
    COIL_CHARGE_TRIS = 0;
    COIL_FIRE_TRIS = 0;
    adc_enable_pin(COIL_ADC_CH);
    state = COILGUN_OFF;
    err = COILGUN_ERR_NONE;
    charge_req = false;
    fired_once = false;
    t_sample = tick_ms() - COILGUN_SAMPLE_MS;
    if (!measure()) fail(COILGUN_ERR_ADC);
}

void coilgun_update(void)
{
    /* kraj impulsa na FIRE: tacno poslije COILGUN_FIRE_PULSE_MS, nezavisno od mjerenja */
    if (pulse_on && tick_elapsed(t_fire, COILGUN_FIRE_PULSE_MS)) {
        fire_pin(false);
        pulse_on = false;
    }

    if (!tick_elapsed(t_sample, COILGUN_SAMPLE_MS)) return;
    t_sample = tick_ms();
    if (!measure()) { fail(COILGUN_ERR_ADC); return; }

    if (state != COILGUN_ERROR && v_dv > COILGUN_MAX_DV) { fail(COILGUN_ERR_OVERVOLTAGE); return; }

    switch (state) {
    case COILGUN_OFF:
        if (charge_req && v_dv < COILGUN_READY_MIN_DV) begin_charge();      /* dopuna */
        break;

    case COILGUN_CHARGING:
        if (v_dv >= COILGUN_TARGET_DV) {
            charge_pin(false);
            state = COILGUN_OFF;
        } else if (tick_elapsed(t_charge_start, COILGUN_CHARGE_TIMEOUT_MS)) {
            fail(COILGUN_ERR_TIMEOUT);
        } else if (tick_elapsed(t_charge_start, COILGUN_RISE_CHECK_MS) &&
                   v_dv < v_at_start + COILGUN_RISE_MIN_DV) {
            fail(COILGUN_ERR_NO_RISE);
        }
        break;

    case COILGUN_FIRING:
        if (tick_elapsed(t_fire, COILGUN_FIRE_CHECK_MS)) {
            if (v_dv > COILGUN_FIRED_MAX_DV) { fail(COILGUN_ERR_MISFIRE); break; }
            state = COILGUN_OFF;          /* charge_req ostaje: dopuna krece sama (FR-08: razmak 40 s) */
        }
        break;

    case COILGUN_ERROR:
    default:
        break;
    }
}

void coilgun_start_charge(void)
{
    if (state == COILGUN_ERROR || state == COILGUN_FIRING) return;
    charge_req = true;
    if (state == COILGUN_OFF && v_dv < COILGUN_TARGET_DV) begin_charge();
}

void coilgun_stop_charge(void)
{
    charge_req = false;
    charge_pin(false);
    if (state == COILGUN_CHARGING) state = COILGUN_OFF;
}

uint32_t coilgun_ms_until_allowed(void)
{
    if (!fired_once) return 0;
    uint32_t proslo = tick_ms() - t_last_fire;
    return (proslo >= COILGUN_MIN_INTERVAL_MS) ? 0 : COILGUN_MIN_INTERVAL_MS - proslo;
}

bool coilgun_is_ready(void)
{
    return state == COILGUN_OFF && v_dv >= COILGUN_READY_MIN_DV && coilgun_ms_until_allowed() == 0;
}

int8_t coilgun_fire(void)
{
    if (state != COILGUN_OFF || v_dv < COILGUN_READY_MIN_DV) return COILGUN_FIRE_NOT_READY;
    if (coilgun_ms_until_allowed() != 0) return COILGUN_FIRE_TOO_SOON;

    charge_pin(false);                    /* nikad ne puniti i pucati u isto vrijeme */
    t_fire = tick_ms();
    t_last_fire = t_fire;
    fired_once = true;
    fire_pin(true);
    pulse_on = true;
    state = COILGUN_FIRING;
    return COILGUN_FIRE_OK;
}

uint16_t        coilgun_get_voltage(void) { return v_dv; }
uint16_t        coilgun_get_pin_mv(void)  { return pin_mv; }
coilgun_state_t coilgun_get_state(void)   { return state; }
coilgun_error_t coilgun_get_error(void)   { return err; }

void coilgun_clear_error(void)
{
    if (state != COILGUN_ERROR) return;
    err = COILGUN_ERR_NONE;
    state = COILGUN_OFF;
}
