/*
 * test_coilgun.c - jedinicni test biblioteke coilgun, faza 1 BEZ KITA (issue #71)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Kit topa NIJE spojen. Signali se gledaju na LED-ovima, a napon kondenzatora se simulira:
 *   RD2 = CHARGE, RD3 = FIRE   -> ukljuciti LED-ove za PORTD
 *   RB14 (AN14) = CAP_V        -> LED-ove za PORTB ISKLJUCITI
 *
 * Simulacija napona na RB14 (djelitelj 1M/33k na topu mnozi napon pina sa 31.3):
 *   RB14 na GND                                  ->   0 V  (prazan)
 *   RB14 na sredinu dva 1k izmedju 3.3 V i GND   -> ~51 V  (napunjen)
 *   RB14 na donji spoj tri 1k (1/3 od 3.3 V)     -> ~34 V  (nije dovoljno)
 *   RB14 direktno na 3.3 V                       -> ~103 V (previsok napon: greska)
 *
 * Komande:
 *   c  pocni punjenje        x  zaustavi punjenje
 *   f  ispali                e  obrisi gresku
 * Ispis svakih 500 ms: napon pina, napon C1, stanje, spreman, greska, cekanje do sljedeceg pucanja.
 */
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "adc.h"
#include "coilgun.h"

#define DBG UART_DEBUG

static void put_dv(uint16_t dv)
{
    uart_put_u32(DBG, dv / 10U);
    uart_putc(DBG, '.');
    uart_put_u32(DBG, dv % 10U);
    uart_puts(DBG, " V");
}

static const char *ime_stanja(coilgun_state_t s)
{
    switch (s) {
    case COILGUN_OFF:      return "ne puni";
    case COILGUN_CHARGING: return "PUNI";
    case COILGUN_FIRING:   return "PUCA";
    default:               return "GRESKA";
    }
}

static const char *ime_greske(coilgun_error_t e)
{
    switch (e) {
    case COILGUN_ERR_NO_RISE:     return "napon ne raste (K1? kit spojen? baterije kita?)";
    case COILGUN_ERR_TIMEOUT:     return "punjenje traje predugo";
    case COILGUN_ERR_OVERVOLTAGE: return "previsok napon";
    case COILGUN_ERR_MISFIRE:     return "top nije opalio (napon nije pao)";
    case COILGUN_ERR_ADC:         return "ADC";
    default:                      return "";
    }
}

static void ispis(void)
{
    uart_puts(DBG, "pin ");
    uart_put_u32(DBG, coilgun_get_pin_mv());
    uart_puts(DBG, " mV  C1 ");
    put_dv(coilgun_get_voltage());
    uart_puts(DBG, "  ");
    uart_puts(DBG, ime_stanja(coilgun_get_state()));
    if (coilgun_is_ready()) uart_puts(DBG, "  SPREMAN");
    uint32_t w = coilgun_ms_until_allowed();
    if (w) { uart_puts(DBG, "  sljedece za "); uart_put_u32(DBG, (w + 999) / 1000); uart_puts(DBG, " s"); }
    if (coilgun_get_error() != COILGUN_ERR_NONE) { uart_puts(DBG, "  GRESKA: "); uart_puts(DBG, ime_greske(coilgun_get_error())); }
    uart_puts(DBG, "\r\n");
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    adc_init();
    coilgun_init();

    uart_puts(DBG, "\r\n=== Vihor: test topa, faza 1 bez kita (#71) ===\r\n");
    uart_puts(DBG, "c puni, x stop, f pucaj, e obrisi gresku\r\n");

    uint32_t t_ispis = tick_ms();

    while (1) {
        coilgun_update();

        if (tick_elapsed(t_ispis, 500)) { t_ispis += 500; ispis(); }

        int16_t c = uart_getc(DBG);
        if (c == 'c') { coilgun_start_charge(); uart_puts(DBG, "> punjenje\r\n"); }
        else if (c == 'x') { coilgun_stop_charge(); uart_puts(DBG, "> stop punjenja\r\n"); }
        else if (c == 'e') { coilgun_clear_error(); uart_puts(DBG, "> greska obrisana\r\n"); }
        else if (c == 'f') {
            int8_t r = coilgun_fire();
            if (r == COILGUN_FIRE_OK) uart_puts(DBG, "> PUCANJ (FIRE impuls 10 ms)\r\n");
            else if (r == COILGUN_FIRE_TOO_SOON) uart_puts(DBG, "> odbijeno: nije proslo 40 s od proslog\r\n");
            else uart_puts(DBG, "> odbijeno: nije napunjen (ili puni, ili greska)\r\n");
        }
    }
    return 0;
}
