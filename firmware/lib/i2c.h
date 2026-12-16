/*
 * i2c.h - I2C1 master (RG2 = SCL1, RG3 = SDA1 na EasyPIC-u)
 *
 * Svaka operacija ima vremensko ogranicenje (I2C_TIMEOUT_MS), pa program
 * ne zaglavi kad uredjaj ne odgovara ili JoyCar nije ukljucen.
 * Adrese su 7-bitne (npr. 0x70).
 */
#ifndef I2C_H
#define I2C_H

#include <stdint.h>
#include <stdbool.h>

#define I2C_OK            0
#define I2C_ERR_NACK     -1   /* uredjaj nije potvrdio (nema ga ili ne prima) */
#define I2C_ERR_TIMEOUT  -2   /* magistrala zaglavljena */
#define I2C_ERR_BUS      -3   /* kolizija na magistrali */

#define I2C_TIMEOUT_MS    5

int8_t i2c_init(uint32_t hz);                    /* npr. 100000 ili 400000; vraca isto sto i i2c_bus_clear() */
int8_t i2c_write(uint8_t addr, const uint8_t *data, uint8_t len);
int8_t i2c_read(uint8_t addr, uint8_t *data, uint8_t len);
int8_t i2c_write_read(uint8_t addr, const uint8_t *wdata, uint8_t wlen,
                      uint8_t *rdata, uint8_t rlen);              /* npr. upis registra pa citanje */
bool   i2c_probe(uint8_t addr);                                  /* da li uredjaj odgovara */

/* Oporavak magistrale: ako je neki uredjaj ostao usred slanja (npr. MCU resetovan usred
   citanja) i drzi SDA na 0, salje 9 impulsa na SCL (uredjaj zavrsi bajt i vidi NACK), pa STOP.
   Vraca 0 (SDA je bio na 1), 1 (SDA je bio na 0 i oslobodjen) ili I2C_ERR_BUS ako je
   i poslije toga SDA ili SCL na 0 (nema pull-up otpornika, JoyCar iskljucen).
   Poziva se sama u i2c_init() i poslije svake greske (timeout, kolizija). */
int8_t i2c_bus_clear(void);

#endif
