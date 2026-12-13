/*
 * adc.h - ADC1, 12-bitni mod, jedan kanal po mjerenju
 *
 * Referenca je AVDD (3.3 V). Pin se prije mjerenja mora ukljuciti kao analogni:
 *   adc_enable_pin(15);   // AN15 = RB15
 */
#ifndef ADC_H
#define ADC_H

#include <stdint.h>

#define ADC_ERR  0xFFFF       /* mjerenje nije zavrseno na vrijeme */

void     adc_init(void);
void     adc_enable_pin(uint8_t ch);   /* ch = 0..31 (ANx) */
uint16_t adc_read_raw(uint8_t ch);     /* 0..4095 ili ADC_ERR */
uint16_t adc_read_mv(uint8_t ch);      /* napon na pinu u mV ili ADC_ERR */

#endif
