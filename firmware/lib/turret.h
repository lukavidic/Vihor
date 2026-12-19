/*
 * turret.h - servo SG90 kule (PWM 50 Hz)
 *
 * Ugao se zadaje u stepenima u odnosu na sredinu:
 *   0 = sredina, negativno = jedna strana, pozitivno = druga strana.
 * Izmjereno (EasyPIC, 17.12.2026): impulsi 0.5 i 2.5 ms daju suprotne polozaje (180 stepeni),
 * sto odgovara datasheetu SG90. Opseg je -90 .. +90 stepeni, a 1 stepen je oko 11.1 us.
 *
 * PWM radi hardverski (tajmer + output compare), pa nijedna funkcija ne ceka.
 *
 *   turret_init();                   // sredina
 *   turret_set_angle(20);            // 20 stepeni
 *   if (turret_is_settled()) { ... } // servo je stigao, moze se mjeriti
 */
#ifndef TURRET_H
#define TURRET_H

#include <stdint.h>
#include <stdbool.h>

#define TURRET_MIN_DEG        (-90)    /* krajnji uglovi */
#define TURRET_MAX_DEG          90
#define TURRET_CENTER_US      1500U    /* impuls za sredinu */
#define TURRET_US_PER_DEG_X10  111     /* 11.1 us po stepenu (2000 us / 180 stepeni, izmjereno) */
#define TURRET_MIN_US          500U    /* granice impulsa (zastita servoa) */
#define TURRET_MAX_US         2500U
#define TURRET_PERIOD_US     20000U    /* 50 Hz */
#define TURRET_SCAN_STEP_DEG     5     /* korak pretrage */
#define TURRET_MS_PER_DEG        3     /* procjena brzine (SG90: 0.1 s / 60 stepeni, uz rezervu) */
#define TURRET_SETTLE_MS        30     /* dodatno vrijeme da se servo smiri */

#define TURRET_OK                0
#define TURRET_AT_LIMIT          1     /* turret_scan_step: dosao do kraja */
#define TURRET_ERR_RANGE        -1     /* trazeni ugao je van opsega, postavljen je krajnji */

void     turret_init(void);                    /* PWM 50 Hz, servo na sredinu */
int8_t   turret_set_angle(int16_t deg);         /* TURRET_OK ili TURRET_ERR_RANGE */
int16_t  turret_get_angle(void);                /* zadnji zadati ugao */
int8_t   turret_scan_step(int8_t direction);    /* +1 ili -1: pomjeri za TURRET_SCAN_STEP_DEG */
bool     turret_is_settled(void);               /* proslo je dovoljno vremena od zadnjeg pomjeranja */
void     turret_set_pulse_us(uint16_t us);      /* direktno sirina impulsa (kalibracija i test) */
uint16_t turret_get_pulse_us(void);

#endif
