/*
 * coilgun.h - elektromagnetni top (kit HU-064A): punjenje, napon kondenzatora, ispaljivanje
 *
 * Signali (konektor J2):
 *   CHARGE (izlaz): 1 = kit puni kondenzator C1 (MOSFET umjesto rucnog prekidaca K1)
 *   FIRE   (izlaz): impuls na gejt tiristora paralelno sa K2 -> C1 se prazni kroz kalem
 *   CAP_V  (ADC):   napon C1 preko djelitelja 1 MΩ / 33 kΩ na strani topa (51 V -> 1.6 V)
 *
 * FR-07: puni se do ~40 V (kit sam ne ide preko ~51 V).
 * FR-08: ispaljivanje samo kad je kondenzator napunjen i proslo je bar 40 s od proslog.
 * NFR-03: ispaljivanje nije moguce bez potvrdjenog punjenja.
 *
 * Rad bez blokiranja: coilgun_update() se poziva u glavnoj petlji; napon se mjeri svakih
 * 100 ms (prosjek 4 mjerenja). Kad napon dostigne 40 V, punjenje se gasi; ako padne ispod
 * 37 V dok je punjenje trazeno, ponovo se ukljuci (kondenzator se sam polako prazni).
 *
 * Naponi su u desetinkama volta (400 = 40.0 V), jer mV ne stanu u 16 bita.
 *
 * Potrebno prije upotrebe: board_init(), tick_init(), adc_init().
 */
#ifndef COILGUN_H
#define COILGUN_H

#include <stdint.h>
#include <stdbool.h>

/* Djelitelj na strani topa: (1000k + 33k) / 33k = 31.30 */
#define COILGUN_RATIO_X1000      31303UL

#define COILGUN_TARGET_DV        400U     /* FR-07: punjenje do 40.0 V */
#define COILGUN_READY_MIN_DV     370U     /* ispod ovoga nije spreman (i dopuna, ako je punjenje trazeno) */
#define COILGUN_MAX_DV           550U     /* iznad: greska (kit ne bi smio preko ~51 V) */
#define COILGUN_FIRED_MAX_DV     150U     /* poslije ispaljivanja napon mora pasti ispod ovoga */
#define COILGUN_MIN_INTERVAL_MS  40000UL  /* FR-08: razmak izmedju ispaljivanja */
#define COILGUN_CHARGE_TIMEOUT_MS 90000UL /* izmjereno: 40 V za ~40 s; dvostruka rezerva */
#define COILGUN_RISE_CHECK_MS    10000UL  /* za 10 s punjenja napon mora porasti bar... */
#define COILGUN_RISE_MIN_DV      50U      /* ...5 V (izmjereno: ~15 V za 10 s) */
#define COILGUN_FIRE_PULSE_MS    10U      /* impuls na gejt tiristora */
#define COILGUN_FIRE_CHECK_MS    300U     /* poslije ovoliko se provjerava da je C1 ispraznjen */
#define COILGUN_SAMPLE_MS        100U

typedef enum {
    COILGUN_OFF = 0,        /* ne puni (spreman ako je napon >= 37 V) */
    COILGUN_CHARGING,
    COILGUN_FIRING,         /* impuls na FIRE i provjera da je C1 ispraznjen */
    COILGUN_ERROR           /* punjenje ugaseno; coilgun_clear_error() */
} coilgun_state_t;

typedef enum {
    COILGUN_ERR_NONE = 0,
    COILGUN_ERR_NO_RISE,    /* napon ne raste: K1 iskljucen, kit nije spojen, prazne baterije kita */
    COILGUN_ERR_TIMEOUT,    /* punjenje traje predugo */
    COILGUN_ERR_OVERVOLTAGE,/* napon iznad COILGUN_MAX_DV (ili pogresan djelitelj) */
    COILGUN_ERR_MISFIRE,    /* poslije FIRE napon nije pao: top nije opalio */
    COILGUN_ERR_ADC
} coilgun_error_t;

/* povratne vrijednosti coilgun_fire() */
#define COILGUN_FIRE_OK          0
#define COILGUN_FIRE_NOT_READY   (-1)     /* nije napunjen, puni se, ili je greska */
#define COILGUN_FIRE_TOO_SOON    (-2)     /* nije proslo 40 s od proslog ispaljivanja */

void            coilgun_init(void);
void            coilgun_update(void);           /* zvati stalno u glavnoj petlji */
void            coilgun_start_charge(void);     /* puni do 40 V i drzi napunjeno */
void            coilgun_stop_charge(void);      /* gasi punjenje (C1 se sam polako prazni) */
int8_t          coilgun_fire(void);             /* COILGUN_FIRE_OK ili razlog odbijanja */
uint16_t        coilgun_get_voltage(void);      /* napon C1 u 0.1 V (prosjek) */
uint16_t        coilgun_get_pin_mv(void);       /* napon na ADC pinu u mV (za kalibraciju) */
bool            coilgun_is_ready(void);         /* napunjen, ne puni se, bez greske, proslo 40 s */
uint32_t        coilgun_ms_until_allowed(void); /* koliko jos do dozvoljenog ispaljivanja (0 = moze) */
coilgun_state_t coilgun_get_state(void);
coilgun_error_t coilgun_get_error(void);
void            coilgun_clear_error(void);      /* vraca u COILGUN_OFF (punjenje ostaje ugaseno) */

#endif
