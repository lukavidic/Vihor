/*
 * adc.c - ADC1 za dsPIC33F
 *
 * 12 bita, automatska konverzija nakon uzorkovanja (SSRC = 111).
 * Tad = 3 * Tcy = 750 ns (najmanje 117.6 ns za 12 bita), uzorkovanje 31 Tad.
 * Jedno mjerenje traje oko (31 + 14) * 0.75 us = 34 us.
 */
#include "board.h"
#include "adc.h"

void adc_init(void)
{
    AD1CON1 = 0;
    AD1CON1bits.AD12B = 1;          /* 12-bitni mod */
    AD1CON1bits.FORM = 0;           /* cijeli broj bez znaka */
    AD1CON1bits.SSRC = 7;           /* konverzija pocinje sama nakon SAMC */
    AD1CON2 = 0;                    /* referenca AVDD/AVSS, samo CH0 */
    AD1CON3 = 0;
    AD1CON3bits.SAMC = 31;
    AD1CON3bits.ADCS = 2;           /* Tad = (ADCS + 1) * Tcy */
    AD1CON1bits.ADON = 1;
}

void adc_enable_pin(uint8_t ch)
{
    if (ch < 16) AD1PCFGL &= (uint16_t)~(1U << ch);
    else if (ch < 32) AD1PCFGH &= (uint16_t)~(1U << (ch - 16));
}

uint16_t adc_read_raw(uint8_t ch)
{
    AD1CHS0bits.CH0SA = ch;
    AD1CON1bits.DONE = 0;
    AD1CON1bits.SAMP = 1;           /* uzorkovanje, pa konverzija automatski */
    for (uint16_t n = 0; n < 2000; n++) {      /* ~34 us ocekivano, ogranicenje ~2 ms */
        if (AD1CON1bits.DONE) return ADC1BUF0;
    }
    return ADC_ERR;
}

uint16_t adc_read_mv(uint8_t ch)
{
    uint16_t raw = adc_read_raw(ch);
    if (raw == ADC_ERR) return ADC_ERR;
    return (uint16_t)(((uint32_t)raw * ADC_VREF_MV + 2047UL) / 4095UL);
}
