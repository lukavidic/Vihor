/*
 * wifi.c - ESP-01 preko UART1, AT komande, masina stanja bez cekanja
 *
 * Prijem: uart.c prima znakove u prekidu u kruzni bafer (128 B). wifi_update()
 * ih prebacuje u parser, koji slaze redove i prepoznaje odgovore modula:
 *   OK, ERROR, FAIL, busy..., SEND OK, SEND FAIL, ALREADY CONNECTED, ">" (poziv za podatke)
 * i nenajavljene poruke, koje mogu stici bilo kad (i dok se ceka ">" ili SEND OK):
 *   +IPD,<n>:<podaci>  CLOSED  WIFI DISCONNECT  WIFI GOT IP  ready (modul se resetovao)
 * Parser samo postavlja dogadjaje (bitove), a masina stanja ih obradjuje.
 *
 * Svi brojevi su cijeli; najveci medjurezultat je vrijeme u ms (uint32_t).
 */
#include <string.h>
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "wifi.h"

#if !defined(BOARD_EASYPIC)
#error "wifi: pinovi za plocu Vihor (UART1 na RB12/RB13 preko PPS, ESP_RST = RB10) jos nisu podeseni"
#endif

/* ---------------- vremena (ms) ---------------- */
#define T_RST_LOW       100U    /* koliko dugo je RST na nuli */
#define T_BOOT         3000U    /* najduze cekanje na "ready" poslije reseta */
#define T_AT           1000U
#define T_CMD          2000U    /* ATE0, CWMODE, CIPMUX, CIPCLOSE */
#define T_JOIN        20000U    /* spajanje na WiFi */
#define T_TCP         10000U    /* CIPSTART */
#define T_PROMPT       3000U    /* CIPSEND -> ">" */
#define T_SEND         5000U    /* podaci -> SEND OK */
#define T_WAIT_WIFI   15000U    /* poslije WIFI DISCONNECT modul se sam pokusava spojiti */
#define T_FIRST_RETRY  1000U    /* prvi pokusaj poslije prekida TCP veze */
#define AT_TRIES          5U
#define TCP_TRIES         5U    /* poslije toliko neuspjelih CIPSTART ponovo spajanje na WiFi */
#define MAX_TIMEOUTS      2U    /* uzastopnih komandi bez odgovora -> reset modula */

/* ---------------- dogadjaji iz parsera ---------------- */
#define EV_OK         0x0001U
#define EV_ERROR      0x0002U   /* ERROR, FAIL, busy */
#define EV_SEND_OK    0x0004U
#define EV_SEND_FAIL  0x0008U
#define EV_PROMPT     0x0010U
#define EV_ALREADY    0x0020U
#define EV_CLOSED     0x0040U
#define EV_WIFI_DISC  0x0080U
#define EV_GOT_IP     0x0100U
#define EV_READY      0x0200U
#define EV_REPLY (EV_OK | EV_ERROR | EV_SEND_OK | EV_SEND_FAIL | EV_PROMPT | EV_ALREADY)

typedef enum {
    S_RST_LOW, S_BOOT, S_AT, S_ATE0, S_MODE, S_MUX, S_NOWIFI,
    S_JOIN, S_WAIT_WIFI, S_TCP, S_IDLE, S_SEND_CMD, S_SEND_DATA, S_CLOSE, S_DELAY
} state_t;

static const char *const state_names[] = {
    "RESET", "POKRETANJE", "AT", "ATE0", "CWMODE", "CIPMUX", "CEKA_PODATKE_ZA_WIFI",
    "SPAJANJE_WIFI", "CEKA_WIFI", "SPAJANJE_TCP", "SPOJEN", "SLANJE", "SLANJE",
    "ZATVARANJE_TCP", "PAUZA"
};

enum { LVL_INFO = 0, LVL_WARN = 1, LVL_ERROR = 2 };

