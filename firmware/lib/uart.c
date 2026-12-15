/*
 * uart.c - UART1 i UART2 za dsPIC33F (EasyPIC Fusion v7)
 *
 * Baud: BRGH = 1, UxBRG = Fcy / (4 * baud) - 1
 *   9600 bauda pri Fcy = 3.685 MHz -> UxBRG = 95 (greska 0.04 %)
 */
#include "board.h"
#include "uart.h"
#include <libpic30.h>    /* __delay32 */

typedef struct {
    volatile uint8_t  rx[UART_RX_SIZE];
    volatile uint16_t rx_head, rx_tail, rx_lost;
    volatile uint8_t  tx[UART_TX_SIZE];
    volatile uint16_t tx_head, tx_tail;
} uart_buf_t;

static uart_buf_t ub[2];

/* ---- pristup registrima po broju UART-a ---- */
static bool hw_tx_full(uint8_t i) { return i == 0 ? U1STAbits.UTXBF : U2STAbits.UTXBF; }
static void hw_tx_write(uint8_t i, uint8_t c) { if (i == 0) U1TXREG = c; else U2TXREG = c; }
static void tx_irq(uint8_t i, bool on) { if (i == 0) IEC0bits.U1TXIE = on; else IEC1bits.U2TXIE = on; }
static void rx_irq(uint8_t i, bool on) { if (i == 0) IEC0bits.U1RXIE = on; else IEC1bits.U2RXIE = on; }

static int8_t idx(uint8_t id) { return (id == 1) ? 0 : (id == 2) ? 1 : -1; }

void uart_init(uint8_t id, uint32_t baud)
{
    int8_t i = idx(id);
    if (i < 0) return;
    uint16_t brg = (uint16_t)((FCY + 2UL * baud) / (4UL * baud) - 1UL);   /* zaokruzeno */

    ub[i].rx_head = ub[i].rx_tail = ub[i].rx_lost = 0;
    ub[i].tx_head = ub[i].tx_tail = 0;

    if (i == 0) {
        TRISFbits.TRISF2 = 1;               /* U1RX ulaz */
        U1MODE = 0;
        U1MODEbits.BRGH = 1;                /* 8N1, brzi mod */
        U1BRG = brg;
        U1STA = 0;                          /* URXISEL = 00: prekid za svaki znak, UTXISEL = 00 */
        IFS0bits.U1RXIF = 0; IFS0bits.U1TXIF = 0;
        IPC2bits.U1RXIP = 5; IPC3bits.U1TXIP = 3;
        U1MODEbits.UARTEN = 1;
        U1STAbits.UTXEN = 1;
        __delay32(FCY / baud + 1);          /* jedno trajanje bita prije prvog znaka (Microchip primjer) */
    } else {
        TRISFbits.TRISF4 = 1;               /* U2RX ulaz */
        U2MODE = 0;
        U2MODEbits.BRGH = 1;
        U2BRG = brg;
        U2STA = 0;
        IFS1bits.U2RXIF = 0; IFS1bits.U2TXIF = 0;
        IPC7bits.U2RXIP = 5; IPC7bits.U2TXIP = 3;
        U2MODEbits.UARTEN = 1;
        U2STAbits.UTXEN = 1;
        __delay32(FCY / baud + 1);          /* jedno trajanje bita prije prvog znaka (Microchip primjer) */
    }
    rx_irq(i, true);
}

/* ---- prijem ---- */
static void rx_isr(uint8_t i)
{
    while (i == 0 ? U1STAbits.URXDA : U2STAbits.URXDA) {
        uint8_t c = (i == 0) ? (uint8_t)U1RXREG : (uint8_t)U2RXREG;
        uint16_t next = (ub[i].rx_head + 1) & (UART_RX_SIZE - 1);
        if (next != ub[i].rx_tail) { ub[i].rx[ub[i].rx_head] = c; ub[i].rx_head = next; }
        else ub[i].rx_lost++;
    }
    if (i == 0 ? U1STAbits.OERR : U2STAbits.OERR) {      /* prekoracenje hardverskog FIFO-a */
        ub[i].rx_lost++;
        if (i == 0) U1STAbits.OERR = 0; else U2STAbits.OERR = 0;
    }
}

