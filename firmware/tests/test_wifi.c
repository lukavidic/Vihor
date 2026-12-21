/*
 * test_wifi.c - jedinicni test biblioteke wifi, ESP-01 (issue #65)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Prije prevodjenja: firmware/lib/wifi_secrets.example.h kopirati u
 * firmware/lib/wifi_secrets.h i upisati mrezu, lozinku i IP racunara.
 *
 * Povezivanje (ESP-01 zicama na EasyPIC):
 *   - VCC i EN (CH_PD) -> 3.3 V, GND -> GND
 *   - TX modula -> RF2 (U1RX), RX modula -> RF3 (U1TX)
 *   - RST modula -> RD1
 *   - pull-up/pull-down prekidaci za PORTD i PORTF u srednjem polozaju (iskljuceni)
 *   - SW12 prekidaci 1 i 2 ON (USB UART A), terminal 9600 8N1
 * Na racunaru: tests/server_8084.py (TCP server, port 8084).
 *
 * Program radi kao vozilo bez motora (app-interface.md):
 *   - poslije svakog spajanja: HELLO, zatim (ako je veza bila prekinuta)
 *     FAILSAFE REASON=LINK i NET: LINK_RESTORED, zatim STAT
 *   - STAT svake sekunde (izmisljene vrijednosti, MODE prati START/STOP)
 *   - odgovori na START, STOP i nepoznate komande
 * Komande u terminalu (debug UART):
 *   v = ispis AT saobracaja da/ne     s = stanje i brojaci
 *   i = 12 INFO poruka odjednom (pun red, LOG_DROPPED)
 *   e = 12 ERROR poruka odjednom (pun red samih ERROR)
 *   r = reset modula preko RST pina
 * Svakih 10 s: broj prolaza glavne petlje u sekundi.
 */
#include <string.h>
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "wifi.h"
#include "wifi_secrets.h"

#define DBG UART_DEBUG

typedef enum { MODE_IDLE, MODE_RUN } vmode_t;
static vmode_t mode = MODE_IDLE;
static bool   failsafe_link = false;     /* veza pukla dok je vozilo radilo */

/* ---- sastavljanje reda "[12.4s] NIVO MOD: tijelo" (ovo ce raditi modul Logger) ---- */

static char *put_str(char *p, const char *s) { while (*s) *p++ = *s++; *p = '\0'; return p; }

static char *put_u32(char *p, uint32_t v)
{
    char t[10];
    uint8_t n = 0;
    do { t[n++] = (char)('0' + (uint8_t)(v % 10UL)); v /= 10UL; } while (v && n < sizeof(t));
    while (n) *p++ = t[--n];
    *p = '\0';
    return p;
}

static char *put_time(char *p, uint32_t ms)           /* "[12.4s] " */
{
    *p++ = '[';
    p = put_u32(p, ms / 1000UL);
    *p++ = '.';
    *p++ = (char)('0' + (uint8_t)((ms % 1000UL) / 100UL));
    return put_str(p, "s] ");
}

static void log_line(const char *lvl_mod, const char *body)   /* npr. "INFO SYS: ", "CMD=START RES=OK" */
{
    char b[WIFI_LOG_MAX];
    char *p = put_time(b, tick_ms());
    p = put_str(p, lvl_mod);
    put_str(p, body);
    int8_t r = wifi_send_log(b);
    if (r != WIFI_OK) {
        uart_puts(DBG, "  (nije prihvaceno, kod ");
        uart_put_i32(DBG, r);
        uart_puts(DBG, ")\r\n");
    }
}

static void send_stat(void)
{
    char b[WIFI_LOG_MAX];
    char *p = put_time(b, tick_ms());
    p = put_str(p, "INFO SYS: STAT MODE=");
    p = put_str(p, mode == MODE_RUN ? "RUN" : "IDLE");
    p = put_str(p, mode == MODE_RUN ? " NAV=NAV_CRUISE TUR=SEARCH" : " NAV=NAV_IDLE TUR=IDLE");
    put_str(p, " BAT=72 VBAT=5.82 VCAP=0.0");
    wifi_send_stat(b);
}

static void on_connected(void)
{
    char body[48];
    char *p = put_str(body, "HELLO DEV=VIHOR FW=0.1 CONN=");
    put_u32(p, wifi_get_conn_count());
    log_line("INFO SYS: ", body);                        /* prvi red poslije spajanja */

    if (failsafe_link) {
        log_line("ERROR SYS: ", "FAILSAFE REASON=LINK");
        failsafe_link = false;
    }
    if (wifi_get_conn_count() > 1U) {
        uint32_t d = wifi_get_down_ms();
        p = put_str(body, "LINK_RESTORED DOWN=");
        p = put_u32(p, d / 1000UL);
        *p++ = '.';
        *p++ = (char)('0' + (uint8_t)((d % 1000UL) / 100UL));
        *p = '\0';
        log_line("INFO NET: ", body);
    }
    send_stat();
}

static bool link_state(const char *n)
{
    return strcmp(n, "SPOJEN") == 0 || strcmp(n, "SLANJE") == 0;
}