static state_t  state = S_RST_LOW;
static state_t  delay_next = S_AT;
static uint32_t t_state = 0;        /* kad je pocelo stanje ili poslana komanda */
static uint16_t timeout_ms = 0;
static bool     waiting = false;    /* komanda poslana, ceka se odgovor */
static uint8_t  tries = 0;
static uint8_t  timeouts_in_row = 0;
static uint16_t ev = 0;
static bool     wifi_up = false;    /* modul je spojen na WiFi mrezu */

static const char *ssid = 0, *pass = 0, *srv_ip = 0;
static uint16_t srv_port = 0;
static uint8_t  dbg = 0;
static wifi_stats_t stats;

/* veza */
static bool     linked = false;     /* TCP veza je bila uspostavljena (za WIFI_EV_LOST) */
static uint32_t t_last_rx = 0;      /* zadnji bajt sa racunara */
static uint32_t t_lost = 0;         /* kad je veza pukla */
static uint32_t down_ms = 0;
static uint16_t conn_count = 0;
static bool     first_sent = false; /* prvi red poslije spajanja je poslan (HELLO ide prvi) */

/* dogadjaji za aplikaciju */
#define EVQ 4U
static wifi_event_t evq[EVQ];
static uint8_t evq_head = 0, evq_count = 0;

/* red za slanje: poruke su u slotovima, a order[] cuva redosljed (order[0] je najstarija) */
static char     slot[WIFI_LOG_QUEUE][WIFI_LOG_MAX + 1];
static uint8_t  slot_lvl[WIFI_LOG_QUEUE];
static bool     slot_used[WIFI_LOG_QUEUE];
static uint8_t  order[WIFI_LOG_QUEUE];
static uint8_t  q_count = 0;
static uint16_t drop_pending = 0;   /* odbacene od zadnjeg LOG_DROPPED */

static char     stat_buf[WIFI_LOG_MAX + 1];
static bool     stat_pending = false;

static char     cur[WIFI_LOG_MAX + 1];  /* red koji se upravo salje (kopija) */
static uint8_t  cur_len = 0;

/* red primljenih komandi */
static wifi_cmd_t cmdq[WIFI_CMD_QUEUE];
static uint8_t    cmd_head = 0, cmd_count = 0;

/* parser */
#define LINE_MAX 64U
static char     line[LINE_MAX + 1];
static uint8_t  llen = 0;
static bool     in_ipd = false;     /* trenutno stizu podaci iz +IPD */
static uint16_t ipd_left = 0;
static char     cmdline[WIFI_LOG_MAX + 1];  /* red sa racunara koji se slaze */
static uint8_t  clen = 0;
static bool     cmd_overflow = false;

/* ================= pomocne funkcije ================= */

static void dbg_puts(const char *s) { if (dbg) uart_puts(dbg, s); }

static uint16_t tx(const char *s) { return uart_puts(UART_ESP, s); }

static char *u32_to_str(uint32_t v, char *out)    /* vraca pokazivac na kraj ('\0') */
{
    char tmp[10];
    uint8_t n = 0;
    do { tmp[n++] = (char)('0' + (uint8_t)(v % 10UL)); v /= 10UL; } while (v && n < sizeof(tmp));
    while (n) *out++ = tmp[--n];
    *out = '\0';
    return out;
}

static void go(state_t s)
{
    state = s;
    t_state = tick_ms();
    waiting = false;
}

static void delay_then(uint16_t ms, state_t next)
{
    go(S_DELAY);
    timeout_ms = ms;
    delay_next = next;
}

static void push_event(wifi_event_t e)
{
    if (evq_count >= EVQ) return;
    evq[(uint8_t)((evq_head + evq_count) % EVQ)] = e;
    evq_count++;
}

static void queue_clear(void)
{
    for (uint8_t i = 0; i < WIFI_LOG_QUEUE; i++) slot_used[i] = false;
    q_count = 0;
    stat_pending = false;
    drop_pending = 0;
}

