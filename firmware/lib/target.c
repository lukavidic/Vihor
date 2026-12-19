/*
 * target.c - IR Distance Click: ADC mjerenje, filtriranje i pretvaranje u mm
 *
 * Kalibraciona tabela je izmjerena sa ravnom svijetlom povrsinom (napajanje 3.3 V,
 * hwsw-interface.md 3.1). Izmedju tacaka se racuna linearno.
 * Napon je najveci na oko 5 cm (2254 mV, test 17.12.2026), a blize od toga opet
 * opada (3 cm: 1750 mV). Tabela zato pocinje od 5 cm: meta bliza od 5 cm daje
 * 5-10 cm (na 3 cm 1750 mV daje oko 9 cm), a ne "nema mete".
 *
 * Racunanje: dsPIC ima 32-bitni long, pa su svi medjurezultati provjereni:
 * najveci je 4095 * 3300 = 13.5 miliona (granica 4.29 milijarde).
 */
#include "board.h"
#include "tick.h"
#include "adc.h"
#include "target.h"

#if !defined(BOARD_EASYPIC)
#error "target: pinovi za plocu Vihor (OUT = RB2/AN4, EN = RB3) jos nisu podeseni"
#endif

typedef struct { uint16_t mv; uint16_t mm; } cal_t;

/* napon opada, udaljenost raste */
static const cal_t cal[] = {
    { 2254,   50 },     /* vrh krive */
    { 1630,  100 },
    {  950,  200 },
    {  700,  300 },
    {  480,  500 },
    {  330,  850 },
    {  240, 1000 },
};
#define CAL_N ((uint8_t)(sizeof(cal) / sizeof(cal[0])))

static uint16_t buf[TARGET_SAMPLES];    /* sirova ADC mjerenja 0..4095 */
static uint8_t  n_buf = 0;              /* koliko mjerenja ima (do TARGET_SAMPLES) */
static uint8_t  pos = 0;
static uint32_t t_sample = 0;
static uint32_t t_enable = 0;
static bool     enabled = false;
static uint16_t errors = 0;

void target_init(void)
{
    adc_enable_pin(IR_ADC_CH);
    IR_EN_LAT = 0;
    IR_EN_TRIS = 0;                     /* EN je izlaz */
    target_enable();
}

void target_enable(void)
{
    IR_EN_LAT = 1;
    enabled = true;
    n_buf = 0;                          /* stara mjerenja ne vaze */
    pos = 0;
    t_enable = tick_ms();
    t_sample = t_enable;
}

void target_disable(void)
{
    IR_EN_LAT = 0;
    enabled = false;
    n_buf = 0;
    pos = 0;
}

bool target_is_enabled(void)
{
    return enabled;
}

int8_t target_update(void)
{
    if (!enabled) return 0;
    if (!tick_elapsed(t_enable, TARGET_START_MS)) return 0;    /* senzor se jos pokrece */
    if (!tick_elapsed(t_sample, TARGET_SAMPLE_MS)) return 0;
    t_sample = tick_ms();

    uint16_t raw = adc_read_raw(IR_ADC_CH);                    /* oko 34 us */
    if (raw == ADC_ERR) { errors++; return TARGET_ERR_ADC; }

    buf[pos] = raw;
    pos = (uint8_t)((pos + 1U) % TARGET_SAMPLES);
    if (n_buf < TARGET_SAMPLES) n_buf++;
    return 0;
}

bool target_is_ready(void)
{
    return enabled && n_buf >= TARGET_SAMPLES;
}

uint16_t target_get_mv(void)
{
    if (!target_is_ready()) return TARGET_NONE;

    /* mjerenja se sortiraju i uzima se prosjek srednje polovine:
       po dva najveca i dva najmanja (smetnje) se odbacuju */
    uint16_t s[TARGET_SAMPLES];
    for (uint8_t i = 0; i < TARGET_SAMPLES; i++) {
        uint16_t v = buf[i];
        uint8_t j = i;
        while (j > 0 && s[j - 1] > v) { s[j] = s[j - 1]; j--; }
        s[j] = v;
    }
    uint32_t sum = 0;                                          /* najvise 4 x 4095 */
    for (uint8_t i = TARGET_SAMPLES / 4U; i < TARGET_SAMPLES - TARGET_SAMPLES / 4U; i++) sum += s[i];
    uint32_t n = TARGET_SAMPLES - 2U * (TARGET_SAMPLES / 4U);
    uint32_t raw = (sum + n / 2U) / n;
    return (uint16_t)((raw * ADC_VREF_MV + 2047UL) / 4095UL);  /* najvise 13.5 miliona */
}

uint16_t target_mv_to_mm(uint16_t mv)
{
    if (mv >= cal[0].mv) return cal[0].mm;                     /* vrh krive, oko 5 cm */
    if (mv <= cal[CAL_N - 1].mv) return cal[CAL_N - 1].mm;     /* 1 m ili dalje */

    for (uint8_t i = 1; i < CAL_N; i++) {
        if (mv >= cal[i].mv) {
            /* mv je izmedju cal[i] (manji napon, dalje) i cal[i-1] (veci napon, blize) */
            uint32_t dv  = cal[i - 1].mv - cal[i].mv;
            uint32_t dmm = cal[i].mm - cal[i - 1].mm;
            uint32_t od  = mv - cal[i].mv;                     /* od * dmm najvise 680 * 350 */
            return (uint16_t)(cal[i].mm - (od * dmm + dv / 2U) / dv);
        }
    }
    return cal[CAL_N - 1].mm;                                  /* ne bi trebalo da se desi */
}

bool target_is_detected(void)
{
    uint16_t mv = target_get_mv();
    return mv != TARGET_NONE && mv >= TARGET_MIN_MV;
}

uint16_t target_get_distance_mm(void)
{
    uint16_t mv = target_get_mv();
    if (mv == TARGET_NONE || mv < TARGET_MIN_MV) return TARGET_NONE;
    return target_mv_to_mm(mv);
}

uint16_t target_get_error_count(void)
{
    return errors;
}
