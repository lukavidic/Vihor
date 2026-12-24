/*
 * demo_misija.c - demonstracija biblioteka: "mini misija" (sve komponente zajedno)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Umanjena verzija onoga sto vozilo radi na kraju (software.md, 4.1 i 4.2), bez topa:
 *   - komande START i STOP stizu iz PC aplikacije preko ESP-01 (app-interface.md),
 *     a mogu se kucati i u terminalu (PuTTY), pa demo radi i bez WiFi-ja;
 *   - svaka poruka ide i u terminal i u aplikaciju (kad je veza uspostavljena);
 *   - top (HU-064A) NIJE spojen: kula nadje metu, nacilja i "opali" samo kao stanje
 *     TUR: STATE=FIRE i kratak trzaj servoa. Biblioteka coilgun samo MJERI napon
 *     kondenzatora (VCAP) na RB14 (USE_VCAP 1); punjenje i ispaljivanje se ne pokrecu.
 *
 * Prije prevodjenja: firmware/lib/wifi_secrets.example.h kopirati u wifi_secrets.h
 * i upisati mrezu (2.4 GHz), lozinku i IP racunara na kojem radi aplikacija.
 *
 * Povezivanje (isto kao u testovima pojedinacnih biblioteka):
 *   - JoyCar: I2C RG2 = SCL -> P19, RG3 = SDA -> P20, GND zajednicki
 *   - baterija: JoyCar P2 (jumper BAT/P2 na BAT) -> RB15
 *   - HC-SR04 (JoyCar US zaglavlje): TRIG = P8 -> 1k -> RD0, ECHO = P12 -> 1k -> RD4
 *   - servo SG90: signal -> RD5, napajanje 5 V sa mikroBUS 1
 *   - IR Distance Click u mikroBUS 1 (OUT -> RB8, EN -> RC1), jumperi PWR SEL na 3V3
 *   - LED-ovi i pull-up/pull-down za PORTB iskljuceni (opterecuju RB8 i RB15)
 *   - ESP-01: VCC i EN (CH_PD) -> 3.3 V, GND, TX modula -> RF2, RX modula -> RF3, RST -> RD1;
 *     pull-up/pull-down prekidaci za PORTD i PORTF iskljuceni
 *   - SW12 prekidaci 1 i 2 ON (USB UART A), terminal 9600 8N1
 *   - na racunaru: aplikacija (app/, ./mvnw javafx:run) ili firmware/tests/server_8084.py,
 *     a firewall mora propustiti port 8084
 *   - VCAP (USE_VCAP 1): napon na RB14 umjesto kita, npr. protobord 3.3 V -[10k]- RB14 -[10k]- GND
 *     = 1.65 V = 51.6 V "na kondenzatoru" (spreman). Tri 10k (dva gore, jedan dolje) = 1.1 V
 *     = 34.4 V (nije spreman). Na RB14 nikad vise od 3.3 V.
 *   - vozilo na postolju, tockovi u zraku (vezano je zicama za EasyPIC)
 *
 * Komande: START i STOP iz aplikacije (SPACE u aplikaciji je STOP), ili u terminalu
 * (slova se vide dok kucas, Enter salje):
 *   START  - pokrece obje masine stanja
 *   STOP   - zaustavlja sve (isto radi i SPACE, odmah, bez Enter)
 *   STAT   - odmah ispise stanje
 *   WIFI   - stanje WiFi veze i brojaci
 *   OBS    - dijagnostika HC-SR04 (udaljenost, brojaci, ivice na ECHO)
 *   IR     - dijagnostika IR senzora (napon na OUT, udaljenost)
 *
 * Scenario:
 *   1. START: vozilo vozi naprijed (NAV_CRUISE), kula skenira lijevo-desno (SEARCH).
 *   2. Ruka ispred HC-SR04 na < 50 cm: NAV_SLOW, na < 25 cm: NAV_AVOID
 *      (stani, nazad, okret), pa nazad u NAV_CRUISE kad je put slobodan.
 *   3. Ruka ispred IR senzora na < 30 cm: kula staje (TRACK), vozilo staje,
 *      poslije 0.5 s AIM, poslije jos 1 s FIRE (trzaj servoa), pa COOLDOWN 5 s.
 *   4. Baterija ispod 30 %: WARN, brzina ogranicena na 50 % (FR-13).
 *      Kriticna baterija: ERROR i FAILSAFE, START se odbija do resetovanja.
 *   5. STOP ili SPACE: sve staje odmah.
 *   6. Veza sa aplikacijom pukne dok vozilo radi: FAILSAFE REASON=LINK, sve staje.
 *      Kad se veza vrati: HELLO CONN=2, FAILSAFE REASON=LINK, LINK_RESTORED, STAT,
 *      a vozilo ceka novi START (app-interface.md, 5).
 *
 * Pragovi su prijedlog za demonstraciju na stolu (FR-04 prag je TBD), podesiti ispod.
 */
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "adc.h"
#include "i2c.h"
#include "motors.h"
#include "battery.h"
#include "obstacle.h"
#include "turret.h"
#include "target.h"
#include "coilgun.h"
#include "wifi.h"
#include "wifi_secrets.h"         /* nije u repou: vidi wifi_secrets.example.h */
#include <stddef.h>
#include <string.h>

#define DBG UART_DEBUG
#define FW_VERSION       "0.1"

/* ---------------------------------------------------------------- podesavanja */

#define USE_VCAP            0     /* 1 = mjeri VCAP na RB14 (coilgun); FIRE tek kad je "napunjen"
                                     (>= 37 V). 0 = VCAP=0.0, FIRE bez cekanja */
#define USE_OBSTACLE        1     /* 0 = HC-SR04 nije spojen: put se smatra slobodnim, nema
                                     usporavanja ni izbjegavanja (samo za probu bez senzora) */