/* Veza je pukla: dogadjaj za aplikaciju, poruke se ne cuvaju (app-interface.md, 5). */
static void link_down(void)
{
    if (linked) {
        linked = false;
        t_lost = tick_ms();
        push_event(WIFI_EV_LOST);
    }
    queue_clear();
}

static void link_up(void)
{
    linked = true;
    conn_count++;
    down_ms = (conn_count > 1U) ? (tick_ms() - t_lost) : 0UL;
    t_last_rx = tick_ms();
    queue_clear();
    first_sent = false;
    push_event(WIFI_EV_CONNECTED);
}

static void hw_reset(void)
{
    stats.resets++;
    timeouts_in_row = 0;
    wifi_up = false;
    link_down();
    go(S_RST_LOW);
}

/* Pocetak komande: brisu se stari odgovori, pamti se vrijeme. */
static void cmd_begin(uint16_t ms)
{
    ev &= (uint16_t)~EV_REPLY;
    t_state = tick_ms();
    timeout_ms = ms;
    waiting = true;
}

typedef enum { R_PENDING, R_OK, R_ERR, R_TIMEOUT } result_t;

/* Odgovor na komandu: ok_mask ili ERROR (ili isteklo vrijeme). */
static result_t cmd_result(uint16_t ok_mask)
{
    if (ev & ok_mask)  { ev &= (uint16_t)~EV_REPLY; timeouts_in_row = 0; return R_OK; }
    if (ev & EV_ERROR) { ev &= (uint16_t)~EV_REPLY; timeouts_in_row = 0; return R_ERR; }
    if (tick_elapsed(t_state, timeout_ms)) {
        waiting = false;
        stats.timeouts++;
        timeouts_in_row++;
        return R_TIMEOUT;
    }
    return R_PENDING;
}

/* ================= red za slanje ================= */

/* Nivo iz zaglavlja "[12.4s] WARN BAT: ...". Nepoznat oblik se racuna kao INFO. */
static uint8_t line_level(const char *s)
{
    const char *p = strchr(s, ']');
    if (!p || p[1] != ' ') return LVL_INFO;
    p += 2;
    if (strncmp(p, "ERROR ", 6) == 0) return LVL_ERROR;
    if (strncmp(p, "WARN ", 5) == 0)  return LVL_WARN;
    return LVL_INFO;
}

static void q_remove(uint8_t pos)                   /* izbaci poruku na mjestu pos u redosljedu */
{
    slot_used[order[pos]] = false;
    for (uint8_t i = pos; i + 1U < q_count; i++) order[i] = order[i + 1U];
    q_count--;
}

static void q_append(const char *s, uint8_t len, uint8_t lvl)   /* poziva se samo kad ima mjesta */
{
    uint8_t k = 0;
    while (slot_used[k]) k++;
    memcpy(slot[k], s, len);
    slot[k][len] = '\0';
    slot_lvl[k] = lvl;
    slot_used[k] = true;
    order[q_count++] = k;
}

static void count_drop(void)
{
    stats.dropped++;
    if (drop_pending < 0xFFFFU) drop_pending++;
}

/* Provjera reda: ASCII 32-126, bez '\n' na kraju najvise WIFI_LOG_MAX - 1 znakova.
   Vraca duzinu sa '\n' koji se dodaje, ili kod greske (< 0). */
static int16_t check_line(const char *s)
{
    uint16_t n = (uint16_t)strlen(s);
    if (n > 0U && s[n - 1U] == '\n') n--;
    if (n > 0U && s[n - 1U] == '\r') n--;
    if (n == 0U || n > WIFI_LOG_MAX - 1U) return WIFI_ERR_LEN;
    for (uint16_t i = 0; i < n; i++) {
        if (s[i] < ' ' || s[i] > '~') return WIFI_ERR_CHAR;
    }
    return (int16_t)n;
}

static void copy_line(char *dst, const char *s, uint8_t n)       /* n znakova + '\n' */
{
    memcpy(dst, s, n);
    dst[n] = '\n';
    dst[n + 1U] = '\0';
}

