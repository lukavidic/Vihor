/*
 * battery.h - napon baterija vozila (4 x AA) preko JoyCar kontakta P2
 *
 * JoyCar ima djelitelj napona baterije na kontaktu P2 (jumper BAT/P2 mora biti na BAT).
 * Izmjereno ranije: oko 2.6 V na P2 pri V_BAT = 6.45 V (omjer oko 0.4), pa P2 ostaje
 * ispod 3.3 V i spaja se direktno na ADC ulaz.
 *
 * Rad bez blokiranja: battery_update() se poziva u glavnoj petlji, a mjerenje se radi
 * svakih BATTERY_SAMPLE_MS. Napon se usrednjava (zadnjih 8 mjerenja), jer motori
 * pri pokretanju kratko obore napon.
 *
 * FR-13: ispod 30 % upozorenje (battery_is_warning), na 5 % ili niže ili ispod 4.0 V
 * kriticno stanje (battery_is_low). Kriticno stanje ostaje zapamceno do battery_clear_low()
 * ili resetovanja, jer napon baterije poraste cim se motori zaustave.
 *
 * Potrebno prije upotrebe: board_init(), tick_init(), adc_init().
 */
#ifndef BATTERY_H
#define BATTERY_H

#include <stdint.h>
#include <stdbool.h>

/* Omjer V_BAT / V_P2 x 1000. Iz ranijeg mjerenja 6.45 V / 2.6 V = 2.48.
   Tacnu vrijednost odrediti testom (test_battery.c): multimetrom izmjeriti V_BAT,
   a program ispisuje napon na P2. Omjer = V_BAT / V_P2. */
#define BATTERY_RATIO_X1000   2775U

/* Procenat: linearno izmedju praznih i punih baterija (prijedlog, provjeriti).
   Pune: izmjereno 6.45 V sa svjezim baterijama. Prazne: 4.0 V (granica iz FR-13). */
#define BATTERY_FULL_MV       6400U
#define BATTERY_EMPTY_MV      4000U

#define BATTERY_WARN_PCT      30U     /* FR-13: ispod 30 % upozorenje */
#define BATTERY_WARN_HYST     3U      /* upozorenje se gasi tek iznad 33 % */
#define BATTERY_LOW_PCT       5U      /* FR-13: 5 % ili nize je kriticno */
#define BATTERY_LOW_MV        4000U   /* FR-13: ispod 4.0 V je kriticno */
#define BATTERY_LOW_HOLD_MS   1000U   /* kriticno tek ako uslov traje ovoliko (padovi pri pokretanju motora) */
#define BATTERY_SAMPLE_MS     100U

#define BATTERY_ERR_ADC       (-1)

int8_t   battery_init(void);              /* 0 = OK, BATTERY_ERR_ADC ako ADC ne odgovara */
int8_t   battery_update(void);            /* zvati stalno u petlji; 0 = OK, BATTERY_ERR_ADC = zadnje mjerenje nije uspjelo */
uint16_t battery_get_voltage(void);       /* V_BAT u mV (usrednjeno) */
uint16_t battery_get_pin_mv(void);        /* zadnji napon na P2 u mV, za kalibraciju */
uint8_t  battery_get_percentage(void);    /* 0..100 */
bool     battery_is_warning(void);        /* ispod 30 % (sa histerezom) */
bool     battery_is_low(void);            /* kriticno stanje (zapamceno) */
void     battery_clear_low(void);         /* brise zapamceno kriticno stanje */

#endif