#define CRUISE_SPEED       40     /* % brzine u NAV_CRUISE */
#define SLOW_SPEED         15     /* % u NAV_SLOW */
#define AVOID_SPEED        30     /* % pri voznji nazad i okretu */

#define SLOW_MM           500U    /* prepreka bliza od 50 cm: NAV_SLOW */
#define AVOID_MM          250U    /* bliza od 25 cm: NAV_AVOID */
#define CLEAR_MM          600U    /* nazad u NAV_CRUISE tek kad je dalje od 60 cm (histereza) */
#define CLEAR_MS          500U    /* ... i to bez prekida ovoliko (pojedinacno izgubljeno mjerenje
                                     izgleda kao "nista u dometu", pa bi NAV skakao CRUISE/SLOW) */
#define OBS_WARN_MS      5000U    /* WARN OBS: NO_ECHO najvise jednom u 5 s */
#define OBS_FAIL_MS       500U    /* senzor "ne radi" tek kad 500 ms ne stigne nijedna ivica na ECHO;
                                     500 ms bez dobrog mjerenja = nista u dometu */

#define AVOID_STOP_MS     300U    /* manevar izbjegavanja: stani, */
#define AVOID_BACK_MS     600U    /* nazad, */
#define AVOID_TURN_MS     500U    /* okret u mjestu */
#define AVOID_MAX_TURNS      3    /* ako je put i poslije 3 okreta zatvoren: stani i cekaj
                                     (na postolju se vozilo ne okrene, pa bi se okretalo zauvijek) */

#define TARGET_DEMO_MM    300U    /* meta je bliza od 30 cm (TARGET_MIN_MV je ~85 cm, pa bi
                                     na stolu "metom" smatrao zid i monitor) */
#define SCAN_LIMIT_DEG     45     /* kula skenira od -45 do +45 stepeni (najvise 90) */
#define SCAN_STEP_DEG       5     /* korak skeniranja */
#define SCAN_DWELL_MS      40U    /* poslije smirivanja servoa: nova IR mjerenja (8 x 4 ms) */
#define TRACK_CONFIRM_MS  500U    /* meta mora ostati ovoliko da bi se presao u AIM */
#define AIM_MS           1000U    /* nisanjenje do FIRE (kod pravog topa: dok se ne napuni) */
#define LOST_MS           800U    /* meta je izgubljena ako se ne vidi ovoliko */
#define TARGET_KEEP_MM    400U    /* jednom nadjena meta se drzi do 40 cm (histereza, IR malo skace) */
#define FIRE_KICK_DEG       0     /* trzaj servoa pri "ispaljivanju" (samo demonstracija). 0 = bez trzaja:
                                     trzaj servoa napajanog sa EasyPIC-a izazove pad napona (BOR) */
#define FIRE_STEP_MS      150U
#define COOLDOWN_MS      5000U    /* demonstracija; pravi top: 40 s izmedju ispaljivanja (FR-08) */

#define BAT_WARN_LIMIT     50U    /* FR-13: najvise 50 % pri slaboj bateriji */
#define BAT_STARTUP_MS   3000U    /* prve 3 s poslije starta baterija se samo mjeri (prosjek se puni,
                                     a JoyCar se moze ukljuciti malo poslije ploce) */
#define STAT_WIFI_MS     1000U    /* STAT prema aplikaciji (app-interface.md: jednom u sekundi) */
#define STAT_MS          5000U    /* STAT u terminalu: rjedje, da se moze citati */

/* ---------------------------------------------------------------- stanja */

typedef enum { MODE_IDLE, MODE_RUN, MODE_FAILSAFE } run_mode_t;
typedef enum { NAV_IDLE, NAV_CRUISE, NAV_SLOW, NAV_AVOID } nav_t;
typedef enum { TUR_IDLE, TUR_SEARCH, TUR_TRACK, TUR_AIM, TUR_FIRE, TUR_COOLDOWN } tur_t;

static const char *const MODE_NAME[] = { "IDLE", "RUN", "FAILSAFE" };
static const char *const NAV_NAME[]  = { "NAV_IDLE", "NAV_CRUISE", "NAV_SLOW", "NAV_AVOID" };
static const char *const TUR_NAME[]  = { "IDLE", "SEARCH", "TRACK", "AIM", "FIRE", "COOLDOWN" };

static run_mode_t mode = MODE_IDLE;
static nav_t    nav  = NAV_IDLE;
static tur_t    tur  = TUR_IDLE;
static uint32_t t_nav, t_tur;        /* kad se uslo u trenutno stanje */

static const char *reset_cause;      /* uzrok zadnjeg reseta (RCON), vidi read_reset_cause() */
static bool reset_is_problem(void);
static bool bat_warn, bat_low;          /* baterija: upozorenje i kriticno (vidi battery_task) */
static uint8_t  avoid_turns;          /* broj okreta u ovom izbjegavanju */
static bool     avoid_blocked;        /* put zatvoren i poslije svih okreta: stoji i ceka */

/* ---------------------------------------------------------------- log poruke
 *
 * Red se slozi u baferu i stavi u red za slanje. Redovi se salju jedan po jedan, kad je
 * UART slobodan, pa se nijedan ne presijece (bafer UART-a je 256 znakova, a vise redova
 * odjednom, npr. poslije START-a, ima i vise od toga). Kad je red pun, poruke se broje i
 * kasnije javi WARN SYS: LOG_DROPPED N=... (app-interface.md, 7).
 */

#define LOG_LINES   16
#define LOG_LEN    104           /* najvise 100 znakova + "\r\n" + 0 */