static int8_t enqueue(const char *s, uint8_t n, uint8_t lvl)
{
    char tmp[WIFI_LOG_MAX + 1];
    copy_line(tmp, s, n);
    uint8_t len = (uint8_t)(n + 1U);

    if (q_count < WIFI_LOG_QUEUE) { q_append(tmp, len, lvl); return WIFI_OK; }

    if (lvl == LVL_INFO) { count_drop(); return WIFI_ERR_FULL; }

    for (uint8_t i = 0; i < q_count; i++) {         /* najstarija INFO */
        if (slot_lvl[order[i]] == LVL_INFO) {
            q_remove(i);
            count_drop();
            q_append(tmp, len, lvl);
            return WIFI_OK;
        }
    }
    count_drop();                                   /* samo WARN/ERROR u redu: stare ostaju */
    return WIFI_ERR_FULL;
}

/* "[12.4s] WARN SYS: LOG_DROPPED N=5" (app-interface.md, 4.3) */
static void queue_dropped_report(void)
{
    char b[48];
    uint32_t ms = tick_ms();
    char *p = b;
    *p++ = '[';
    p = u32_to_str(ms / 1000UL, p);
    *p++ = '.';
    *p++ = (char)('0' + (uint8_t)((ms % 1000UL) / 100UL));
    strcpy(p, "s] WARN SYS: LOG_DROPPED N=");
    p += strlen(p);
    u32_to_str(drop_pending, p);
    drop_pending = 0;
    (void)enqueue(b, (uint8_t)strlen(b), LVL_WARN);
}

/* Sljedeci red za slanje u cur[]. Prvi red poslije spajanja ide iz reda (HELLO),
   a poslije toga STAT ima prednost (ide najvise jednom u sekundi). */
static bool next_to_send(void)
{
    if (drop_pending > 0U && q_count < WIFI_LOG_QUEUE) queue_dropped_report();

    bool take_stat = stat_pending && (first_sent || q_count == 0U);
    if (take_stat) {
        strcpy(cur, stat_buf);
        stat_pending = false;
    } else if (q_count > 0U) {
        strcpy(cur, slot[order[0]]);
        q_remove(0);
    } else {
        return false;
    }
    cur_len = (uint8_t)strlen(cur);
    first_sent = true;
    return true;
}

/* ================= parser ================= */

static void push_cmd(wifi_cmd_t c)
{
    if (cmd_count >= WIFI_CMD_QUEUE) return;        /* pun red: nova komanda se odbacuje */
    cmdq[(uint8_t)((cmd_head + cmd_count) % WIFI_CMD_QUEUE)] = c;
    cmd_count++;
}

/* Jedan bajt podataka sa racunara (iz +IPD). Red se zavrsava sa '\n', '\r' se ignorise. */
static void cmd_char(char c)
{
    t_last_rx = tick_ms();
    if (c == '\r') return;
    if (c == '\n') {
        if (cmd_overflow) {
            push_cmd(WIFI_CMD_UNKNOWN);             /* predug red */
        } else if (clen > 0U) {
            cmdline[clen] = '\0';
            if (dbg) { dbg_puts("ESP< red: "); dbg_puts(cmdline); dbg_puts("\r\n"); }
            if (strcmp(cmdline, "PING") == 0)       stats.pings++;
            else if (strcmp(cmdline, "START") == 0) push_cmd(WIFI_CMD_START);
            else if (strcmp(cmdline, "STOP") == 0)  push_cmd(WIFI_CMD_STOP);
            else                                    push_cmd(WIFI_CMD_UNKNOWN);
        }                                           /* prazan red se ignorise */
        clen = 0;
        cmd_overflow = false;
        return;
    }
    if (clen < WIFI_LOG_MAX - 1U) cmdline[clen++] = c;
    else cmd_overflow = true;
}

static bool ends_with(const char *s, const char *suffix)
{
    size_t a = strlen(s), b = strlen(suffix);
    return a >= b && strcmp(s + a - b, suffix) == 0;
}

