/*
 * test_battery.c - jedinicni test biblioteke battery (issue #70)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Povezivanje:
 *   JoyCar kontakt P2 -> RB15 (AN15) na EasyPIC-u
 *   GND EasyPIC-a -> GND JoyCar-a
 *   Jumper BAT/P2 na JoyCar ploci mora biti na BAT.
 *   SW12 prekidaci 1 i 2 ON, terminal na USB UART A, 9600 8N1.
 *
 * Ispis svake sekunde: napon na P2, napon baterije, procenat, upozorenje, kriticno.
 * Komande:
 *   c = obrisi zapamceno kriticno stanje
 *   p = jednom ispisi i ADC u sirovom obliku (za kalibraciju)
 */
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "adc.h"
#include "battery.h"

#define DBG UART_DEBUG

static void put_mv_as_v(uint16_t mv)          /* 6432 -> "6.43 V" */
{
    uart_put_u32(DBG, mv / 1000U);
    uart_putc(DBG, '.');
    uint16_t c = (uint16_t)((mv % 1000U) / 10U);
    if (c < 10) uart_putc(DBG, '0');
    uart_put_u32(DBG, c);
    uart_puts(DBG, " V");
}

static void ispis(void)
{
    uart_puts(DBG, "P2 = ");
    put_mv_as_v(battery_get_pin_mv());
    uart_puts(DBG, "   V_BAT = ");
    put_mv_as_v(battery_get_voltage());
    uart_puts(DBG, "   ");
    uart_put_u32(DBG, battery_get_percentage());
    uart_puts(DBG, " %");
    if (battery_is_warning()) uart_puts(DBG, "   UPOZORENJE");
    if (battery_is_low()) uart_puts(DBG, "   KRITICNO");
    uart_puts(DBG, "\r\n");
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    adc_init();

    uart_puts(DBG, "\r\n=== Vihor: test napona baterije (#70) ===\r\n");
    uart_puts(DBG, "c = obrisi kriticno stanje, p = sirovi ADC\r\n");

    if (battery_init() != 0) uart_puts(DBG, "battery_init: greska ADC\r\n");

    uint32_t t_led = tick_ms();
    uint32_t t_ispis = tick_ms();

    while (1) {
        if (tick_elapsed(t_led, 500)) { t_led += 500; LED_TOGGLE(); }

        if (battery_update() != 0) uart_puts(DBG, "greska ADC\r\n");

        if (tick_elapsed(t_ispis, 1000)) { t_ispis += 1000; ispis(); }

        int16_t c = uart_getc(DBG);
        if (c == 'c') {
            battery_clear_low();
            uart_puts(DBG, "Kriticno stanje obrisano\r\n");
        } else if (c == 'p') {
            uart_puts(DBG, "ADC AN");
            uart_put_u32(DBG, BATTERY_ADC_CH);
            uart_puts(DBG, " = ");
            uart_put_u32(DBG, adc_read_raw(BATTERY_ADC_CH));
            uart_puts(DBG, " / 4095\r\n");
        }
    }
    return 0;
}