static char     log_q[LOG_LINES][LOG_LEN];
static uint8_t  log_head, log_tail;
static uint16_t log_dropped;
static char     cur[LOG_LEN];
static uint8_t  cur_len;

static void cur_putc(char c)
{
    if (cur_len < LOG_LEN - 3) cur[cur_len++] = c;   /* mjesto za "\r\n" i 0 */
}

static void cur_puts(const char *s)
{
    while (*s) cur_putc(*s++);
}

static void cur_putu(uint32_t v)
{
    char b[10];
    uint8_t n = 0;
    do { b[n++] = (char)('0' + v % 10U); v /= 10U; } while (v);
    while (n) cur_putc(b[--n]);
}

static void cur_puti(int32_t v)
{
    if (v < 0) { cur_putc('-'); cur_putu((uint32_t)(-(v + 1)) + 1UL); }
    else cur_putu((uint32_t)v);
}

/* mV -> "6.40" (volti sa dvije decimale) */
static void cur_put_volts(uint16_t mv)
{
    uint16_t d = (uint16_t)((mv % 1000U) / 10U);
    cur_putu(mv / 1000U);
    cur_putc('.');
    if (d < 10U) cur_putc('0');
    cur_putu(d);
}

/* 0.1 V -> "40.0" */
static void cur_put_dv(uint16_t dv)
{
    cur_putu(dv / 10U);
    cur_putc('.');
    cur_putu(dv % 10U);
}

/* Napon kondenzatora topa u 0.1 V (0 ako se ne mjeri). */
static uint16_t vcap_dv(void)
{
#if USE_VCAP
    return coilgun_get_voltage();
#else
    return 0;
#endif
}

/* Pocetak reda: "[12.4s] INFO NAV: " */
static void log_begin(const char *level, const char *module)
{
    uint32_t ms = tick_ms();
    cur_len = 0;
    cur_putc('[');
    cur_putu(ms / 1000UL);
    cur_putc('.');
    cur_putu((ms % 1000UL) / 100UL);
    cur_puts("s] ");
    cur_puts(level);
    cur_putc(' ');
    cur_puts(module);
    cur_puts(": ");
}

/* Red u red za terminal (sa "\r\n" na kraju). */
static void putty_enqueue(const char *line)
{
    uint8_t next = (uint8_t)((log_head + 1U) % LOG_LINES);
    if (next == log_tail) { log_dropped++; return; }
    uint8_t i = 0;
    while (line[i] && i < LOG_LEN - 1U) { log_q[log_head][i] = line[i]; i++; }
    log_q[log_head][i] = '\0';
    log_head = next;
}

/* Obican tekst u terminal (ne ide u aplikaciju), npr. stanje WiFi veze. */
static void putty_text(const char *text)
{
    cur_len = 0;
    cur_puts(text);
    cur_puts("\r\n");
    cur[cur_len] = '\0';
    putty_enqueue(cur);
}

/* Kraj reda: u terminal i/ili aplikaciji. "\r\n" je zbog terminala; wifi_send_log()
   uklanja "\r\n" i dodaje svoj '\n'. Dok veze nema, aplikacija ne dobija nista
   (wifi_send_log vraca WIFI_ERR_OFFLINE), sto je i dogovoreno (app-interface.md, 5). */
static void log_end_to(bool putty, bool app)
{
    cur[cur_len++] = '\r';
    cur[cur_len++] = '\n';
    cur[cur_len] = '\0';
    if (putty) putty_enqueue(cur);
    if (app)   (void)wifi_send_log(cur);
}

static void log_end(void) { log_end_to(true, true); }

static void log_pump(void)
{
    if (log_dropped) {
        uint8_t next = (uint8_t)((log_head + 1U) % LOG_LINES);
        if (next != log_tail) {
            uint16_t n = log_dropped;
            log_dropped = 0;
            log_begin("WARN", "SYS");
            cur_puts("LOG_DROPPED N=");     /* odnosi se samo na terminal */
            cur_putu(n);
            log_end_to(true, false);
        }
    }
    if (log_tail != log_head && uart_tx_idle(DBG)) {
        uart_puts(DBG, log_q[log_tail]);
        log_tail = (uint8_t)((log_tail + 1U) % LOG_LINES);
    }
}

/* STAT: u terminal i/ili aplikaciju (aplikaciji preko wifi_send_stat: jedno mjesto,
   novi STAT zamijeni stari ako stari jos nije poslan). */
static void log_stat_to(bool putty, bool app)
{
    log_begin("INFO", "SYS");
    cur_puts("STAT MODE=");  cur_puts(MODE_NAME[mode]);
    cur_puts(" NAV=");       cur_puts(NAV_NAME[nav]);
    cur_puts(" TUR=");       cur_puts(TUR_NAME[tur]);
    cur_puts(" BAT=");       cur_putu(battery_get_percentage());
    cur_puts(" VBAT=");      cur_put_volts(battery_get_voltage());
    cur_puts(" VCAP=");      cur_put_dv(vcap_dv());
    cur[cur_len++] = '\r';
    cur[cur_len++] = '\n';
    cur[cur_len] = '\0';
    if (putty) putty_enqueue(cur);
    if (app)   (void)wifi_send_stat(cur);
}

static void log_stat(void) { log_stat_to(true, true); }

/* ---------------------------------------------------------------- motori
 *
 * Brzina se salje JoyCar-u samo kad se promijeni (jedan I2C upis traje ~0.5 ms).
 * Ako I2C ne uspije, greska se javi jednom, a upis se ponavlja svakih 200 ms.
 */

static int8_t   mot_l, mot_r;
static bool     mot_resend = true;
static bool     mot_error;
static uint32_t t_mot_retry;