static void handle_line(void)
{
    line[llen] = '\0';
    if (dbg) { dbg_puts("ESP< "); dbg_puts(line); dbg_puts("\r\n"); }

    if      (strcmp(line, "OK") == 0)                ev |= EV_OK;
    else if (strcmp(line, "ERROR") == 0)             ev |= EV_ERROR;
    else if (strcmp(line, "FAIL") == 0)              ev |= EV_ERROR;     /* CWJAP nije uspio */
    else if (strncmp(line, "busy", 4) == 0)          ev |= EV_ERROR;     /* modul zauzet */
    else if (strcmp(line, "SEND OK") == 0)           ev |= EV_SEND_OK;
    else if (strcmp(line, "SEND FAIL") == 0)         ev |= EV_SEND_FAIL;
    else if (strcmp(line, "ALREADY CONNECTED") == 0) ev |= EV_ALREADY;
    else if (strcmp(line, "WIFI DISCONNECT") == 0)   ev |= EV_WIFI_DISC;
    else if (strcmp(line, "WIFI GOT IP") == 0)       ev |= EV_GOT_IP;
    else if (strcmp(line, "ready") == 0)             ev |= EV_READY;
    else if (strcmp(line, "CLOSED") == 0 || ends_with(line, ",CLOSED")) ev |= EV_CLOSED;
    /* ostalo ("Recv 10 bytes", "WIFI CONNECTED", "CONNECT", "+CWJAP:1", "link is not valid"...)
       se ne koristi; uz greske uvijek stize i ERROR */
}

static void parse_char(char c)
{
    if (in_ipd) {                                   /* podaci sa racunara */
        cmd_char(c);
        if (--ipd_left == 0U) in_ipd = false;
        return;
    }
    if (c == '\r') return;
    if (c == '\n') {
        if (llen > 0U) handle_line();
        llen = 0;
        return;
    }
    if (llen == 0U && c == '>') { ev |= EV_PROMPT; return; }   /* "> " poslije CIPSEND */
    if (llen == 0U && c == ' ') return;
    if (c < ' ' || c > '~') c = '?';               /* smece pri pokretanju modula (74880 bauda) */
    if (llen < LINE_MAX) line[llen++] = c;

    /* "+IPD,<n>:" - poslije dvotacke stize tacno n bajtova podataka, bez novog reda */
    if (c == ':' && llen > 5U && strncmp(line, "+IPD,", 5) == 0) {
        line[llen - 1U] = '\0';
        const char *p = strrchr(line, ',') + 1;     /* sa CIPMUX=1 bi bilo "+IPD,0,<n>:" */
        uint16_t n = 0;
        while (*p >= '0' && *p <= '9' && n < 10000U) n = (uint16_t)(n * 10U + (uint16_t)(*p++ - '0'));
        if (dbg) { dbg_puts("ESP< "); dbg_puts(line); dbg_puts(":\r\n"); }
        llen = 0;
        if (n > 0U) { in_ipd = true; ipd_left = n; }
    }
}

/* ================= masina stanja ================= */

static void send_join(void)
{
    tx("AT+CWJAP=\""); tx(ssid); tx("\",\""); tx(pass); tx("\"\r\n");
    if (dbg) { dbg_puts("ESP> AT+CWJAP=\""); dbg_puts(ssid); dbg_puts("\",\"***\"\r\n"); }
}

static void send_tcp(void)
{
    char p[11];
    u32_to_str(srv_port, p);
    tx("AT+CIPSTART=\"TCP\",\""); tx(srv_ip); tx("\","); tx(p); tx("\r\n");
    if (dbg) { dbg_puts("ESP> AT+CIPSTART=\"TCP\",\""); dbg_puts(srv_ip); dbg_puts("\","); dbg_puts(p); dbg_puts("\r\n"); }
}

static void send_simple(const char *cmd, uint16_t ms)   /* cmd bez "\r\n" */
{
    tx(cmd); tx("\r\n");
    if (dbg) { dbg_puts("ESP> "); dbg_puts(cmd); dbg_puts("\r\n"); }
    cmd_begin(ms);
}