int16_t uart_getc(uint8_t id)
{
    int8_t i = idx(id);
    if (i < 0 || ub[i].rx_head == ub[i].rx_tail) return -1;
    uint8_t c = ub[i].rx[ub[i].rx_tail];
    ub[i].rx_tail = (ub[i].rx_tail + 1) & (UART_RX_SIZE - 1);
    return c;
}

uint16_t uart_rx_count(uint8_t id)
{
    int8_t i = idx(id);
    if (i < 0) return 0;
    return (ub[i].rx_head - ub[i].rx_tail) & (UART_RX_SIZE - 1);
}

uint16_t uart_rx_overflows(uint8_t id)
{
    int8_t i = idx(id);
    return (i < 0) ? 0 : ub[i].rx_lost;
}

/* ---- slanje ---- */
/* Prebacuje znakove iz bafera u hardverski FIFO dok ima mjesta.
   Poziva se iz prekida i iz uart_putc() (tada sa iskljucenim TX prekidom). */
static void tx_pump(uint8_t i)
{
    while (ub[i].tx_tail != ub[i].tx_head && !hw_tx_full(i)) {
        hw_tx_write(i, ub[i].tx[ub[i].tx_tail]);
        ub[i].tx_tail = (ub[i].tx_tail + 1) & (UART_TX_SIZE - 1);
    }
    tx_irq(i, ub[i].tx_tail != ub[i].tx_head);   /* prekid samo dok ima sta slati */
}

bool uart_putc(uint8_t id, char c)
{
    int8_t i = idx(id);
    if (i < 0) return false;
    tx_irq(i, false);
    uint16_t next = (ub[i].tx_head + 1) & (UART_TX_SIZE - 1);
    bool ok = (next != ub[i].tx_tail);
    if (ok) { ub[i].tx[ub[i].tx_head] = (uint8_t)c; ub[i].tx_head = next; }
    tx_pump(i);
    return ok;
}

uint16_t uart_puts(uint8_t id, const char *s)
{
    uint16_t n = 0;
    while (*s && uart_putc(id, *s++)) n++;
    return n;
}

void uart_put_u32(uint8_t id, uint32_t v)
{
    char buf[11];
    int8_t k = 10;
    buf[k] = '\0';
    do { buf[--k] = (char)('0' + v % 10UL); v /= 10UL; } while (v && k > 0);
    uart_puts(id, &buf[k]);
}

void uart_put_i32(uint8_t id, int32_t v)
{
    if (v < 0) { uart_putc(id, '-'); uart_put_u32(id, (uint32_t)(-(v + 1)) + 1UL); }
    else uart_put_u32(id, (uint32_t)v);
}

void uart_put_hex8(uint8_t id, uint8_t v)
{
    static const char h[] = "0123456789ABCDEF";
    uart_putc(id, h[v >> 4]);
    uart_putc(id, h[v & 0x0F]);
}

bool uart_tx_idle(uint8_t id)
{
    int8_t i = idx(id);
    if (i < 0) return true;
    bool sr_empty = (i == 0) ? U1STAbits.TRMT : U2STAbits.TRMT;
    return ub[i].tx_head == ub[i].tx_tail && sr_empty;
}

/* ---- prekidi ---- */
void __attribute__((interrupt, no_auto_psv)) _U1RXInterrupt(void) { rx_isr(0); IFS0bits.U1RXIF = 0; }
void __attribute__((interrupt, no_auto_psv)) _U2RXInterrupt(void) { rx_isr(1); IFS1bits.U2RXIF = 0; }
void __attribute__((interrupt, no_auto_psv)) _U1TXInterrupt(void) { IFS0bits.U1TXIF = 0; tx_pump(0); }
void __attribute__((interrupt, no_auto_psv)) _U2TXInterrupt(void) { IFS1bits.U2TXIF = 0; tx_pump(1); }
