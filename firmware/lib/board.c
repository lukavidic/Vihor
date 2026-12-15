/*
 * board.c - konfiguracioni bitovi i osnovno podesavanje pinova
 */
#include "board.h"

#if defined(BOARD_EASYPIC)
/* dsPIC33FJ256GP710A: unutrasnji oscilator FRC 7.37 MHz, bez PLL-a (vidi board.h) */
#pragma config FNOSC = FRC       /* pocetni oscilator: FRC */
#pragma config IESO = OFF        /* bez dvobrzinskog starta */
#pragma config POSCMD = NONE     /* primarni oscilator (kristal) iskljucen */
#pragma config OSCIOFNC = ON     /* OSC2 je obican I/O pin (RC15), bez izlaza takta */
#pragma config FCKSM = CSDCMD    /* bez promjene takta i nadzora takta */
#pragma config FWDTEN = OFF      /* watchdog iskljucen */
#pragma config JTAGEN = OFF      /* JTAG iskljucen, pinovi su obicni I/O */
#endif

void board_init(void)
{
#if defined(BOARD_EASYPIC)
    /* Nakon reseta su svi ANx pinovi analogni. Svi postaju digitalni,
       a analogni se ukljucuju pojedinacno preko adc_enable_pin(). */
    AD1PCFGL = 0xFFFF;
    AD1PCFGH = 0xFFFF;
    /* Ovaj cip ima dva ADC modula: pin AN0-AN15 je digitalni tek kad je bit
       postavljen i u AD1PCFGL i u AD2PCFGL (datasheet, napomena uz AD1PCFGL).
       AD2PCFGL je poslije reseta 0, pa bi digitalni ulazi na PORTB citali 0. */
    AD2PCFGL = 0xFFFF;

    LED_LAT = 0;
    LED_TRIS = 0;
#endif
}