static bool connected_state(void)
{
    return state == S_IDLE || state == S_SEND_CMD || state == S_SEND_DATA;
}

/* Previse uzastopnih komandi bez odgovora -> reset modula. */
static bool too_many_timeouts(void)
{
    if (timeouts_in_row >= MAX_TIMEOUTS) {
        timeouts_in_row = 0;
        hw_reset();
        return true;
    }
    return false;
}

static void tcp_lost(void)
{
    stats.tcp_lost++;
    link_down();
    tries = 0;
    delay_then(T_FIRST_RETRY, S_TCP);
}

static void step(void)
{
    result_t r;

    /* modul se sam resetovao (npr. pad napona): sve ispocetka, bez RST pina */
    if ((ev & EV_READY) && state != S_BOOT && state != S_RST_LOW) {
        ev = 0;
        stats.resets++;
        wifi_up = false;
        llen = 0; in_ipd = false;
        link_down();
        dbg_puts("ESP: modul se sam resetovao\r\n");
        tries = 0;
        go(S_AT);
        return;
    }

    /* WiFi veza pukla dok je bila uspostavljena: modul se sam pokusava ponovo spojiti */
    if ((ev & EV_WIFI_DISC) && wifi_up) {
        ev &= (uint16_t)~(EV_WIFI_DISC | EV_GOT_IP | EV_CLOSED);
        wifi_up = false;
        stats.wifi_lost++;
        link_down();
        dbg_puts("ESP: WiFi veza pukla\r\n");
        go(S_WAIT_WIFI);
        return;
    }

    /* TCP veza zatvorena dok smo bili spojeni */
    if ((ev & EV_CLOSED) && connected_state()) {
        ev &= (uint16_t)~EV_CLOSED;
        dbg_puts("ESP: TCP veza zatvorena\r\n");
        tcp_lost();
        return;
    }

    /* u ostalim stanjima su ove poruke ocekivane (npr. ERROR + CLOSED kad CIPSTART ne uspije) */
    if (state != S_WAIT_WIFI) ev &= (uint16_t)~(EV_CLOSED | EV_WIFI_DISC | EV_GOT_IP);

    switch (state) {
    case S_RST_LOW:
        if (!waiting) {                             /* ulaz u stanje */
            ESP_RST_LAT = 0;
            waiting = true;
            t_state = tick_ms();
            dbg_puts("ESP: reset modula\r\n");
        } else if (tick_elapsed(t_state, T_RST_LOW)) {
            ESP_RST_LAT = 1;
            go(S_BOOT);
        }
        break;

    case S_BOOT:                                    /* poruke pri pokretanju su na 74880 bauda: smece */
        if ((ev & EV_READY) || tick_elapsed(t_state, T_BOOT)) {
            ev = 0;
            llen = 0; in_ipd = false;
            tries = 0;
            go(S_AT);
        }
        break;

    case S_AT:
        if (!waiting) { send_simple("AT", T_AT); break; }
        r = cmd_result(EV_OK);
        if (r == R_OK) { go(S_ATE0); }
        else if (r != R_PENDING) {
            waiting = false;
            if (++tries >= AT_TRIES) hw_reset();
        }
        break;

    case S_ATE0:
        if (!waiting) { send_simple("ATE0", T_CMD); break; }
        r = cmd_result(EV_OK);
        if (r == R_OK) go(S_MODE);
        else if (r != R_PENDING) hw_reset();
        break;

    case S_MODE:
        if (!waiting) { send_simple("AT+CWMODE=1", T_CMD); break; }
        r = cmd_result(EV_OK);
        if (r == R_OK) go(S_MUX);
        else if (r != R_PENDING) hw_reset();
        break;

    case S_MUX:
        if (!waiting) { send_simple("AT+CIPMUX=0", T_CMD); break; }
        r = cmd_result(EV_OK);
        if (r == R_OK) go(S_NOWIFI);
        else if (r != R_PENDING) hw_reset();
        break;

    case S_NOWIFI:
        if (ssid && pass) go(S_JOIN);
        break;

    case S_JOIN:
        if (!waiting) { wifi_up = false; send_join(); cmd_begin(T_JOIN); break; }
        r = cmd_result(EV_OK);
        if (r == R_OK) { wifi_up = true; tries = 0; go(S_TCP); }
        else if (r == R_ERR) delay_then(WIFI_RETRY_MS, S_JOIN);
        else if (r == R_TIMEOUT && !too_many_timeouts()) delay_then(WIFI_RETRY_MS, S_JOIN);
        break;

    case S_WAIT_WIFI:                               /* modul se sam ponovo spaja (sacuvana mreza) */
        if (ev & EV_GOT_IP) {
            ev &= (uint16_t)~(EV_GOT_IP | EV_WIFI_DISC | EV_CLOSED);
            wifi_up = true;
            tries = 0;
            go(S_TCP);
        } else if (tick_elapsed(t_state, T_WAIT_WIFI)) {
            go(S_JOIN);
        }
        break;

    case S_TCP:
        if (!srv_ip) break;                         /* server jos nije zadat */
        if (!waiting) { send_tcp(); cmd_begin(T_TCP); break; }
        /* "ALREADY CONNECTED" je pracen sa "ERROR": ceka se i taj ERROR,
           inace bi on stigao kao odgovor na sljedecu komandu */
        if ((ev & EV_ALREADY) && (ev & EV_ERROR)) {
            ev &= (uint16_t)~EV_REPLY;
            timeouts_in_row = 0;
            r = R_OK;
        } else if (ev & EV_ALREADY) {
            r = tick_elapsed(t_state, timeout_ms) ? R_OK : R_PENDING;
        } else {
            r = cmd_result(EV_OK);
        }
        if (r == R_OK) {
            ev &= (uint16_t)~EV_CLOSED;
            tries = 0;
            link_up();
            go(S_IDLE);
            dbg_puts("ESP: TCP veza uspostavljena\r\n");
        } else if (r != R_PENDING) {
            if (r == R_TIMEOUT && too_many_timeouts()) break;
            if (++tries >= TCP_TRIES) { tries = 0; go(S_JOIN); }
            else delay_then(WIFI_RETRY_MS, S_TCP);
        }
        break;

    case S_IDLE:
        if (tick_elapsed(t_last_rx, WIFI_RX_TIMEOUT_MS)) {     /* 3 s nista sa racunara */
            stats.rx_timeouts++;
            dbg_puts("ESP: 3 s bez poruka sa racunara, zatvaram vezu\r\n");
            link_down();
            go(S_CLOSE);
            break;
        }
        if (next_to_send()) go(S_SEND_CMD);
        break;

    case S_SEND_CMD:
        if (!waiting) {
            char n[11];
            u32_to_str(cur_len, n);
            tx("AT+CIPSEND="); tx(n); tx("\r\n");
            if (dbg) { dbg_puts("ESP> AT+CIPSEND="); dbg_puts(n); dbg_puts("\r\n"); }
            cmd_begin(T_PROMPT);
            break;
        }
        r = cmd_result(EV_PROMPT);
        if (r == R_OK) go(S_SEND_DATA);
        else if (r != R_PENDING) {
            stats.send_fail++;
            if (r == R_TIMEOUT && too_many_timeouts()) break;
            tcp_lost();
        }
        break;

    case S_SEND_DATA:
        if (!waiting) {
            uint16_t sent = tx(cur);                /* tacno onoliko bajtova koliko je najavljeno */
            if (dbg) { dbg_puts("ESP> (podaci) "); dbg_puts(cur); dbg_puts("\r"); }
            cmd_begin(T_SEND);
            if (sent != cur_len) {                  /* bafer za slanje bio pun: ESP ceka jos bajtova */
                stats.send_fail++;
                hw_reset();
            }
            break;
        }
        if (ev & EV_SEND_FAIL) { ev &= (uint16_t)~EV_REPLY; r = R_ERR; }
        else r = cmd_result(EV_SEND_OK);
        if (r == R_OK) {
            stats.sent++;
            go(S_IDLE);
        } else if (r != R_PENDING) {
            stats.send_fail++;                      /* red je izgubljen; veza se ponovo uspostavlja */
            if (r == R_TIMEOUT && too_many_timeouts()) break;
            tcp_lost();
        }
        break;

    case S_CLOSE:                                   /* veza "visi": zatvoriti je pa ponovo spojiti */
        if (!waiting) { send_simple("AT+CIPCLOSE", T_CMD); break; }
        r = cmd_result(EV_OK);
        if (r == R_OK || r == R_ERR) { tries = 0; delay_then(T_FIRST_RETRY, S_TCP); }
        else if (r == R_TIMEOUT && !too_many_timeouts()) { tries = 0; delay_then(T_FIRST_RETRY, S_TCP); }
        break;

    case S_DELAY:
        if (tick_elapsed(t_state, timeout_ms)) go(delay_next);
        break;
    }
}