static void motors_set(int8_t l, int8_t r)
{
    if (!mot_resend && l == mot_l && r == mot_r) return;
    if (mot_error && !tick_elapsed(t_mot_retry, 200)) return;

    /* poslije greske ponovo inicijalizovati kontroler (npr. JoyCar je ukljucen poslije ploce) */
    if (mot_error && motors_init() != 0) { t_mot_retry = tick_ms(); return; }

    if (motors_drive(l, r) == 0) {
        mot_l = l;
        mot_r = r;
        mot_resend = false;
        mot_error = false;
    } else {
        if (!mot_error) {
            log_begin("ERROR", "MOT");
            cur_puts("I2C_FAIL");
            log_end();
        }
        mot_error = true;
        mot_resend = true;
        t_mot_retry = tick_ms();
    }
}

/* ---------------------------------------------------------------- prelazi stanja
 *
 * dist: udaljenost prepreke za poruku, ili OBSTACLE_NO_ECHO ako je ne treba pisati.
 */

static void nav_set(nav_t s, const char *reason, uint16_t dist)
{
    if (s == nav) return;
    nav = s;
    t_nav = tick_ms();
    if (s == NAV_AVOID) { avoid_turns = 0; avoid_blocked = false; }
    log_begin("INFO", "NAV");
    cur_puts("STATE=");
    cur_puts(NAV_NAME[s]);
    if (reason) { cur_puts(" REASON="); cur_puts(reason); }
    if (dist != OBSTACLE_NO_ECHO) { cur_puts(" DIST="); cur_putu(dist); }
    log_end();
}

static void tur_set(tur_t s)
{
    if (s == tur) return;
    tur = s;
    t_tur = tick_ms();
    log_begin("INFO", "TUR");
    cur_puts("STATE=");
    cur_puts(TUR_NAME[s]);
    if (s == TUR_TRACK || s == TUR_FIRE) {
        uint16_t mm = target_get_distance_mm();
        if (mm != TARGET_NONE) { cur_puts(" DIST="); cur_putu(mm); }
        cur_puts(" ANGLE=");
        cur_puti(turret_get_angle());
    }
    log_end();
}

/* Sve u mirovanje: motori stoje, kula na sredinu, obje masine u IDLE. */
static void all_idle(void)
{
    motors_set(0, 0);
    nav_set(NAV_IDLE, NULL, OBSTACLE_NO_ECHO);
    tur_set(TUR_IDLE);
    turret_set_angle(0);
}

/* ---------------------------------------------------------------- komande */

static void cmd_start(void)
{
    if (battery_is_low()) {
        log_begin("INFO", "SYS"); cur_puts("CMD=START RES=REJECTED REASON=BAT"); log_end();
        return;
    }
    if (mode == MODE_RUN) {
        log_begin("INFO", "SYS"); cur_puts("CMD=START RES=IGNORED"); log_end();
        return;
    }
    /* Prvo u RUN, pa tek onda odgovor: sljedeci STAT vec ima MODE=RUN. */
    mode = MODE_RUN;
    log_begin("INFO", "SYS"); cur_puts("CMD=START RES=OK"); log_end();
    nav_set(NAV_CRUISE, NULL, OBSTACLE_NO_ECHO);
    tur_set(TUR_SEARCH);
    log_stat();
}

static void cmd_stop(void)
{
    /* Motori stanu prije bilo kakvog ispisa. */
    if (mode != MODE_FAILSAFE) mode = MODE_IDLE;
    motors_set(0, 0);
    log_begin("INFO", "SYS"); cur_puts("CMD=STOP RES=OK"); log_end();
    all_idle();
    log_stat();
}

static void failsafe(const char *reason)
{
    mode = MODE_FAILSAFE;
    motors_set(0, 0);
    log_begin("ERROR", "SYS");
    cur_puts("FAILSAFE REASON=");
    cur_puts(reason);
    log_end();
    all_idle();
    log_stat();
}

/* ---------------------------------------------------------------- WiFi (ESP-01, app-interface.md) */

static bool link_failsafe;          /* veza je pukla dok je vozilo radilo: javiti poslije spajanja */
static const char *wifi_last_state = "";

static void putty_begin(void) { cur_len = 0; }
static void putty_end(void)
{
    cur_puts("\r\n");
    cur[cur_len] = '\0';
    putty_enqueue(cur);
}

static void wifi_report(void)
{
    const wifi_stats_t *st = wifi_stats();
    putty_begin();
    cur_puts("WiFi: ");             cur_puts(wifi_state_name());
    cur_puts(", spajanja ");        cur_putu(wifi_get_conn_count());
    cur_puts(", poslano ");         cur_putu(st->sent);
    cur_puts(", neuspjelo ");       cur_putu(st->send_fail);
    cur_puts(", odbaceno ");        cur_putu(st->dropped);
    cur_puts(", PING ");            cur_putu(st->pings);
    putty_end();
    putty_begin();
    cur_puts("prekidi: WiFi ");     cur_putu(st->wifi_lost);
    cur_puts(", TCP ");             cur_putu(st->tcp_lost);
    cur_puts(", 3 s tisine ");      cur_putu(st->rx_timeouts);
    cur_puts(", reseti modula ");   cur_putu(st->resets);
    putty_end();
}

/* Upravo spojeno: HELLO mora biti prvi red, pa (ako je bilo) FAILSAFE REASON=LINK,
   LINK_RESTORED i STAT (app-interface.md, 3 i 5). */
