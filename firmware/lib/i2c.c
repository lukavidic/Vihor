/*
 * i2c.c - I2C1 master za dsPIC33F
 *
 * Brzina: I2C1BRG = Fcy / Fscl - Fcy / 10 000 000 - 1
 *   100 kHz pri Fcy = 3.685 MHz -> 35 (~101 kHz),  400 kHz -> 8
 *
 * Oporavak magistrale (i2c_bus_clear): standardni postupak iz I2C specifikacije
 * (NXP UM10204, "bus clear"): 9 impulsa na SCL, pa STOP.
 */
#include "board.h"
#include <libpic30.h>    /* __delay32 */
#include "tick.h"
#include "i2c.h"

/* Ceka da uslov postane tacan; ako ne postane za I2C_TIMEOUT_MS, resetuje modul i vraca gresku. */
#define WAIT_UNTIL(cond)                                               \
    do {                                                               \
        uint32_t _t0 = tick_ms();                                      \
        while (!(cond)) {                                              \
            if (tick_elapsed(_t0, I2C_TIMEOUT_MS)) {                   \
                i2c_recover();                                         \
                return I2C_ERR_TIMEOUT;                                \
            }                                                          \
        }                                                              \
    } while (0)

static uint16_t saved_brg;

static uint16_t saved_con;

/* pola periode SCL-a pri oporavku: 5 us (~100 kHz) */
static void half_bit(void)
{
    __delay32(FCY / 200000UL + 1);
}

/* SCL pusten na 1; uredjaj smije kratko drzati SCL na 0 (clock stretching), najvise ~100 us */
static void scl_release(void)
{
    I2C_SCL_TRIS = 1;
    for (uint8_t k = 0; k < 20 && !I2C_SCL_PORT; k++) half_bit();
}

int8_t i2c_bus_clear(void)
{

    I2C1CONbits.I2CEN = 0;          /* modul iskljucen: pinovi su obicni portovi */
    I2C_SCL_LAT = 0;
    I2C_SDA_LAT = 0;
    I2C_SDA_TRIS = 1;               /* SDA pusten */
    scl_release();
    half_bit();
    if (!I2C_SCL_PORT) return I2C_ERR_BUS;  /* SCL na 0: nema pull-up-a (JoyCar iskljucen), nema smisla klikati */

    bool bila_zaglavljena = !I2C_SDA_PORT;

    /* Uvijek 9 impulsa: uredjaj koji je usred slanja bajta zavrsi ga i na 9. taktu vidi NACK
       (SDA pusten), pa prestane slati. Ne staje se cim SDA postane 1, jer to moze biti
       samo bit 1 usred bajta (test 16.12.2026: tada STOP ne prodje). */
    for (uint8_t k = 0; k < 9; k++) {
        I2C_SCL_TRIS = 0;           /* SCL = 0 */
        half_bit();
        scl_release();              /* SCL = 1 */
        half_bit();
    }

    /* STOP: SDA 0 -> 1 dok je SCL = 1 */
    I2C_SCL_TRIS = 0;
    half_bit();
    I2C_SDA_TRIS = 0;
    half_bit();
    scl_release();
    half_bit();
    I2C_SDA_TRIS = 1;
    half_bit();

    if (!(I2C_SDA_PORT && I2C_SCL_PORT)) return I2C_ERR_BUS;
    return bila_zaglavljena ? 1 : 0;
}

static void i2c_recover(void)
{
    i2c_bus_clear();                /* gasi modul i oslobadja magistralu */
    I2C1CON = saved_con;            /* modul je jos iskljucen (I2CEN = 0 u saved_con) */
    I2C1STAT = 0;                   /* brise BCL, IWCOL */
    I2C1BRG = saved_brg;
    I2C1CONbits.I2CEN = 1;
}

int8_t i2c_init(uint32_t hz)
{
    saved_brg = (uint16_t)(FCY / hz - FCY / 10000000UL - 1UL);
    I2C1CON = 0;
    I2C1CONbits.DISSLW = (hz <= 100000UL) ? 1 : 0;   /* kontrola nagiba samo za 400 kHz */
    saved_con = I2C1CON;
    I2C1BRG = saved_brg;
    I2C1STAT = 0;
    int8_t r = i2c_bus_clear();     /* npr. MCU resetovan usred citanja: uredjaj jos drzi SDA */
    I2C1CONbits.I2CEN = 1;
    return r;
}

