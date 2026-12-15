/*
 * test_osnova.c - jedinicni test osnovnih drajvera (issue #64)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Sta se provjerava:
 *   tick  - LED na RB0 mijenja stanje svakih 500 ms (period 1 s)
 *   uart  - poruke na USB UART A (9600 8N1), eho svakog primljenog znaka
 *   i2c   - komanda 's': skeniranje adresa 0x08..0x77 (sa JoyCar-om: 0x38 i 0x70)
 *   adc   - komanda 'a': napon na AN15 (RB15) u mV
 *
 * Povezivanje:
 *   - SW12 prekidaci 1 i 2 ON (USB UART A na RF4/RF5), USB kabl na USB UART A
 *   - terminal na racunaru: 9600, 8N1 (npr. mikroC USART Terminal ili PuTTY)
 *   - LED za PORTB ukljucene
 *   - I2C (samo za 's'): RG2 -> P19 (SCL), RG3 -> P20 (SDA), GND -> GND JoyCar-a; JoyCar ukljucen
 *   - ADC (samo za 'a'): RB15 zicom na GND (ocekivano ~0 mV) ili na 3.3V (ocekivano ~3300 mV)
 */
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "i2c.h"
#include "adc.h"

#define DBG UART_DEBUG

static void i2c_skeniranje(void)
{
    uint8_t nadjeno = 0;
    uart_puts(DBG, "I2C skeniranje: ");
    for (uint8_t a = 0x08; a <= 0x77; a++) {
        if (i2c_probe(a)) {
            uart_puts(DBG, "0x");
            uart_put_hex8(DBG, a);
            uart_putc(DBG, ' ');
            nadjeno++;
        }
    }
    if (!nadjeno) uart_puts(DBG, "nijedan uredjaj (JoyCar ukljucen? zice?)");
    uart_puts(DBG, "\r\n");
}

static void adc_mjerenje(void)
{
    uint16_t raw = adc_read_raw(TEST_ADC_CH);
    uart_puts(DBG, "ADC AN");
    uart_put_u32(DBG, TEST_ADC_CH);
    if (raw == ADC_ERR) { uart_puts(DBG, ": greska (nema rezultata)\r\n"); return; }
    uart_puts(DBG, ": ");
    uart_put_u32(DBG, raw);
    uart_puts(DBG, " / 4095 = ");
    uart_put_u32(DBG, adc_read_mv(TEST_ADC_CH));
    uart_puts(DBG, " mV\r\n");
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    i2c_init(I2C_HZ);
    adc_init();
    adc_enable_pin(TEST_ADC_CH);

    uart_puts(DBG, "\r\n=== Vihor: test osnovnih drajvera (#64) ===\r\n");
    uart_puts(DBG, "s = I2C skeniranje, a = ADC (AN15), ostalo = eho\r\n");

    uint32_t t_led = tick_ms();
    uint32_t t_sek = tick_ms();
    uint32_t sekunde = 0;

    while (1) {
        /* tick: LED svakih 500 ms, bez cekanja u petlji */
        if (tick_elapsed(t_led, 500)) {
            t_led += 500;
            LED_TOGGLE();
        }

        /* svakih 10 s ispis vremena (provjera da je tick tacan: uporediti sa satom) */
        if (tick_elapsed(t_sek, 1000)) {
            t_sek += 1000;
            if (++sekunde % 10 == 0) {
                uart_puts(DBG, "t = ");
                uart_put_u32(DBG, sekunde);
                uart_puts(DBG, " s\r\n");
            }
        }

        /* uart: komande i eho */
        int16_t c = uart_getc(DBG);
        if (c >= 0) {
            if (c == 's') i2c_skeniranje();
            else if (c == 'a') adc_mjerenje();
            else if (c >= 0x20 && c <= 0x7E) uart_putc(DBG, (char)c);   /* samo obicni znakovi: kontrolni znakovi bi napravili petlju sa terminalom */
        }
    }
    return 0;
}
