/*
 * wifi.h - ESP-01 (ESP8266, AT firmver 1.7.4) preko UART-a, vozilo je TCP klijent
 *
 * Dogovor o porukama: docs/architecture/app-interface.md (#73).
 *
 * Sve radi kao masina stanja u wifi_update(), koja se poziva iz glavne petlje
 * sto cesce. Nijedna funkcija ne ceka odgovor modula.
 *
 * Tok: reset modula -> AT -> ATE0 -> CWMODE=1 -> CIPMUX=0 -> spajanje na WiFi
 *      -> TCP veza prema racunaru -> slanje redova i prijem komandi.
 * Kad veza pukne (WIFI DISCONNECT, CLOSED, greska pri slanju ili 3 s bez
 * ijednog bajta sa racunara), biblioteka javlja WIFI_EV_LOST i sama se ponovo
 * spaja (pokusaj svakih 5 s). Kad modul prestane da odgovara, resetuje ga
 * preko pina ESP_RST.
 *
 * Slanje (app-interface.md, 7):
 *   - wifi_send_log(): red ide u red za slanje (WIFI_LOG_QUEUE poruka).
 *     Kad je red pun: nova INFO se odbacuje; nova WARN/ERROR izbacuje najstariju
 *     INFO iz reda; ako INFO nema, odbacuje se nova poruka. Odbacene se broje,
 *     a cim se oslobodi mjesto, biblioteka sama salje WARN SYS: LOG_DROPPED N=<broj>.
 *   - wifi_send_stat(): STAT ima jedno svoje mjesto i ne ide u red. Novi STAT
 *     zamijeni stari ako stari jos nije poslan.
 *   - Dok veze nema, poruke se ne primaju (WIFI_ERR_OFFLINE) i nista se ne cuva.
 *
 * Prijem: START i STOP se predaju preko wifi_get_command(). PING samo osvjezava
 * vrijeme posljednjeg prijema. Ostali neprazni redovi su WIFI_CMD_UNKNOWN.
 *
 *   wifi_init();
 *   wifi_set_server(WIFI_SERVER_IP, WIFI_SERVER_PORT);
 *   wifi_connect(WIFI_SSID, WIFI_PASS);        // iz wifi_secrets.h (nije u repou)
 *   while (1) {
 *       wifi_update();
 *       if (wifi_get_event() == WIFI_EV_CONNECTED) { posalji HELLO, pa STAT }
 *       if (wifi_get_command() == WIFI_CMD_START) ...
 *   }
 */
#ifndef WIFI_H
#define WIFI_H

#include <stdint.h>
#include <stdbool.h>

#define WIFI_OK              0
#define WIFI_ERR_OFFLINE   (-1)   /* nema TCP veze, poruka nije prihvacena */
#define WIFI_ERR_FULL      (-2)   /* red je pun, poruka je odbacena (i izbrojana) */
#define WIFI_ERR_LEN       (-3)   /* red je duzi od WIFI_LOG_MAX ili prazan */
#define WIFI_ERR_CHAR      (-4)   /* znak koji nije ASCII 32-126 */

#define WIFI_LOG_MAX       100    /* najveca duzina reda, zajedno sa '\n' (app-interface.md, 2) */
#define WIFI_LOG_QUEUE       8    /* koliko poruka moze cekati na slanje */
#define WIFI_CMD_QUEUE       4    /* koliko primljenih komandi moze cekati */
#define WIFI_RX_TIMEOUT_MS 3000U  /* bez ijednog bajta sa racunara -> veza prekinuta (5) */
#define WIFI_RETRY_MS      5000U  /* ponovni pokusaj spajanja (5) */

typedef enum {
    WIFI_CMD_NONE = 0,       /* nema nove komande */
    WIFI_CMD_START,          /* "START" */
    WIFI_CMD_STOP,           /* "STOP" */
    WIFI_CMD_UNKNOWN         /* neprazan red koji nije poznata komanda */
} wifi_cmd_t;

typedef enum {
    WIFI_EV_NONE = 0,
    WIFI_EV_CONNECTED,       /* TCP veza upravo uspostavljena: poslati HELLO */
    WIFI_EV_LOST             /* veza je pukla: masine stanja u FAILSAFE (NFR-04) */
} wifi_event_t;

typedef struct {
    uint16_t sent;           /* poslanih redova (SEND OK) */
    uint16_t send_fail;      /* neuspjelih slanja */
    uint16_t dropped;        /* odbacenih zbog punog reda, ukupno */
    uint16_t wifi_lost;      /* koliko puta je pukla WiFi veza */
    uint16_t tcp_lost;       /* koliko puta je pukla TCP veza (CLOSED, greska) */
    uint16_t rx_timeouts;    /* koliko puta 3 s nista nije stiglo sa racunara */
    uint16_t resets;         /* reseta modula (pin ESP_RST ili sam se resetovao) */
    uint16_t timeouts;       /* AT komandi bez odgovora */
    uint16_t pings;          /* primljenih PING */
} wifi_stats_t;

void         wifi_init(void);                          /* UART, pin ESP_RST, reset modula */
void         wifi_set_server(const char *ip, uint16_t port);
void         wifi_connect(const char *ssid, const char *pass);
void         wifi_update(void);                        /* zvati stalno u glavnoj petlji */
bool         wifi_is_connected(void);                  /* TCP veza je uspostavljena */
int8_t       wifi_send_log(const char *line);          /* jedan red; '\n' se dodaje ako ga nema */
int8_t       wifi_send_stat(const char *line);         /* STAT: jedno mjesto, novi zamijeni stari */
wifi_cmd_t   wifi_get_command(void);                   /* WIFI_CMD_NONE ako nema nista */
wifi_event_t wifi_get_event(void);                     /* svaki dogadjaj se vraca jednom */
uint16_t     wifi_get_conn_count(void);                /* spajanja od ukljucenja (CONN u HELLO) */
uint32_t     wifi_get_down_ms(void);                   /* koliko je trajao zadnji prekid (DOWN) */
void         wifi_reset(void);                         /* reset modula preko ESP_RST, sve ispocetka */
const char  *wifi_state_name(void);                    /* za ispis */
const wifi_stats_t *wifi_stats(void);
void         wifi_set_debug(uint8_t uart_id);          /* ispis AT saobracaja na drugi UART, 0 = ne */

#endif
