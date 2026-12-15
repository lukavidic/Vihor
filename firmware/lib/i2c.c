/*
 * i2c.c - I2C1 master za dsPIC33F
 *
 * Brzina: I2C1BRG = Fcy / Fscl - Fcy / 10 000 000 - 1
 *   100 kHz pri Fcy = 3.685 MHz -> 35 (~101 kHz),  400 kHz -> 8
 */
#include "board.h"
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

static void i2c_recover(void)
{
    I2C1CONbits.I2CEN = 0;          /* gasi modul: oslobadja SCL i SDA */
    I2C1STATbits.BCL = 0;
    I2C1STATbits.IWCOL = 0;
    I2C1BRG = saved_brg;
    I2C1CONbits.I2CEN = 1;
}

void i2c_init(uint32_t hz)
{
    saved_brg = (uint16_t)(FCY / hz - FCY / 10000000UL - 1UL);
    I2C1CON = 0;
    I2C1BRG = saved_brg;
    I2C1CONbits.DISSLW = (hz <= 100000UL) ? 1 : 0;   /* kontrola nagiba samo za 400 kHz */
    I2C1STAT = 0;
    I2C1CONbits.I2CEN = 1;
}

static int8_t bus_idle(void)
{
    /* SEN, RSEN, PEN, RCEN, ACKEN = 0 i nema slanja u toku */
    WAIT_UNTIL(((I2C1CON & 0x001F) == 0) && !I2C1STATbits.TRSTAT);
    return I2C_OK;
}

static int8_t start(void)
{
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
