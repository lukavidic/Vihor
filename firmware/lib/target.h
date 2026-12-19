/*
 * target.h - senzor za metu: IR Distance Click (Sharp GP2Y0A60SZ0F)
 *
 * Senzor daje analogni napon koji opada sa udaljenoscu (nelinearno).
 * Biblioteka svakih TARGET_SAMPLE_MS uzme jedno ADC mjerenje, cuva zadnjih
 * TARGET_SAMPLES mjerenja i racuna prosjek bez dva najveca i dva najmanja
 * (senzor ima kratke smetnje pri impulsima svoje LED diode). Udaljenost se
 * dobija iz kalibracione tabele (izmjereno, hwsw-interface.md 3.1).
 *
 * Rad bez blokiranja: target_update() se poziva u glavnoj petlji.
 * Jedno ADC mjerenje traje oko 34 us.
 *
 * Potrebno prije upotrebe: board_init(), tick_init(), adc_init().
 *
 *   target_init();
 *   while (1) {
 *       target_update();
 *       if (target_is_detected()) d = target_get_distance_mm();
 *   }
 */
#ifndef TARGET_H
#define TARGET_H

#include <stdint.h>
#include <stdbool.h>

#define TARGET_NONE        0xFFFFU   /* nema mete (predaleko ili prazan prostor) ili mjerenje nije spremno */
#define TARGET_MIN_MV        330U    /* ispod ovog napona nema mete (oko 85 cm); TBD sa stvarnom metom */
#define TARGET_SAMPLE_MS       4U    /* razmak mjerenja (senzor osvjezava izlaz oko svakih 16.5 ms) */
#define TARGET_SAMPLES         8U    /* broj mjerenja u prosjeku (8 x 4 ms = 32 ms) */
#define TARGET_START_MS       50U    /* poslije ukljucenja: oko 3 periode senzora prije prvog mjerenja */

#define TARGET_ERR_ADC       (-1)    /* ADC nije zavrsio mjerenje */

void     target_init(void);                /* pinovi, ADC kanal, senzor ukljucen */
int8_t   target_update(void);              /* zvati stalno u petlji; 0 = OK, TARGET_ERR_ADC */
void     target_enable(void);              /* EN = 1: senzor radi */
void     target_disable(void);             /* EN = 0: senzor iskljucen, izlaz pada na 0 V */
bool     target_is_enabled(void);
bool     target_is_ready(void);            /* ima TARGET_SAMPLES mjerenja od ukljucenja */
uint16_t target_get_mv(void);              /* filtriran napon na OUT u mV, ili TARGET_NONE ako nije spremno */
uint16_t target_get_distance_mm(void);     /* udaljenost u mm, ili TARGET_NONE */
bool     target_is_detected(void);         /* meta postoji (napon >= TARGET_MIN_MV) */
uint16_t target_mv_to_mm(uint16_t mv);     /* tabela: napon -> udaljenost (bez praga) */
uint16_t target_get_error_count(void);     /* broj neuspjelih ADC mjerenja */

#endif