static void on_wifi_connected(void)
{
    uint16_t n = wifi_get_conn_count();

    log_begin("INFO", "SYS");
    cur_puts("HELLO DEV=VIHOR FW=" FW_VERSION " CONN=");
    cur_putu(n);
    log_end();

    if (n == 1U && reset_is_problem()) {          /* app-interface.md: poslije HELLO */
        log_begin("WARN", "SYS");
        cur_puts("RESET CAUSE=");
        cur_puts(reset_cause);
        log_end();
    }

    if (link_failsafe) {
        log_begin("ERROR", "SYS");
        cur_puts("FAILSAFE REASON=LINK");
        log_end_to(false, true);    /* u terminalu je vec ispisano kad je veza pukla */
        link_failsafe = false;
    }
    if (mode == MODE_FAILSAFE && bat_low) {      /* FAILSAFE se desio prije spajanja: javiti razlog */
        log_begin("ERROR", "BAT");
        cur_puts("CRITICAL BAT=");
        cur_putu(battery_get_percentage());
        cur_puts(" VBAT=");
        cur_put_volts(battery_get_voltage());
        log_end_to(false, true);
        log_begin("ERROR", "SYS");
        cur_puts("FAILSAFE REASON=BAT");
        log_end_to(false, true);
    }
    if (n > 1U) {
        uint32_t d = wifi_get_down_ms();
        log_begin("INFO", "NET");
        cur_puts("LINK_RESTORED DOWN=");
        cur_putu(d / 1000UL);
        cur_putc('.');
        cur_putu((d % 1000UL) / 100UL);
        log_end();
    }
    log_stat();
}

/* Veza pukla: dok vozilo radi, to je FAILSAFE (NFR-04). Vozilo poslije ceka novi START. */
static void on_wifi_lost(void)
{
    putty_text("WiFi: veza sa aplikacijom prekinuta");
    if (mode == MODE_RUN) {
        link_failsafe = true;
        failsafe("LINK");           /* ide samo u terminal, jer veze nema */
    }
}

static void wifi_task(void)
{
    wifi_update();

    /* promjena stanja veze u terminal (SPOJEN <-> SLANJE se desava za svaki red, ne pise se) */
    const char *st = wifi_state_name();
    if (strcmp(st, wifi_last_state) != 0) {
        bool both_linked = (strcmp(st, "SPOJEN") == 0 || strcmp(st, "SLANJE") == 0) &&
                           (strcmp(wifi_last_state, "SPOJEN") == 0 || strcmp(wifi_last_state, "SLANJE") == 0);
        wifi_last_state = st;
        if (!both_linked) {
            putty_begin();
            cur_puts("WiFi: ");
            cur_puts(st);
            putty_end();
        }
    }

    wifi_event_t e;
    while ((e = wifi_get_event()) != WIFI_EV_NONE) {
        if (e == WIFI_EV_CONNECTED) on_wifi_connected();
        else if (e == WIFI_EV_LOST) on_wifi_lost();
    }

    wifi_cmd_t c;
    while ((c = wifi_get_command()) != WIFI_CMD_NONE) {
        if (c == WIFI_CMD_START)      cmd_start();
        else if (c == WIFI_CMD_STOP)  cmd_stop();
        else { log_begin("WARN", "SYS"); cur_puts("CMD=UNKNOWN"); log_end(); }
    }
}

/* Dijagnostika HC-SR04: "prekidi ECHO" = 0 znaci da nijedna ivica ne stize do pina ECHO
   (zica, napajanje senzora, otpornik ili pull otpornik na pinu). */
static void obs_report(void)
{
    uint16_t meas, trig, skip, isr;
    obstacle_get_stats(&meas, &trig, &skip, &isr);
    putty_begin();
    cur_puts("HC-SR04: ");
    cur_puts(obstacle_is_ok() ? "radi" : "NE RADI");
    cur_puts(", udaljenost ");
    if (obstacle_get_distance_mm() == OBSTACLE_NO_ECHO) cur_puts("-");
    else { cur_putu(obstacle_get_distance_mm()); cur_puts(" mm"); }
    cur_puts(", ECHO sada ");  cur_putc(obstacle_echo_level() ? '1' : '0');
    putty_end();
    putty_begin();
    cur_puts("mjerenja OK ");   cur_putu(meas);
    cur_puts(" od ");           cur_putu(trig);
    cur_puts(", greske ");      cur_putu(obstacle_get_error_count());
    cur_puts(", preskoceno ");  cur_putu(skip);
    cur_puts(", prekidi ECHO "); cur_putu(isr);
    putty_end();
}

/* Dijagnostika IR Distance Click: napon na OUT (RB8) i udaljenost. Ruka na 10-30 cm daje 1-2 V. */
static void ir_report(void)
{
    putty_begin();
    cur_puts("IR: ");
    cur_puts(target_is_enabled() ? "ukljucen" : "ISKLJUCEN");
    cur_puts(", OUT ");
    if (target_get_mv() == TARGET_NONE) cur_puts("-");
    else { cur_putu(target_get_mv()); cur_puts(" mV"); }
    cur_puts(", udaljenost ");
    if (target_get_distance_mm() == TARGET_NONE) cur_puts("-");
    else { cur_putu(target_get_distance_mm()); cur_puts(" mm"); }
    cur_puts(target_is_detected() ? ", meta DA" : ", meta ne");
    cur_puts(", greske ADC ");
    cur_putu(target_get_error_count());
    putty_end();
}

/* ---------------------------------------------------------------- komande iz terminala */

static char    cmd[12];
static uint8_t cmd_len;