/* ================= javne funkcije ================= */

void wifi_init(void)
{
    ESP_RST_LAT = 1;
    ESP_RST_TRIS = 0;
    uart_init(UART_ESP, ESP_BAUD);
    memset(&stats, 0, sizeof(stats));
    queue_clear();
    cmd_head = cmd_count = 0;
    evq_head = evq_count = 0;
    llen = 0; in_ipd = false; clen = 0; cmd_overflow = false;
    ev = 0;
    tries = 0;
    timeouts_in_row = 0;
    wifi_up = false;
    linked = false;
    conn_count = 0;
    down_ms = 0;
    go(S_RST_LOW);
}

void wifi_set_server(const char *ip, uint16_t port)
{
    srv_ip = ip;
    srv_port = port;
}

void wifi_connect(const char *s, const char *p)
{
    ssid = s;
    pass = p;
}

void wifi_update(void)
{
    int16_t c;
    while ((c = uart_getc(UART_ESP)) >= 0) parse_char((char)c);   /* najvise UART_RX_SIZE znakova */
    step();
}

bool wifi_is_connected(void)
{
    return connected_state();
}

int8_t wifi_send_log(const char *s)
{
    if (!connected_state()) return WIFI_ERR_OFFLINE;
    int16_t n = check_line(s);
    if (n < 0) return (int8_t)n;
    return enqueue(s, (uint8_t)n, line_level(s));
}

