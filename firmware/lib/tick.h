/*
 * tick.h - sistemsko vrijeme u milisekundama (Timer1, prekid svake 1 ms)
 *
 * Pravilo za sve biblioteke: bez __delay_ms() i cekanja u petlji.
 * Umjesto toga se pamti vrijeme pocetka i provjerava tick_elapsed().
 *
 *   uint32_t t = tick_ms();
 *   ...
 *   if (tick_elapsed(t, 500)) { t += 500; LED_TOGGLE(); }
 */
#ifndef TICK_H
#define TICK_H

#include <stdint.h>
#include <stdbool.h>

void     tick_init(void);
uint32_t tick_ms(void);                               /* ms od pokretanja */
bool     tick_elapsed(uint32_t start, uint32_t ms);   /* da li je proslo ms od start */
void     tick_wait_ms(uint32_t ms);                   /* blokira - SAMO u testovima */

#endif
