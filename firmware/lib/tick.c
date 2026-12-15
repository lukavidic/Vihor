/*
 * tick.c - Timer1 sa prekidom svake 1 ms
 * Fcy = 3.685 MHz, djelitelj 1:1 -> PR1 = 3685 - 1
 */
#include "board.h"
#include "tick.h"

static volatile uint32_t tick_count = 0;

void tick_init(void)
{
    T1CON = 0;                      /* tajmer zaustavljen, djelitelj 1:1, unutrasnji takt */
    TMR1 = 0;
    PR1 = (uint16_t)(FCY / 1000UL - 1UL);
    IPC0bits.T1IP = 4;              /* srednji prioritet */
    IFS0bits.T1IF = 0;
    IEC0bits.T1IE = 1;
    T1CONbits.TON = 1;
}

uint32_t tick_ms(void)
{
    uint32_t t;
    IEC0bits.T1IE = 0;              /* 32-bitno citanje nije atomsko na 16-bitnom CPU */
    t = tick_count;
    IEC0bits.T1IE = 1;
    return t;
}

bool tick_elapsed(uint32_t start, uint32_t ms)
{
    return (uint32_t)(tick_ms() - start) >= ms;   /* radi i kad se brojac prelije */
}

void tick_wait_ms(uint32_t ms)
{
    uint32_t start = tick_ms();
    while (!tick_elapsed(start, ms)) { }
}

void __attribute__((interrupt, no_auto_psv)) _T1Interrupt(void)
{
    tick_count++;
    IFS0bits.T1IF = 0;
}
