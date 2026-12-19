/*
 * turret.c - servo SG90 kule, PWM 50 Hz preko output compare modula
 *
 * EasyPIC (dsPIC33F): Timer2 broji periodu, OC6 (pin RD5) daje impuls.
 *   OC6 je izabran jer su pinovi RD0-RD4 (moduli OC1-OC5) zauzeti za HC-SR04 i top,
 *   a Timer3 koristi HC-SR04.
 *   Fcy = 3.685 MHz (FRC), djelitelj 1:8 -> 460.6 kHz, jedan korak = 2.17 us
 *   PR2 = 20000 us / 2.17 us - 1 = 9212        (perioda 20 ms)
 *   OC6RS = sirina impulsa / 2.17 us            (1500 us -> 691)
 * Brojevi se racunaju iz FCY (board.h), pa vrijede i ako se takt promijeni.
 * U PWM modu OC6 drzi pin na 1 od pocetka periode dok TMR2 ne dostigne OC6R,
 * a nova vrijednost iz OC6RS se preuzima tek na kraju periode, pa promjena
 * ugla nikad ne napravi skracen ili produzen impuls.
 */
#include "board.h"
#include "tick.h"
#include "turret.h"

/* Broj koraka Timer2 (djelitelj 1:8) za zadato vrijeme u us: us * FCY / 8 / 1000000.
   Racuna se kao us * (FCY / 1000) / 8000 da proizvod stane u 32 bita:
   najvise 20000 us * 3685 = 73.7 miliona. (us * FCY / 8 bi za 20000 us dao 9.2 milijarde,
   sto na dsPIC-u prelazi 32 bita i daje pogresnu periodu.) */
#define US_TO_TICKS(us) ((uint16_t)(((uint32_t)(us) * (FCY / 1000UL) + 4000UL) / 8000UL))

static int16_t  angle = 0;
static uint16_t pulse_us = TURRET_CENTER_US;
static uint32_t t_move = 0;
static uint16_t settle_ms = 0;

static void hw_set_pulse(uint16_t us)
{
#if defined(BOARD_EASYPIC)
    OC6RS = US_TO_TICKS(us);        /* preuzima se na pocetku sljedece periode */
#else
#error "turret: podesavanje PWM-a za plocu Vihor (RB14) jos nije napisano"
#endif
}

void turret_init(void)
{
    angle = 0;
    pulse_us = TURRET_CENTER_US;

#if defined(BOARD_EASYPIC)
    SERVO_LAT = 0;
    SERVO_TRIS = 0;                 /* RD5 izlaz */

    T2CON = 0;                      /* Timer2 zaustavljen, unutrasnji takt */
    T2CONbits.TCKPS = 1;            /* djelitelj 1:8 */
    TMR2 = 0;
    PR2 = US_TO_TICKS(TURRET_PERIOD_US) - 1U;

    OC6CON = 0;                     /* OC6 iskljucen */
    OC6R  = US_TO_TICKS(pulse_us);  /* prvi impuls */
    OC6RS = US_TO_TICKS(pulse_us);
    OC6CONbits.OCTSEL = 0;          /* vremenska baza: Timer2 */
    OC6CONbits.OCM = 6;             /* 110 = PWM bez fault ulaza */

    T2CONbits.TON = 1;
#else
#error "turret: podesavanje PWM-a za plocu Vihor (RB14) jos nije napisano"
#endif

    t_move = tick_ms();
    settle_ms = (uint16_t)(TURRET_MAX_DEG * TURRET_MS_PER_DEG + TURRET_SETTLE_MS);  /* nepoznat pocetni polozaj */
}

/* Postavlja impuls i racuna koliko ce servo putovati. */
static void move_to(uint16_t us)
{
    uint16_t diff = (us > pulse_us) ? (us - pulse_us) : (pulse_us - us);
    uint16_t deg = (uint16_t)(((uint32_t)diff * 10UL) / TURRET_US_PER_DEG_X10);

    pulse_us = us;
    hw_set_pulse(us);

    /* ako se servo jos krece, novo vrijeme se racuna od sada */
    t_move = tick_ms();
    settle_ms = (uint16_t)(deg * TURRET_MS_PER_DEG + TURRET_SETTLE_MS);
}

static uint16_t angle_to_us(int16_t deg)
{
    int32_t us = (int32_t)TURRET_CENTER_US + ((int32_t)deg * TURRET_US_PER_DEG_X10) / 10;
    if (us < (int32_t)TURRET_MIN_US) us = TURRET_MIN_US;
    if (us > (int32_t)TURRET_MAX_US) us = TURRET_MAX_US;
    return (uint16_t)us;
}

int8_t turret_set_angle(int16_t deg)
{
    int8_t r = TURRET_OK;
    if (deg < TURRET_MIN_DEG) { deg = TURRET_MIN_DEG; r = TURRET_ERR_RANGE; }
    if (deg > TURRET_MAX_DEG) { deg = TURRET_MAX_DEG; r = TURRET_ERR_RANGE; }
    angle = deg;
    move_to(angle_to_us(deg));
    return r;
}

int16_t turret_get_angle(void)
{
    return angle;
}

int8_t turret_scan_step(int8_t direction)
{
    int16_t next = (int16_t)(angle + ((direction >= 0) ? TURRET_SCAN_STEP_DEG : -TURRET_SCAN_STEP_DEG));
    if (turret_set_angle(next) != TURRET_OK) return TURRET_AT_LIMIT;   /* presao bi kraj */
    if (next == TURRET_MIN_DEG || next == TURRET_MAX_DEG) return TURRET_AT_LIMIT;
    return TURRET_OK;
}

bool turret_is_settled(void)
{
    return tick_elapsed(t_move, settle_ms);
}

void turret_set_pulse_us(uint16_t us)
{
    if (us < TURRET_MIN_US) us = TURRET_MIN_US;
    if (us > TURRET_MAX_US) us = TURRET_MAX_US;
    /* ugao koji odgovara impulsu (zaokruzeno), da turret_get_angle() ostane tacan */
    int32_t d = (((int32_t)us - (int32_t)TURRET_CENTER_US) * 10L);
    angle = (int16_t)((d >= 0 ? d + TURRET_US_PER_DEG_X10 / 2 : d - TURRET_US_PER_DEG_X10 / 2)
                      / TURRET_US_PER_DEG_X10);
    move_to(us);
}

uint16_t turret_get_pulse_us(void)
{
    return pulse_us;
}