static bool same(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void commands(void)
{
    int16_t c;
    while ((c = uart_getc(DBG)) >= 0) {
        if (c == ' ') {                         /* SPACE = STOP odmah, kao u aplikaciji */
            cmd_len = 0;
            uart_puts(DBG, "\r\n");
            cmd_stop();
        } else if (c == '\r' || c == '\n') {
            if (cmd_len == 0) continue;
            cmd[cmd_len] = '\0';
            cmd_len = 0;
            uart_puts(DBG, "\r\n");
            if (same(cmd, "START"))      cmd_start();
            else if (same(cmd, "STOP"))  cmd_stop();
            else if (same(cmd, "STAT"))  log_stat();
            else if (same(cmd, "WIFI"))  wifi_report();
            else if (same(cmd, "OBS"))   obs_report();
            else if (same(cmd, "IR"))    ir_report();
            else { log_begin("WARN", "SYS"); cur_puts("CMD=UNKNOWN"); log_end(); }
        } else if ((c == 8 || c == 127) && cmd_len) {   /* Backspace */
            cmd_len--;
            uart_puts(DBG, "\b \b");
        } else {
            if (c >= 'a' && c <= 'z') c -= 32;
            if (c >= 'A' && c <= 'Z' && cmd_len < sizeof(cmd) - 1U) {
                cmd[cmd_len++] = (char)c;
                uart_putc(DBG, (char)c);        /* PuTTY sam ne prikazuje sta se kuca */
            }
        }
    }
}

/* ---------------------------------------------------------------- baterija (FR-13) */


static void battery_task(void)
{
    battery_update();
    if (tick_ms() < BAT_STARTUP_MS) return;

    bool w = battery_is_warning();
    if (w != bat_warn) {
        bat_warn = w;
        motors_set_limit(w ? BAT_WARN_LIMIT : 100U);
        mot_resend = true;                      /* nova granica vazi odmah */
        log_begin(w ? "WARN" : "INFO", "BAT");
        cur_puts(w ? "LOW BAT=" : "OK BAT=");
        cur_putu(battery_get_percentage());
        if (w) { cur_puts(" VBAT="); cur_put_volts(battery_get_voltage()); }
        log_end();
    }

    if (battery_is_low() && !bat_low) {
        bat_low = true;
        log_begin("ERROR", "BAT");
        cur_puts("CRITICAL BAT=");
        cur_putu(battery_get_percentage());
        cur_puts(" VBAT=");
        cur_put_volts(battery_get_voltage());
        log_end();
        failsafe("BAT");
    }
}

/* ---------------------------------------------------------------- navigacija (software.md, 4.1) */

static bool     obs_warned;
static uint32_t t_obs_warn;
static uint16_t obs_last_meas, obs_last_isr;
static uint32_t t_obs_good, t_obs_edge;

/* HC-SR04 je ziv ako na ECHO stizu ivice (prekidi). Neki HC-SR04 kad nema nicega u dometu
   drze ECHO i preko 100 ms, pa biblioteka javi timeout; to nije kvar nego "daleko". */
static bool obs_ok(void)
{
    uint16_t meas, trig, skip, isr;
    obstacle_get_stats(&meas, &trig, &skip, &isr);
    if (meas != obs_last_meas) { obs_last_meas = meas; t_obs_good = tick_ms(); }
    if (isr != obs_last_isr)   { obs_last_isr = isr;   t_obs_edge = tick_ms(); }
    return isr != 0U && !tick_elapsed(t_obs_edge, OBS_FAIL_MS);
}

/* Udaljenost prepreke: ako dugo nema dobrog mjerenja, a senzor je ziv, nista nije u dometu. */
static uint16_t obs_distance(void)
{
    if (obs_last_meas == 0U || tick_elapsed(t_obs_good, OBS_FAIL_MS)) return OBSTACLE_NO_ECHO;
    return obstacle_get_distance_mm();
}
static bool     clear_timing;
static uint32_t t_clear;

static void nav_task(void)
{
    if (mode != MODE_RUN) return;

#if !USE_OBSTACLE
    if (nav != NAV_CRUISE && nav != NAV_SLOW) return;
    if (nav == NAV_CRUISE && bat_warn)  nav_set(NAV_SLOW, "BAT", OBSTACLE_NO_ECHO);
    if (nav == NAV_SLOW && !bat_warn)   nav_set(NAV_CRUISE, NULL, OBSTACLE_NO_ECHO);
    return;
#endif
    bool alive = obs_ok();
    uint16_t d = obs_distance();                 /* OBSTACLE_NO_ECHO = nista u dometu */

    if (!alive) {
        if (!obs_warned && (t_obs_warn == 0U || tick_elapsed(t_obs_warn, OBS_WARN_MS))) {
            log_begin("WARN", "OBS"); cur_puts("NO_ECHO"); log_end();
            t_obs_warn = tick_ms();
        }
        obs_warned = true;
        clear_timing = false;
        return;                                  /* bez mjerenja nema prelaza (motori stoje) */
    }
    obs_warned = false;

    switch (nav) {
    case NAV_CRUISE:
        if (d < AVOID_MM)        nav_set(NAV_AVOID, NULL, d);
        else if (d < SLOW_MM)    nav_set(NAV_SLOW, "OBSTACLE", d);
        else if (bat_warn)       nav_set(NAV_SLOW, "BAT", OBSTACLE_NO_ECHO);
        break;
    case NAV_SLOW:
        if (d < AVOID_MM) {
            clear_timing = false;
            nav_set(NAV_AVOID, NULL, d);
        } else if (d >= CLEAR_MM && !bat_warn) {
            if (!clear_timing) { clear_timing = true; t_clear = tick_ms(); }
            else if (tick_elapsed(t_clear, CLEAR_MS)) { clear_timing = false; nav_set(NAV_CRUISE, NULL, OBSTACLE_NO_ECHO); }
        } else {
            clear_timing = false;
        }
        break;
    case NAV_AVOID:
        /* stani -> nazad -> okret; ako je put i dalje zatvoren, jos jedan okret,
           a poslije AVOID_MAX_TURNS okreta stoji dok se put ne oslobodi */
        if (avoid_blocked) {
            if (d >= SLOW_MM) {
                avoid_blocked = false;
                nav_set(bat_warn ? NAV_SLOW : NAV_CRUISE, bat_warn ? "BAT" : NULL, OBSTACLE_NO_ECHO);
            }
        } else if (tick_elapsed(t_nav, AVOID_STOP_MS + AVOID_BACK_MS + AVOID_TURN_MS)) {
            if (d >= SLOW_MM) {
                nav_set(bat_warn ? NAV_SLOW : NAV_CRUISE, bat_warn ? "BAT" : NULL, OBSTACLE_NO_ECHO);
            } else if (++avoid_turns >= AVOID_MAX_TURNS) {
                avoid_blocked = true;
                log_begin("WARN", "NAV"); cur_puts("BLOCKED DIST="); cur_putu(d); log_end();
            } else {
                t_nav = tick_ms() - (AVOID_STOP_MS + AVOID_BACK_MS);
            }
        }
        break;
    default:
        break;
    }
}

/* ---------------------------------------------------------------- kula i meta (software.md, 4.2) */

static bool     vcap_ready;               /* VCAP >= COILGUN_READY_MIN_DV (vidi vcap_task) */
static int8_t   scan_dir = 1;
static bool     dwelling;
static uint32_t t_dwell, t_seen;
static int16_t  fire_angle;
static uint8_t  fire_step;

static bool target_close(void)
{
    if (!target_is_detected()) return false;
    uint16_t mm = target_get_distance_mm();
    uint16_t limit = (tur == TUR_SEARCH) ? TARGET_DEMO_MM : TARGET_KEEP_MM;
    return mm != TARGET_NONE && mm <= limit;
}

/* Meta jos postoji? Ako je nema LOST_MS, nazad u SEARCH. */
static bool target_kept(void)
{
    if (target_close()) { t_seen = tick_ms(); return true; }
    if (tick_elapsed(t_seen, LOST_MS)) { tur_set(TUR_SEARCH); dwelling = false; return false; }
    return true;
}

static void tur_task(void)
{
    if (mode != MODE_RUN) return;

    switch (tur) {
    case TUR_SEARCH:
        /* korak od 5 stepeni, pa sacekati da se servo smiri i da IR izmjeri na novom uglu */
        if (!turret_is_settled()) { dwelling = false; break; }
        if (!dwelling) { dwelling = true; t_dwell = tick_ms(); break; }
        if (!tick_elapsed(t_dwell, SCAN_DWELL_MS)) break;
        dwelling = false;
        if (target_close()) { t_seen = tick_ms(); tur_set(TUR_TRACK); break; }
        {
            int16_t next = (int16_t)(turret_get_angle() + scan_dir * SCAN_STEP_DEG);
            if (next > SCAN_LIMIT_DEG || next < -SCAN_LIMIT_DEG) {
                scan_dir = (int8_t)-scan_dir;               /* kraj opsega: nazad */
                next = (int16_t)(turret_get_angle() + scan_dir * SCAN_STEP_DEG);
                if (next > SCAN_LIMIT_DEG)  next = SCAN_LIMIT_DEG;   /* npr. poslije FIRE izvan opsega */
                if (next < -SCAN_LIMIT_DEG) next = -SCAN_LIMIT_DEG;
            }
            turret_set_angle(next);
        }
        break;

    case TUR_TRACK:
        if (target_kept() && tick_elapsed(t_tur, TRACK_CONFIRM_MS)) tur_set(TUR_AIM);
        break;

    case TUR_AIM:
        /* FR-08: puca se tek kad je meta poravnata i kondenzator napunjen */
        if (target_kept() && tick_elapsed(t_tur, AIM_MS) && (!USE_VCAP || vcap_ready)) {
            fire_angle = turret_get_angle();
            fire_step = 0;
            tur_set(TUR_FIRE);
            log_begin("INFO", "GUN");
            cur_puts("FIRE VCAP=");
            cur_put_dv(vcap_dv());
            log_end();                           /* samo poruka: top nije spojen */
        }
        break;

    case TUR_FIRE:
        /* samo demonstracija: trzaj servoa (+8, -8, nazad) umjesto pravog ispaljivanja */
        if (fire_step == 0) {
            turret_set_angle((int16_t)(fire_angle + FIRE_KICK_DEG));
            fire_step = 1;
        } else if (fire_step == 1 && tick_elapsed(t_tur, FIRE_STEP_MS)) {
            turret_set_angle((int16_t)(fire_angle - FIRE_KICK_DEG));
            fire_step = 2;
        } else if (fire_step == 2 && tick_elapsed(t_tur, 2U * FIRE_STEP_MS)) {
            turret_set_angle(fire_angle);
            tur_set(TUR_COOLDOWN);
        }
        break;

    case TUR_COOLDOWN:
        if (tick_elapsed(t_tur, COOLDOWN_MS)) { dwelling = false; tur_set(TUR_SEARCH); }
        break;

    default:
        break;
    }
}

/* ---------------------------------------------------------------- VCAP (samo mjerenje)
 *
 * coilgun_update() svakih 100 ms izmjeri RB14 i preracuna u napon C1. Punjenje se ne
 * pokrece (top nije spojen), pa biblioteka ostaje u COILGUN_OFF; gleda se samo napon.
 */
#if USE_VCAP
static coilgun_error_t vcap_err;
#endif

static void vcap_task(void)
{
#if USE_VCAP
    coilgun_update();

    bool r = coilgun_get_voltage() >= COILGUN_READY_MIN_DV;
    if (r != vcap_ready) {
        vcap_ready = r;
        if (r) {
            log_begin("INFO", "GUN");
            cur_puts("READY VCAP=");
            cur_put_dv(coilgun_get_voltage());
            log_end();
        }
    }

    coilgun_error_t e = coilgun_get_error();
    if (e != vcap_err) {
        vcap_err = e;
        if (e != COILGUN_ERR_NONE) {
            static const char *const names[] = { "NONE", "NO_RISE", "TIMEOUT", "OVERVOLTAGE", "MISFIRE", "ADC" };
            log_begin("ERROR", "GUN");
            cur_puts("FAULT REASON=");
            cur_puts(((unsigned)e < sizeof(names) / sizeof(names[0])) ? names[e] : "?");
            log_end();
        }
    }
    /* demonstracija: kad se napon vrati u granice, greska se brise sama */
    if (e == COILGUN_ERR_OVERVOLTAGE && coilgun_get_voltage() <= COILGUN_MAX_DV) coilgun_clear_error();
#endif
}

/* ---------------------------------------------------------------- arbitar motora
 *
 * 1. NAV_AVOID ima prednost nad svim (FR-04).
 * 2. Dok kula prati, nisani ili puca (TRACK, AIM, FIRE), vozilo stoji (software.md, 4.2).
 * 3. Inace brzina iz navigacije.
 */
static void motor_task(void)
{
    int8_t l = 0, r = 0;

    if (mode == MODE_RUN) {
        if (nav == NAV_AVOID && avoid_blocked) {
            l = 0; r = 0;
        } else if (nav == NAV_AVOID) {
            uint32_t t = tick_ms() - t_nav;
            if (t < AVOID_STOP_MS)                       { l = 0;            r = 0; }
            else if (t < AVOID_STOP_MS + AVOID_BACK_MS)  { l = -AVOID_SPEED; r = -AVOID_SPEED; }
            else                                         { l = AVOID_SPEED;  r = -AVOID_SPEED; }
        } else if (tur == TUR_TRACK || tur == TUR_AIM || tur == TUR_FIRE) {
            l = 0; r = 0;
        } else if (USE_OBSTACLE && !obs_ok()) {
            l = 0; r = 0;                                /* bez senzora prepreka se ne vozi */
        } else if (nav == NAV_SLOW) {
            l = SLOW_SPEED;  r = SLOW_SPEED;
        } else if (nav == NAV_CRUISE) {
            l = CRUISE_SPEED; r = CRUISE_SPEED;
        }
    }
    motors_set(l, r);
}

/* ---------------------------------------------------------------- uzrok reseta
 *
 * RCON kaze zasto je PIC krenuo ispocetka. BOR = napon napajanja je pao (npr. servo ili ESP
 * povuku previse struje), WDT = watchdog, TRAP = greska u programu, EXTR = taster reset.
 */
static void read_reset_cause(void)
{
    if (RCONbits.POR)          reset_cause = "POR";     /* ukljucenje (BOR je tada isto 1) */
    else if (RCONbits.BOR)     reset_cause = "BOR";
    else if (RCONbits.WDTO)    reset_cause = "WDT";
    else if (RCONbits.TRAPR)   reset_cause = "TRAP";
    else if (RCONbits.IOPUWR)  reset_cause = "IOPUWR";
    else if (RCONbits.SWR)     reset_cause = "SW";
    else if (RCONbits.EXTR)    reset_cause = "EXTR";
    else                       reset_cause = "?";
    RCON = 0;
}

static bool reset_is_problem(void)
{
    return !(reset_cause[0] == 'P' || reset_cause[0] == 'E');   /* POR i EXTR su normalni */
}

/* ---------------------------------------------------------------- main */

int main(void)
{
    read_reset_cause();
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    adc_init();
    i2c_init(I2C_HZ);
    obstacle_init();
    turret_init();
    target_init();
#if USE_VCAP
    coilgun_init();
#endif
    wifi_init();
    wifi_set_server(WIFI_SERVER_IP, WIFI_SERVER_PORT);
    wifi_connect(WIFI_SSID, WIFI_PASS);

    uart_puts(DBG, "\r\n=== Vihor: demonstracija biblioteka (mini misija) ===\r\n");
    uart_puts(DBG, "reset: ");
    uart_puts(DBG, reset_cause);
    uart_puts(DBG, reset_is_problem() ? "  <-- NEOCEKIVAN RESET\r\n" : "\r\n");
    uart_puts(DBG, "START/STOP iz aplikacije, ili u terminalu: START, STOP (ili SPACE), STAT, WIFI\r\n");
    uart_puts(DBG, "Top nije spojen: FIRE je samo stanje i trzaj kule.\r\n");
    if (!USE_OBSTACLE) uart_puts(DBG, "HC-SR04 iskljucen (USE_OBSTACLE 0): nema izbjegavanja prepreka.\r\n");
    uart_puts(DBG, "\r\n");
    /* HELLO se salje tek kad se veza sa aplikacijom uspostavi (on_wifi_connected) */

    if (motors_init() != 0) {
        mot_error = true;
        t_mot_retry = tick_ms();
        log_begin("ERROR", "MOT"); cur_puts("I2C_FAIL"); log_end();
    }
    if (battery_init() != 0) uart_puts(DBG, "baterija: ADC ne odgovara\r\n");

    uint32_t t_stat = tick_ms();
    uint32_t t_stat_app = tick_ms();
    uint32_t t_led  = tick_ms();

    while (1) {
        wifi_task();
        commands();

        battery_task();
        vcap_task();
        obstacle_update();
        target_update();

        nav_task();
        tur_task();
        motor_task();

        if (tick_elapsed(t_stat, STAT_MS)) { t_stat += STAT_MS; log_stat_to(true, false); }
        if (tick_elapsed(t_stat_app, STAT_WIFI_MS)) {
            t_stat_app += STAT_WIFI_MS;
            if (wifi_is_connected()) log_stat_to(false, true);
        }
        if (tick_elapsed(t_led, 500))      { t_led  += 500;     LED_TOGGLE(); }

        log_pump();
    }
}