static void print_stats(void)
{
    const wifi_stats_t *s = wifi_stats();
    uart_puts(DBG, "stanje: ");       uart_puts(DBG, wifi_state_name());
    uart_puts(DBG, ", spajanja: ");   uart_put_u32(DBG, wifi_get_conn_count());
    uart_puts(DBG, "\r\nposlano: ");  uart_put_u32(DBG, s->sent);
    uart_puts(DBG, ", neuspjelo: ");  uart_put_u32(DBG, s->send_fail);
    uart_puts(DBG, ", odbaceno: ");   uart_put_u32(DBG, s->dropped);
    uart_puts(DBG, ", PING: ");       uart_put_u32(DBG, s->pings);
    uart_puts(DBG, "\r\nprekidi: WiFi "); uart_put_u32(DBG, s->wifi_lost);
    uart_puts(DBG, ", TCP ");         uart_put_u32(DBG, s->tcp_lost);
    uart_puts(DBG, ", 3 s tisine ");  uart_put_u32(DBG, s->rx_timeouts);
    uart_puts(DBG, ", reseti ");      uart_put_u32(DBG, s->resets);
    uart_puts(DBG, ", AT bez odgovora "); uart_put_u32(DBG, s->timeouts);
    uart_puts(DBG, ", izgubljeni UART bajtovi "); uart_put_u32(DBG, uart_rx_overflows(UART_ESP));
    uart_puts(DBG, "\r\n");
}

static void flood(const char *lvl_mod, const char *what)
{
    char body[24];
    for (uint8_t i = 1; i <= 12U; i++) {
        char *p = put_str(body, what);
        put_u32(p, i);
        log_line(lvl_mod, body);
    }
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    wifi_init();
    wifi_set_server(WIFI_SERVER_IP, WIFI_SERVER_PORT);
    wifi_connect(WIFI_SSID, WIFI_PASS);

    uart_puts(DBG, "\r\n=== Vihor: test ESP-01 (#65) ===\r\n");
    uart_puts(DBG, "v = AT ispis, s = stanje, i = 12 INFO, e = 12 ERROR, r = reset modula\r\n");

    const char *last_state = "";
    bool verbose = false;
    uint32_t t_led = tick_ms(), t_stat = tick_ms();
    uint32_t petlje = 0, sekunde = 0;

    while (1) {
        petlje++;
        wifi_update();

        /* promjena stanja biblioteke (SPOJEN <-> SLANJE se ne ispisuje, desava se za svaki red) */
        if (strcmp(wifi_state_name(), last_state) != 0) {
            bool samo_slanje = link_state(wifi_state_name()) && link_state(last_state);
            last_state = wifi_state_name();
            if (!samo_slanje) {
                uart_puts(DBG, "[");
                uart_put_u32(DBG, tick_ms());
                uart_puts(DBG, " ms] stanje: ");
                uart_puts(DBG, last_state);
                uart_puts(DBG, "\r\n");
            }
        }

        /* dogadjaji veze */
        wifi_event_t e = wifi_get_event();
        if (e == WIFI_EV_CONNECTED) {
            uart_puts(DBG, ">>> spojeno, saljem HELLO\r\n");
            on_connected();
            t_stat = tick_ms();
        } else if (e == WIFI_EV_LOST) {
            uart_puts(DBG, ">>> veza prekinuta");
            if (mode == MODE_RUN) {                     /* NFR-04: bez veze vozilo ne vozi */
                mode = MODE_IDLE;
                failsafe_link = true;
                uart_puts(DBG, ", FAILSAFE (vozilo bi stalo)");
            }
            uart_puts(DBG, "\r\n");
        }

        /* komande sa racunara */
        wifi_cmd_t c = wifi_get_command();
        if (c == WIFI_CMD_START) {
            uart_puts(DBG, ">>> START\r\n");
            if (mode == MODE_RUN) log_line("INFO SYS: ", "CMD=START RES=IGNORED");
            else { mode = MODE_RUN; log_line("INFO SYS: ", "CMD=START RES=OK"); }
        } else if (c == WIFI_CMD_STOP) {
            uart_puts(DBG, ">>> STOP\r\n");
            mode = MODE_IDLE;
            log_line("INFO SYS: ", "CMD=STOP RES=OK");
        } else if (c == WIFI_CMD_UNKNOWN) {
            uart_puts(DBG, ">>> nepoznata komanda\r\n");
            log_line("WARN SYS: ", "CMD=UNKNOWN");
        }

        /* STAT svake sekunde */
        if (wifi_is_connected() && tick_elapsed(t_stat, 1000)) {
            t_stat += 1000;
            send_stat();
        }

        /* LED i broj petlji */
        if (tick_elapsed(t_led, 1000)) {
            t_led += 1000;
            LED_TOGGLE();
            if (++sekunde % 10U == 0U) {
                uart_puts(DBG, "petlji u sekundi: ");
                uart_put_u32(DBG, petlje);
                uart_puts(DBG, "\r\n");
            }
            petlje = 0;
        }

        /* komande u terminalu */
        int16_t k = uart_getc(DBG);
        if (k == 'v') {
            verbose = !verbose;
            wifi_set_debug(verbose ? DBG : 0);
            uart_puts(DBG, verbose ? "AT ispis ukljucen\r\n" : "AT ispis iskljucen\r\n");
        } else if (k == 's') {
            print_stats();
        } else if (k == 'i') {
            uart_puts(DBG, "12 INFO poruka:\r\n");
            flood("INFO SYS: ", "TEST N=");
        } else if (k == 'e') {
            uart_puts(DBG, "12 ERROR poruka:\r\n");
            flood("ERROR SYS: ", "TEST N=");
        } else if (k == 'r') {
            uart_puts(DBG, "reset modula\r\n");
            wifi_reset();
        }
    }
    return 0;
}
