/*
 * test_target.c - jedinicni test biblioteke target, IR Distance Click (issue #68)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Povezivanje:
 *   - IR Distance Click u mikroBUS 1: OUT (pin AN) -> RB8/AN8, EN (pin RST) -> RC1
 *     (ili zicama: AN -> AN, RST -> RST, 3.3V -> 3.3V, GND -> GND na mikroBUS 1)
 *   - na Click-u jumperi PWR SEL na 3V3 (svi na istoj strani)
 *   - LED-ovi za PORTB i pull-up/pull-down prekidaci za PORTB i PORTC iskljuceni
 *   - SW12 prekidaci 1 i 2 ON (USB UART A), terminal 9600 8N1
 *
 * Ispis svakih 500 ms: filtriran napon na OUT i udaljenost ili "nema mete".
 * Svakih 10 s: broj prolaza glavne petlje u sekundi i broj ADC gresaka.
 * Komande:
 *   e = ukljuci senzor (EN = 1)      d = iskljuci senzor (EN = 0)
 *   p = zaustavi / nastavi ispis     m = jedan ispis odmah
 */
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "adc.h"
#include "target.h"

#define DBG UART_DEBUG

static void ispis(void)
{
    if (!target_is_enabled()) {
        /* senzor iskljucen: direktno mjerenje pokazuje da je izlaz pao na 0 V */
        uart_puts(DBG, "senzor iskljucen, OUT = ");
        uart_put_u32(DBG, adc_read_mv(IR_ADC_CH));
        uart_puts(DBG, " mV\r\n");
        return;
    }
    uint16_t mv = target_get_mv();
    if (mv == TARGET_NONE) {
        uart_puts(DBG, "senzor se pokrece...\r\n");
        return;
    }
    uart_puts(DBG, "napon = ");
    uart_put_u32(DBG, mv);
    uart_puts(DBG, " mV   ");
    uint16_t mm = target_get_distance_mm();
    if (mm == TARGET_NONE) {
        uart_puts(DBG, "nema mete (tabela bi dala ");
        uart_put_u32(DBG, target_mv_to_mm(mv));
        uart_puts(DBG, " mm)\r\n");
    } else {
        uart_puts(DBG, "udaljenost = ");
        uart_put_u32(DBG, mm);
        uart_puts(DBG, " mm\r\n");
    }
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    adc_init();
    target_init();

    uart_puts(DBG, "\r\n=== Vihor: test IR Distance Click (#68) ===\r\n");
    uart_puts(DBG, "e = ukljuci, d = iskljuci, p = pauza ispisa, m = ispis odmah\r\n");

    uint32_t t_led = tick_ms();
    uint32_t t_ispis = tick_ms();
    uint32_t petlje = 0, sekunde = 0;
    bool ispisuj = true;

    while (1) {
        petlje++;
        if (target_update() != 0) uart_puts(DBG, "greska ADC\r\n");

        if (tick_elapsed(t_led, 1000)) {
            t_led += 1000;
            LED_TOGGLE();
            if (++sekunde % 10 == 0) {
                uart_puts(DBG, "petlji u sekundi: ");
                uart_put_u32(DBG, petlje);
                uart_puts(DBG, ", ADC greske: ");
                uart_put_u32(DBG, target_get_error_count());
                uart_puts(DBG, "\r\n");
            }
            petlje = 0;
        }

        if (ispisuj && tick_elapsed(t_ispis, 500)) {
            t_ispis += 500;
            ispis();
        }

        int16_t c = uart_getc(DBG);
        if (c == 'e')      { target_enable();  uart_puts(DBG, "senzor ukljucen\r\n"); }
        else if (c == 'd') { target_disable(); uart_puts(DBG, "senzor iskljucen\r\n"); }
        else if (c == 'p') { ispisuj = !ispisuj; t_ispis = tick_ms(); }
        else if (c == 'm') ispis();
    }
    return 0;
}
