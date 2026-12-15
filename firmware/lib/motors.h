/*
 * motors.h - motori JoyCar-a preko PWM kontrolera na I2C adresi 0x70
 *
 * JoyCar ploca ima 4-kanalni PWM kontroler (vjerovatno PCA9633) koji upravlja
 * drajverima motora. Svaki motor ima dva kanala: jedan za naprijed, jedan za nazad.
 *
 *   registar 0x02 (PWM0) - desni nazad      registar 0x04 (PWM2) - lijevi nazad
 *   registar 0x03 (PWM1) - desni naprijed   registar 0x05 (PWM3) - lijevi naprijed
 *
 * Brzina se zadaje u procentima: -100 (puna brzina nazad) .. 0 (stoji) .. +100 (puna naprijed).
 * Svaka brzina razlicita od 0 pretvara se u PWM iznad praga pokretanja (MOTORS_PWM_MIN),
 * pa i mala brzina pokrece motor.
 *
 * Potrebno prije upotrebe: board_init(), tick_init(), i2c_init().
 */
#ifndef MOTORS_H
#define MOTORS_H

#include <stdint.h>

#define MOTORS_I2C_ADDR   0x70

/* Izmjereno na vozilu (hwsw-interface.md, 4.2): motori krecu od PWM ~80-110;
   test 15.12.2026 (komanda 'k'): oba krecu oko 100. Koristan opseg je 120-255.
   Za 1 % brzine salje se MOTORS_PWM_MIN, za 100 % 255. */
#define MOTORS_PWM_MIN    120
#define MOTORS_PWM_MAX    255

/* Kompenzacija razlike motora u procentima (0 = bez kompenzacije).
   Lijevi motor krece prije desnog, pa se lijevi po potrebi usporava.
   Test 15.12.2026: oba motora krecu oko PWM 100, nekad jedan prije, nekad drugi,
   pa kompenzacija za sada nije potrebna. Provjeriti ponovo na podu. */
#define MOTORS_BIAS_L     0
#define MOTORS_BIAS_R     0

int8_t motors_init(void);                         /* 0 = OK, negativno = I2C greska (i2c.h) */
int8_t motors_drive(int8_t speed_l, int8_t speed_r);  /* -100..100 % za svaki motor */
int8_t motors_stop(void);                         /* svi kanali 0: najbrze zaustavljanje (izmjereno) */
int8_t motors_brake(void);                        /* svi kanali 255: "meko kocenje" iz JoyCar uputstva */
void   motors_set_limit(uint8_t max_percent);     /* najveca dozvoljena brzina (FR-13: 50 % pri slaboj bateriji) */
uint8_t motors_get_limit(void);
void   motors_get_speed(int8_t *speed_l, int8_t *speed_r);  /* zadnja zadata brzina (poslije ogranicenja) */
int8_t motors_last_error(void);                   /* rezultat zadnje I2C komunikacije */

/* Samo za testove: direktan upis sva cetiri PWM kanala (0-255) */
int8_t motors_set_raw(uint8_t r_back, uint8_t r_fwd, uint8_t l_back, uint8_t l_fwd);

#endif
