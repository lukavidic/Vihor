/*
 * board.c - konfiguracioni bitovi i osnovno podesavanje pinova
 */
#include "board.h"

#if defined(BOARD_EASYPIC)
/* dsPIC33FJ256GP710A: primarni oscilator XT (kristal 8 MHz), bez PLL-a */
#pragma config FNOSC = PRI       /* pocetni oscilator: primarni */
#pragma config IESO = OFF        /* bez dvobrzinskog starta */
#pragma config POSCMD = XT       /* XT mod (3-10 MHz) */
#pragma config OSCIOFNC = OFF    /* OSC2 je izlaz oscilatora */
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

    LED_LAT = 0;
    LED_TRIS = 0;
#endif
}
