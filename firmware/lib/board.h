/*
 * board.h - pinovi i takt razvojne ploce
 *
 * Trenutno: EasyPIC Fusion v7 sa dsPIC33FJ256GP710A (kompajler XC-DSC).
 * Kasnije: ploca Vihor sa PIC24FJ64GA702 (kompajler XC16) - poseban dio ispod.
 *
 * Takt: kristal 8 MHz bez PLL-a -> Fosc = 8 MHz, Fcy = Fosc / 2 = 4 MHz.
 * (Potvrdjeno ranijim testovima: UART 9600 sa BRGH = 1 i BRG = 103.)
 */
#ifndef BOARD_H
#define BOARD_H

#define BOARD_EASYPIC 1
/* #define BOARD_VIHOR 1 */

#define FCY 4000000UL           /* mora biti prije <libpic30.h> */

#include <xc.h>
#include <stdint.h>
#include <stdbool.h>

#if defined(BOARD_EASYPIC)

/* LED za provjeru rada (EasyPIC: LED na PORTB, ukljuciti prekidac za PORTB) */
#define LED_TRIS        TRISBbits.TRISB0
#define LED_LAT         LATBbits.LATB0
#define LED_TOGGLE()    (LED_LAT ^= 1)

/* UART-ovi (dsPIC33F ima fiksne pinove)
 *   UART1: RF2 = U1RX, RF3 = U1TX  -> ESP-01
 *   UART2: RF4 = U2RX, RF5 = U2TX  -> USB UART A (SW12: prekidaci 1 i 2 ON) -> debug
 */
#define UART_ESP        1
#define UART_DEBUG      2
#define ESP_BAUD        9600UL
#define DEBUG_BAUD      9600UL

/* I2C1: RG2 = SCL1, RG3 = SDA1 (pull-up otpornici su na JoyCar ploci) */
#define I2C_HZ          100000UL

/* ADC: kanal za test osnovnih drajvera (AN15 = RB15) */
#define TEST_ADC_CH     15
#define ADC_VREF_MV     3300U   /* AVDD = 3.3 V */

#endif /* BOARD_EASYPIC */

void board_init(void);

#endif /* BOARD_H */
