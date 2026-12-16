/*
 * obstacle.h - udaljenost do prepreke, ultrazvucni senzor HC-SR04 (JoyCar US zaglavlje)
 *
 * Princip: impuls na TRIG (najmanje 10 us, ovdje 20 us) pokrece mjerenje; senzor posalje ultrazvuk i drzi ECHO
 * na 1 onoliko dugo koliko je zvuku trebalo do prepreke i nazad (58 us po cm).
 * Bez prepreke u dometu ECHO traje oko 38 ms.
 *
 * Mjerenje impulsa: vanjski prekid (INTx, izbor u board.h) na ECHO (prva ivica gore, druga dole) + Timer3 koji
 * slobodno broji (Fcy/8). Timer1 koristi tick, a Timer2 ostaje slobodan (npr. za servo).
 *
 * Rad bez blokiranja: obstacle_update() se poziva u glavnoj petlji; novo mjerenje krece
 * svakih OBSTACLE_PERIOD_MS (datasheet preporucuje bar 60 ms izmedju mjerenja).
 * Jedino cekanje je impuls na TRIG (20 us).
 *
 * Udaljenost je medijan zadnja 3 mjerenja (izbacuje pojedinacna pogresna ocitavanja).
 *
 * Potrebno prije upotrebe: board_init(), tick_init().
 */
#ifndef OBSTACLE_H
#define OBSTACLE_H

#include <stdint.h>
#include <stdbool.h>

#define OBSTACLE_PERIOD_MS    60U     /* razmak izmedju mjerenja */
#define OBSTACLE_TIMEOUT_MS   50U     /* ECHO mora zavrsiti za ovoliko (bez prepreke traje ~38 ms) */
#define OBSTACLE_MIN_MM       20U     /* HC-SR04: 2 cm - 4 m */
#define OBSTACLE_MAX_MM       4000U
#define OBSTACLE_NO_ECHO      0xFFFFU /* nista u dometu (ili jos nema mjerenja) */

#define OBSTACLE_ERR_TIMEOUT  (-1)    /* ECHO impuls nije stigao: senzor nije spojen ili nema napajanja */

void     obstacle_init(void);                          /* pinovi, Timer3, prekid */
int8_t   obstacle_update(void);                        /* zvati stalno; 0 = OK, OBSTACLE_ERR_TIMEOUT */
uint16_t obstacle_get_distance_mm(void);               /* medijan zadnja 3 mjerenja, ili OBSTACLE_NO_ECHO */
uint16_t obstacle_get_raw_mm(void);                    /* zadnje pojedinacno mjerenje */
bool     obstacle_is_triggered(uint16_t threshold_mm); /* prepreka bliza od praga (false ako senzor ne radi) */
bool     obstacle_is_ok(void);                         /* false ako zadnje mjerenje nije dobilo ECHO */
uint16_t obstacle_get_error_count(void);

/* Za testove: trenutni nivo ECHO pina i brojaci (uspjesna mjerenja, pokrenuta mjerenja,
   preskocena jer je ECHO bio na 1, broj prekida) */
bool     obstacle_echo_level(void);
void     obstacle_get_stats(uint16_t *meas, uint16_t *trig, uint16_t *skip, uint16_t *isr);

#endif