static int8_t bus_idle(void)
{
    /* SEN, RSEN, PEN, RCEN, ACKEN = 0 i nema slanja u toku */
    WAIT_UNTIL(((I2C1CON & 0x001F) == 0) && !I2C1STATbits.TRSTAT);
    return I2C_OK;
}

static int8_t start(void)
{
    /* Prije START-a magistrala mora biti slobodna (SCL = 1, SDA = 1) i modul ukljucen.
       Inace (npr. uredjaj drzi SDA na 0) prvo oporavak; bez ovoga iskljucen modul
       "potvrdi" svaku adresu, jer nema ni timeout-a ni kolizije. */
    if (!I2C1CONbits.I2CEN || !I2C_SDA_PORT || !I2C_SCL_PORT) i2c_recover();
    int8_t r = bus_idle();
    if (r) return r;
    I2C1CONbits.SEN = 1;
    WAIT_UNTIL(!I2C1CONbits.SEN);
    if (I2C1STATbits.BCL) { i2c_recover(); return I2C_ERR_BUS; }
    return I2C_OK;
}

static int8_t restart(void)
{
    int8_t r = bus_idle();
    if (r) return r;
    I2C1CONbits.RSEN = 1;
    WAIT_UNTIL(!I2C1CONbits.RSEN);
    return I2C_OK;
}

static int8_t stop(void)
{
    int8_t r = bus_idle();
    if (r) return r;
    I2C1CONbits.PEN = 1;
    WAIT_UNTIL(!I2C1CONbits.PEN);
    return I2C_OK;
}

static int8_t send_byte(uint8_t b)
{
    I2C1TRN = b;
    if (I2C1STATbits.IWCOL) { I2C1STATbits.IWCOL = 0; i2c_recover(); return I2C_ERR_BUS; }
    WAIT_UNTIL(!I2C1STATbits.TRSTAT);               /* bajt poslan i primljen ACK/NACK */
    if (I2C1STATbits.BCL) { i2c_recover(); return I2C_ERR_BUS; }
    return I2C1STATbits.ACKSTAT ? I2C_ERR_NACK : I2C_OK;
}

static int8_t recv_byte(uint8_t *b, bool last)
{
    int8_t r = bus_idle();
    if (r) return r;
    I2C1CONbits.RCEN = 1;
    WAIT_UNTIL(!I2C1CONbits.RCEN);
    *b = (uint8_t)I2C1RCV;
    I2C1CONbits.ACKDT = last ? 1 : 0;               /* zadnji bajt: NACK */
    I2C1CONbits.ACKEN = 1;
    WAIT_UNTIL(!I2C1CONbits.ACKEN);
    return I2C_OK;
}

/* Salje adresu i podatke; zatvara transakciju sa STOP osim ako je keep_open. */
static int8_t write_part(uint8_t addr, const uint8_t *data, uint8_t len, bool keep_open)
{
    int8_t r = start();
    if (r) return r;
    r = send_byte((uint8_t)(addr << 1));            /* R/W = 0: upis */
    for (uint8_t k = 0; r == I2C_OK && k < len; k++) r = send_byte(data[k]);
    if (r != I2C_OK || !keep_open) {
        int8_t s = stop();
        if (r == I2C_OK) r = s;
    }
    return r;
}

static int8_t read_part(uint8_t addr, uint8_t *data, uint8_t len)
{
    int8_t r = send_byte((uint8_t)((addr << 1) | 1)); /* R/W = 1: citanje */
    for (uint8_t k = 0; r == I2C_OK && k < len; k++) r = recv_byte(&data[k], k == len - 1);
    int8_t s = stop();
    return (r == I2C_OK) ? s : r;
}

int8_t i2c_write(uint8_t addr, const uint8_t *data, uint8_t len)
{
    return write_part(addr, data, len, false);
}

int8_t i2c_read(uint8_t addr, uint8_t *data, uint8_t len)
{
    int8_t r = start();
    if (r) return r;
    return read_part(addr, data, len);
}

int8_t i2c_write_read(uint8_t addr, const uint8_t *wdata, uint8_t wlen,
                      uint8_t *rdata, uint8_t rlen)
{
    int8_t r = write_part(addr, wdata, wlen, true);
    if (r) return r;
    r = restart();
    if (r) return r;
    return read_part(addr, rdata, rlen);
}

bool i2c_probe(uint8_t addr)
{
    return i2c_write(addr, 0, 0) == I2C_OK;         /* samo adresa: ACK znaci da uredjaj postoji */
}
