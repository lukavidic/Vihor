/*
 * test_turret.c - jedinicni test servoa SG90 kule (issue #69)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Komande u terminalu (USB UART A, 9600 8N1):
 *   c = sredina (0 st)          l = -90 st       r = +90 st
 *   a = korak -5 st             d = korak +5 st
 *   s = automatska pretraga (ukljuci / iskljuci)
 *   1..5 = impuls 0.5 / 1.0 / 1.5 / 2.0 / 2.5 ms (za mjerenje ugla i napona)
 *   + / - = impuls +50 / -50 us (trazenje mehanickih krajeva)
 *   p = ispis stanja
 *
 * Povezivanje:
 *   - SW12 prekidaci 1 i 2 ON (USB UART A), terminal 9600 8N1
 *   - servo: narandzasta (signal) -> RD5, crvena -> +5V JoyCar zaglavlja,
 *            smedja -> GND; GND JoyCar-a spojen sa GND EasyPIC-a
 *   - pull-up/pull-down prekidac za PORTD u srednjem polozaju (iskljucen)
 *   - LED RB0 trepce svake sekunde (program radi)
 */
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "turret.h"

#define DBG UART_DEBUG

static void ispis_stanja(void)
{
    uart_puts(DBG, "ugao = ");
    uart_put_i32(DBG, turret_get_angle());
    uart_puts(DBG, " st, impuls = ");
    uart_put_u32(DBG, turret_get_pulse_us());
    uart_puts(DBG, " us, ocekivani napon (multimetar DC) = ");
    /* srednja vrijednost PWM signala: 3300 mV * impuls / 20000 us */
    uart_put_u32(DBG, (3300UL * turret_get_pulse_us() + TURRET_PERIOD_US / 2) / TURRET_PERIOD_US);
    uart_puts(DBG, " mV\r\n");
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    turret_init();

    uart_puts(DBG, "\r\n=== Vihor: test servoa SG90 (#69) ===\r\n");
    uart_puts(DBG, "c l r a d s 1-5 + - p (vidi komentar u test_turret.c)\r\n");
    ispis_stanja();

    uint32_t t_led = tick_ms();
    uint32_t t_scan = tick_ms();
    uint32_t petlje = 0, petlje_s = 0, sekunde = 0;
    bool pretraga = false;
    int8_t smjer = 1;
    bool javi_smiren = false;

    while (1) {
        petlje++;

        /* jednom u sekundi: LED i broj prolaza kroz petlju (dokaz da nista ne ceka) */
        if (tick_elapsed(t_led, 1000)) {
            t_led += 1000;
            LED_TOGGLE();
            petlje_s = petlje;
            petlje = 0;
            if (++sekunde % 10 == 0) {
                uart_puts(DBG, "petlji u sekundi: ");
                uart_put_u32(DBG, petlje_s);
                uart_puts(DBG, "\r\n");
            }
        }

        /* automatska pretraga: sljedeci korak tek kad se servo smiri, najvise svakih 200 ms */
        if (pretraga && turret_is_settled() && tick_elapsed(t_scan, 200)) {
            t_scan = tick_ms();
            if (turret_scan_step(smjer) == TURRET_AT_LIMIT) smjer = -smjer;
            ispis_stanja();
        }

        if (javi_smiren && turret_is_settled()) {
            javi_smiren = false;
            uart_puts(DBG, "  servo smiren\r\n");
        }

        int16_t c = uart_getc(DBG);
        if (c < 0) continue;

        bool promjena = true;
        switch (c) {
            case 'c': turret_set_angle(0); break;
            case 'l': turret_set_angle(TURRET_MIN_DEG); break;
            case 'r': turret_set_angle(TURRET_MAX_DEG); break;
            case 'a': if (turret_scan_step(-1) == TURRET_AT_LIMIT) uart_puts(DBG, "  kraj opsega\r\n"); break;
            case 'd': if (turret_scan_step(+1) == TURRET_AT_LIMIT) uart_puts(DBG, "  kraj opsega\r\n"); break;
            case '1': turret_set_pulse_us(500);  break;
            case '2': turret_set_pulse_us(1000); break;
            case '3': turret_set_pulse_us(1500); break;
            case '4': turret_set_pulse_us(2000); break;
            case '5': turret_set_pulse_us(2500); break;
            case '+': turret_set_pulse_us(turret_get_pulse_us() + 50); break;
            case '-': turret_set_pulse_us(turret_get_pulse_us() - 50); break;
            case 's':
                pretraga = !pretraga;
                uart_puts(DBG, pretraga ? "pretraga ukljucena\r\n" : "pretraga iskljucena\r\n");
                promjena = false;
                break;
            case 'p':
                uart_puts(DBG, "petlji u sekundi: ");
                uart_put_u32(DBG, petlje_s);
                uart_puts(DBG, ", smiren: ");
                uart_puts(DBG, turret_is_settled() ? "da\r\n" : "ne\r\n");
                ispis_stanja();
                promjena = false;
                break;
            default:
                promjena = false;
                break;
        }
        if (promjena) {
            ispis_stanja();
            javi_smiren = true;
        }
    }
    return 0;
}
