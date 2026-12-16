/*
 * obstacle.c - HC-SR04: TRIG impuls, ECHO mjeren prekidom (INTx ili promjena stanja, izbor u board.h) i Timer3-om
 */
#include "board.h"
#include <libpic30.h>    /* __delay32 */
#include "tick.h"
#include "obstacle.h"

#define ST_IDLE 0
#define ST_WAIT 1

static volatile uint16_t t_rise;
static volatile uint16_t width;          /* trajanje ECHO u tickovima Timer3 (Fcy/8) */
static volatile bool     got_rise;
static volatile bool     done;

static uint8_t  state = ST_IDLE;
static uint32_t t_start;
static uint32_t t_last;
static uint16_t hist[3] = {OBSTACLE_NO_ECHO, OBSTACLE_NO_ECHO, OBSTACLE_NO_ECHO};
static uint8_t  i_hist = 0;
static uint16_t raw_mm = OBSTACLE_NO_ECHO;
static uint16_t dist_mm = OBSTACLE_NO_ECHO;
static uint16_t n_err = 0;
static bool     ok = false;
#define IFS_CLEAR() (OBST_INT_IF = 0)
static uint16_t n_trig = 0, n_skip = 0, n_meas = 0;
static volatile uint16_t n_isr = 0;

#if defined(OBST_USE_CN)
/* Change Notification: prekid na svaku promjenu, nivo pina kaze koja je ivica */
void __attribute__((interrupt, no_auto_psv)) OBST_INT_ISR(void)
{
    uint16_t t = TMR3;
    bool level = OBST_ECHO_PORT;          /* citanje porta ujedno brise uslov promjene */
    n_isr++;
    IFS_CLEAR();
    if (done) return;
    if (level && !got_rise) {
        t_rise = t;
        got_rise = true;
    } else if (!level && got_rise) {
        width = (uint16_t)(t - t_rise);
        done = true;
        OBST_CN_EN = 0;
    }
}
#define ARM()     do { (void)OBST_ECHO_PORT; IFS_CLEAR(); OBST_CN_EN = 1; OBST_INT_IE = 1; } while (0)
#define DISARM()  do { OBST_CN_EN = 0; } while (0)
#else
/* Vanjski prekid INTx: prvo rastuca, pa silazna ivica */
void __attribute__((interrupt, no_auto_psv)) OBST_INT_ISR(void)
{
    uint16_t t = TMR3;
    n_isr++;
    if (!got_rise) {
        t_rise = t;
        got_rise = true;
        OBST_INT_EP = 1;                  /* sljedeca: silazna ivica */
    } else {
        width = (uint16_t)(t - t_rise);   /* tacno i kad Timer3 predje preko 0xFFFF */
        done = true;
        OBST_INT_IE = 0;
    }
    IFS_CLEAR();                          /* promjena ivice moze sama postaviti zastavicu */
}
#define ARM()     do { OBST_INT_EP = 0; IFS_CLEAR(); OBST_INT_IE = 1; } while (0)
#define DISARM()  do { OBST_INT_IE = 0; } while (0)
#endif

/* tickovi (Fcy/8) -> mm: zvuk 343 m/s, put tamo i nazad -> 0.1715 mm/us */
static uint16_t ticks_to_mm(uint16_t ticks)
{
    uint32_t mm = ((uint32_t)ticks * 1372UL) / (FCY / 1000UL);
    return (mm > 0xFFFEUL) ? 0xFFFEU : (uint16_t)mm;
}

static uint16_t median3(uint16_t a, uint16_t b, uint16_t c)
{
    if (a > b) { uint16_t t = a; a = b; b = t; }
    if (b > c) { b = c; }
    return (a > b) ? a : b;
}

static void store(uint16_t mm)
{
    raw_mm = mm;
    hist[i_hist] = mm;
    i_hist = (uint8_t)((i_hist + 1) % 3);
    dist_mm = median3(hist[0], hist[1], hist[2]);
}

static void start_measurement(void)
{
    t_last = tick_ms();
    if (OBST_ECHO_PORT) { n_skip++; return; }   /* ECHO jos traje od proslog puta: preskoci */
    n_trig++;

    got_rise = false;
    done = false;
    ARM();

    OBST_TRIG_LAT = 1;
    __delay32(FCY / 50000UL + 1);         /* 20 us (datasheet: najmanje 10 us; signal prolazi kroz JoyCar ploču) */
    OBST_TRIG_LAT = 0;

    t_start = tick_ms();
    state = ST_WAIT;
}

void obstacle_init(void)
{
    OBST_TRIG_LAT = 0;
    OBST_TRIG_TRIS = 0;
    OBST_ECHO_TRIS = 1;

    T3CON = 0;
    T3CONbits.TCKPS = 1;                  /* 1:8 */
    TMR3 = 0;
    PR3 = 0xFFFF;                         /* slobodno brojanje */
    T3CONbits.TON = 1;

    OBST_INT_IP = 5;                  /* iznad tick-a (4), da ivice budu tacne */
    DISARM();
    IFS_CLEAR();
#if defined(OBST_USE_CN)
    OBST_INT_IE = 1;                  /* CN prekid je uvijek dozvoljen, pin se ukljucuje sa ARM() */
#endif

    state = ST_IDLE;
    t_last = tick_ms() - OBSTACLE_PERIOD_MS;   /* prvo mjerenje odmah */
}

int8_t obstacle_update(void)
{
    int8_t r = 0;

    if (state == ST_WAIT) {
        if (done) {
            uint16_t mm = ticks_to_mm(width);
            if (mm > OBSTACLE_MAX_MM) mm = OBSTACLE_NO_ECHO;
            else if (mm < OBSTACLE_MIN_MM) mm = OBSTACLE_MIN_MM;
            store(mm);
            n_meas++;
            ok = true;
            state = ST_IDLE;
        } else if (tick_elapsed(t_start, OBSTACLE_TIMEOUT_MS)) {
            DISARM();
            n_err++;
            ok = false;
            state = ST_IDLE;
            r = OBSTACLE_ERR_TIMEOUT;
        }
    }

    if (state == ST_IDLE && tick_elapsed(t_last, OBSTACLE_PERIOD_MS)) {
        start_measurement();
    }
    return r;
}

uint16_t obstacle_get_distance_mm(void) { return dist_mm; }
uint16_t obstacle_get_raw_mm(void)      { return raw_mm; }
bool     obstacle_is_ok(void)           { return ok; }
uint16_t obstacle_get_error_count(void) { return n_err; }
bool     obstacle_echo_level(void)      { return OBST_ECHO_PORT; }

void obstacle_get_stats(uint16_t *meas, uint16_t *trig, uint16_t *skip, uint16_t *isr)
{
    if (meas) *meas = n_meas;
    if (trig) *trig = n_trig;
    if (skip) *skip = n_skip;
    if (isr)  *isr = n_isr;
}

bool obstacle_is_triggered(uint16_t threshold_mm)
{
    return ok && dist_mm != OBSTACLE_NO_ECHO && dist_mm <= threshold_mm;
}
