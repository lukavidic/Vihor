/*
 * test_obstacle.c - jedinicni test biblioteke obstacle, HC-SR04 (issue #67)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Povezivanje (micro:bit NIJE u utoru, HC-SR04 je na US zaglavlju JoyCar-a):
 *   RD0 --[1k]-- JoyCar kontakt P8  (TRIG)
 *   RD4  --[1k]-- JoyCar kontakt P12 (ECHO)   (prekid promjene stanja CN13, vidi board.h)
 *   GND EasyPIC-a -- GND JoyCar-a
 *   JoyCar ukljucen (napaja senzor sa 5 V). LED-ove i pull-up/pull-down prekidace za PORTD iskljuciti.
 *   SW12 prekidaci 1 i 2 ON, terminal na USB UART A, 9600 8N1.
 *
 * Ispis svakih 250 ms: zadnje mjerenje, medijan, prepreka bliza od 20 cm, broj gresaka.
 * Komande:
 *   +/- prag za "PREPREKA" +-50 mm
 *   s   statistika (mjerenja, greske, pokretanja, preskakanja, prekidi, nivo ECHO)
 *   p   pauza ispisa (da se lakse procita)
 *   h/l PROVJERA PINA: ECHO pin postaje izlaz 1 (h) ili 0 (l), da se multimetrom nadje
 *       na zaglavlju. ZICU SA P12 PRIJE TOGA SKINUTI! i = ECHO pin ponovo ulaz.
 */
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "obstacle.h"

#define DBG UART_DEBUG

static void put_mm(uint16_t mm)
{
    if (mm == OBSTACLE_NO_ECHO) { uart_puts(DBG, "  nema"); return; }
    uart_put_u32(DBG, mm / 10U);
    uart_putc(DBG, '.');
    uart_put_u32(DBG, mm % 10U);
    uart_puts(DBG, " cm");
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    obstacle_init();

    uart_puts(DBG, "\r\n=== Vihor: test HC-SR04 (#67) ===\r\n");
    uart_puts(DBG, "+/- prag, s statistika, p pauza\r\n");

    uint16_t prag = 200;
    bool pauza = false;
    uint32_t t_led = tick_ms();
    uint32_t t_ispis = tick_ms();

    while (1) {
        if (tick_elapsed(t_led, 500)) { t_led += 500; LED_TOGGLE(); }

        int8_t r = obstacle_update();
        if (r == OBSTACLE_ERR_TIMEOUT && !pauza) uart_puts(DBG, "ECHO nije stigao (senzor? napajanje? zice?)\r\n");

        if (!pauza && tick_elapsed(t_ispis, 250)) {
            t_ispis += 250;
            uart_puts(DBG, "zadnje:");
            put_mm(obstacle_get_raw_mm());
            uart_puts(DBG, "   medijan:");
            put_mm(obstacle_get_distance_mm());
            if (obstacle_is_triggered(prag)) uart_puts(DBG, "   PREPREKA");
            uart_puts(DBG, "\r\n");
        }

        int16_t c = uart_getc(DBG);
        if (c == '+' && prag <= 3950) prag += 50;
        else if (c == '-' && prag >= 70) prag -= 50;
        else if (c == 'p') pauza = !pauza;
        else if (c == 'h' || c == 'l') {
            OBST_ECHO_LAT = (c == 'h');
            OBST_ECHO_TRIS = 0;
            uart_puts(DBG, c == 'h' ? "ECHO pin je IZLAZ = 1 (3.3 V)\r\n" : "ECHO pin je IZLAZ = 0 (0 V)\r\n");
        } else if (c == 'i') {
            OBST_ECHO_TRIS = 1;
            uart_puts(DBG, "ECHO pin je ponovo ULAZ\r\n");
        }
        else if (c == 's') {
            uint16_t meas, trig, skip, isr;
            obstacle_get_stats(&meas, &trig, &skip, &isr);
            uart_puts(DBG, "mjerenja OK: ");
            uart_put_u32(DBG, meas);
            uart_puts(DBG, "   greske: ");
            uart_put_u32(DBG, obstacle_get_error_count());
            uart_puts(DBG, "\r\npokrenuto: ");
            uart_put_u32(DBG, trig);
            uart_puts(DBG, "   preskoceno (ECHO=1): ");
            uart_put_u32(DBG, skip);
            uart_puts(DBG, "   prekida: ");
            uart_put_u32(DBG, isr);
            uart_puts(DBG, "\r\nECHO sada: ");
            uart_putc(DBG, obstacle_echo_level() ? '1' : '0');
            uart_puts(DBG, "\r\n");
        }
        if (c == '+' || c == '-') {
            uart_puts(DBG, "prag = ");
            uart_put_u32(DBG, prag);
            uart_puts(DBG, " mm\r\n");
        }
    }
    return 0;
}
