/*
 * motors.c - motori JoyCar-a (PWM kontroler 0x70 preko I2C1)
 *
 * Inicijalizacija (iz JoyCar primjera koda, provjereno testom):
 *   [0x00, 0x01]  MODE1 = normalan rad (bez sleep moda)
 *   [0xE8, 0xAA]  LEDOUT (0x08, uz auto-inkrement) = sva 4 izlaza pod PWM kontrolom
 * Brzina: jedna poruka [registar, vrijednost] po kanalu (0x02-0x05).
 */
#include "board.h"
#include "i2c.h"
#include "motors.h"

#define REG_MODE1     0x00
#define REG_LEDOUT_AI 0xE8
#define REG_PWM0      0x02    /* desni nazad */
#define REG_PWM1      0x03    /* desni naprijed */
#define REG_PWM2      0x04    /* lijevi nazad */
#define REG_PWM3      0x05    /* lijevi naprijed */

static uint8_t limit = 100;
static int8_t  cur_l = 0, cur_r = 0;
static uint8_t last_pwm[4] = {0, 0, 0, 0};
static bool    cache_ok = false;     /* false: sljedeci upis ide sigurno na I2C */
static int8_t  last_err = I2C_OK;

static int8_t write_reg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_write(MOTORS_I2C_ADDR, buf, 2);
}

/* Upis sva 4 kanala; preskace se ako je isto kao zadnji uspjesan upis. */
static int8_t write_pwm(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3)
{
    uint8_t p[4] = {p0, p1, p2, p3};
    if (cache_ok && p[0] == last_pwm[0] && p[1] == last_pwm[1] &&
        p[2] == last_pwm[2] && p[3] == last_pwm[3]) {
        return I2C_OK;
    }
    int8_t r = I2C_OK;
    for (uint8_t k = 0; k < 4 && r == I2C_OK; k++) r = write_reg(REG_PWM0 + k, p[k]);
    last_err = r;
    cache_ok = (r == I2C_OK);
    if (cache_ok) for (uint8_t k = 0; k < 4; k++) last_pwm[k] = p[k];
    return r;
}

/* Procenat (1-100) -> PWM (MOTORS_PWM_MIN-255), uz kompenzaciju motora */
static uint8_t pct_to_pwm(uint8_t pct, uint8_t bias)
{
    if (pct == 0) return 0;
    if (pct > 100) pct = 100;
    uint16_t pwm = MOTORS_PWM_MIN +
                   (uint16_t)(((uint32_t)(MOTORS_PWM_MAX - MOTORS_PWM_MIN) * (pct - 1)) / 99UL);
    pwm = (uint16_t)((pwm * (100U - bias)) / 100U);
    if (pwm < MOTORS_PWM_MIN) pwm = MOTORS_PWM_MIN;   /* kompenzacija ne smije spustiti ispod praga */
    return (uint8_t)pwm;
}

static int8_t clamp(int8_t s)
{
    if (s > (int8_t)limit) return (int8_t)limit;
    if (s < -(int8_t)limit) return (int8_t)-limit;
    return s;
}

int8_t motors_init(void)
{
    cache_ok = false;
    cur_l = cur_r = 0;
    int8_t r = write_reg(REG_MODE1, 0x01);
    if (r == I2C_OK) r = write_reg(REG_LEDOUT_AI, 0xAA);
    if (r == I2C_OK) r = write_pwm(0, 0, 0, 0);
    last_err = r;
    return r;
}

int8_t motors_drive(int8_t speed_l, int8_t speed_r)
{
    if (speed_l < -100) speed_l = -100;
    if (speed_l > 100) speed_l = 100;
    if (speed_r < -100) speed_r = -100;
    if (speed_r > 100) speed_r = 100;
    speed_l = clamp(speed_l);
    speed_r = clamp(speed_r);

    uint8_t r_fwd = 0, r_back = 0, l_fwd = 0, l_back = 0;
    if (speed_r > 0) r_fwd = pct_to_pwm((uint8_t)speed_r, MOTORS_BIAS_R);
    else if (speed_r < 0) r_back = pct_to_pwm((uint8_t)(-speed_r), MOTORS_BIAS_R);
    if (speed_l > 0) l_fwd = pct_to_pwm((uint8_t)speed_l, MOTORS_BIAS_L);
    else if (speed_l < 0) l_back = pct_to_pwm((uint8_t)(-speed_l), MOTORS_BIAS_L);

    int8_t r = write_pwm(r_back, r_fwd, l_back, l_fwd);
    if (r == I2C_OK) { cur_l = speed_l; cur_r = speed_r; }
    return r;
}

int8_t motors_stop(void)
{
    int8_t r = write_pwm(0, 0, 0, 0);
    if (r == I2C_OK) { cur_l = 0; cur_r = 0; }
    return r;
}

int8_t motors_brake(void)
{
    int8_t r = write_pwm(255, 255, 255, 255);
    if (r == I2C_OK) { cur_l = 0; cur_r = 0; }
    return r;
}

void motors_set_limit(uint8_t max_percent)
{
    limit = (max_percent > 100) ? 100 : max_percent;
}

uint8_t motors_get_limit(void) { return limit; }

void motors_get_speed(int8_t *speed_l, int8_t *speed_r)
{
    if (speed_l) *speed_l = cur_l;
    if (speed_r) *speed_r = cur_r;
}

int8_t motors_last_error(void) { return last_err; }

int8_t motors_set_raw(uint8_t r_back, uint8_t r_fwd, uint8_t l_back, uint8_t l_fwd)
{
    cache_ok = false;                       /* uvijek salje (test) */
    return write_pwm(r_back, r_fwd, l_back, l_fwd);
}