int8_t wifi_send_stat(const char *s)
{
    if (!connected_state()) return WIFI_ERR_OFFLINE;
    int16_t n = check_line(s);
    if (n < 0) return (int8_t)n;
    copy_line(stat_buf, s, (uint8_t)n);             /* zamijeni stari STAT ako jos nije poslan */
    stat_pending = true;
    return WIFI_OK;
}

wifi_cmd_t wifi_get_command(void)
{
    if (cmd_count == 0U) return WIFI_CMD_NONE;
    wifi_cmd_t c = cmdq[cmd_head];
    cmd_head = (uint8_t)((cmd_head + 1U) % WIFI_CMD_QUEUE);
    cmd_count--;
    return c;
}

wifi_event_t wifi_get_event(void)
{
    if (evq_count == 0U) return WIFI_EV_NONE;
    wifi_event_t e = evq[evq_head];
    evq_head = (uint8_t)((evq_head + 1U) % EVQ);
    evq_count--;
    return e;
}

uint16_t wifi_get_conn_count(void)
{
    return conn_count;
}

uint32_t wifi_get_down_ms(void)
{
    return down_ms;
}

void wifi_reset(void)
{
    hw_reset();
}

const char *wifi_state_name(void)
{
    return state_names[state];
}

const wifi_stats_t *wifi_stats(void)
{
    return &stats;
}

void wifi_set_debug(uint8_t uart_id)
{
    dbg = uart_id;
}
