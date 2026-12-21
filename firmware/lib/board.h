/*
 * board.h - pinovi i takt razvojne ploce
 *
 * Trenutno: EasyPIC Fusion v7 sa dsPIC33FJ256GP710A (kompajler XC-DSC).
 * Kasnije: ploca Vihor sa PIC24FJ64GA702 (kompajler XC16) - poseban dio ispod.
 *
 * Takt: unutrasnji FRC 7.37 MHz bez PLL-a -> Fosc = 7.37 MHz, Fcy = Fosc / 2 = 3.685 MHz.
 * Isti takt su koristili raniji mikroC testovi. Sa kristalom (FNOSC = PRI, Fcy 4 MHz)
 * UART na 9600 nije radio (test 15.12.2026), pa tacna frekvencija kristala nije potvrdjena.
 */
#ifndef BOARD_H
#define BOARD_H

#define BOARD_EASYPIC 1
/* #define BOARD_VIHOR 1 */

#define FCY 3685000UL           /* FRC 7.37 MHz / 2; mora biti prije <libpic30.h> */

#include <xc.h>
#include <stdint.h>
#include <stdbool.h>

#if defined(BOARD_EASYPIC)

/* LED za provjeru rada (EasyPIC: LED na PORTB, ukljuciti prekidac za PORTB) */
#define LED_TRIS        TRISBbits.TRISB0
#define LED_LAT         LATBbits.LATB0
#define LED_TOGGLE()    (LED_LAT ^= 1)

/* Servo kule SG90 (#69): signal na RD5 = OC6, vremenska baza Timer2.
   RD0-RD4 (OC1-OC5) su zauzeti za HC-SR04 i top, a Timer3 koristi HC-SR04.
   Ploca Vihor: servo na RB14 (JoyCar kontakt P1). */
#define SERVO_TRIS      TRISDbits.TRISD5
#define SERVO_LAT       LATDbits.LATD5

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

/* Pinovi I2C1 za oporavak magistrale (i2c_bus_clear): dok je modul iskljucen,
   biblioteka sama "klika" SCL. Linije se samo spustaju na 0 (TRIS = 0, LAT = 0)
   ili otpuste (TRIS = 1); na 1 ih vuku pull-up otpornici na JoyCar ploci.
   EasyPIC: SCL1 = RG2, SDA1 = RG3. Ploca Vihor: SCL1 = RB8, SDA1 = RB9. */
#define I2C_SCL_TRIS    TRISGbits.TRISG2
#define I2C_SCL_LAT     LATGbits.LATG2
#define I2C_SCL_PORT    PORTGbits.RG2
#define I2C_SDA_TRIS    TRISGbits.TRISG3
#define I2C_SDA_LAT     LATGbits.LATG3
#define I2C_SDA_PORT    PORTGbits.RG3

/* ADC: kanal za test osnovnih drajvera (AN15 = RB15) */
#define TEST_ADC_CH     15
#define ADC_VREF_MV     3300U   /* AVDD = 3.3 V */

/* Napon baterije: JoyCar kontakt P2 (jumper na BAT) -> RB15 (AN15).
   Na ploci Vihor isti signal ide na RA1 (AN1). */
#define BATTERY_ADC_CH  15

/* HC-SR04 (JoyCar US zaglavlje): TRIG = kontakt P8, ECHO = kontakt P12.
   Na EasyPIC-u su izabrani samo digitalni pinovi, jer oni podnose 5 V
   (TRIG linija miruje na ~5 V). Oba preko serijskog otpornika 1k, kao R18 i R13 na ploci.
   ECHO se mjeri prekidom. Dva nacina (izbor ovdje):
   - OBST_USE_CN: prekid "promjena stanja" (Change Notification), bilo koja ivica;
     EasyPIC: RD4 (CN13), donja polovina PORTD kao RD1 iz starog testa (legacy/hcsr04_test.c).
     Na RA14, RA15 i RD13 (gornje polovine portova) linija stoji na ~1 V i ne radi.
   - bez OBST_USE_CN: vanjski prekid INTx sa izborom ivice; ploca Vihor: ECHO = RB7 (INT0).
   Na ploci Vihor: TRIG = RB6, ECHO = RB7 (INT0). */
#define OBST_TRIG_TRIS  TRISDbits.TRISD0
#define OBST_TRIG_LAT   LATDbits.LATD0
#define OBST_USE_CN     1
#define OBST_ECHO_TRIS  TRISDbits.TRISD4
#define OBST_ECHO_PORT  PORTDbits.RD4
#define OBST_ECHO_LAT   LATDbits.LATD4        /* samo za test pina (komande h/l u testu) */
#define OBST_CN_EN      CNEN1bits.CN13IE      /* RD4 = CN13 */
#define OBST_INT_IF     IFS1bits.CNIF
#define OBST_INT_IE     IEC1bits.CNIE
#define OBST_INT_IP     IPC4bits.CNIP
#define OBST_INT_ISR    _CNInterrupt

/* Top (kit HU-064A, konektor J2). Ploca Vihor: TOP_CHARGE = RA3, TOP_FIRE = RA4,
   CAP_V = RA0 (AN0) preko R5 (1k) i zenera D1.
   EasyPIC (test bez kita): CHARGE = RD2, FIRE = RD3 (vide se na LED-ovima PORTD),
   CAP_V = RB14 (AN14); LED-ovi za PORTB moraju biti iskljuceni, jer bi opteretili ulaz. */
#define COIL_CHARGE_TRIS  TRISDbits.TRISD2
#define COIL_CHARGE_LAT   LATDbits.LATD2
#define COIL_FIRE_TRIS    TRISDbits.TRISD3
#define COIL_FIRE_LAT     LATDbits.LATD3
#define COIL_ADC_CH       14

/* IR Distance Click (#68): mikroBUS 1. OUT (pin AN) -> RB8 (AN8), EN (pin RST) -> RC1.
   Senzor se napaja sa 3.3 V (jumperi PWR SEL na 3V3), pa je izlaz do oko 2 V.
   LED-ovi i pull-up/pull-down za PORTB moraju biti iskljuceni, jer bi opteretili ulaz.
   Ploca Vihor: OUT = RB2 (AN4), EN = RB3. */
#define IR_ADC_CH         8
#define IR_EN_TRIS        TRISCbits.TRISC1
#define IR_EN_LAT         LATCbits.LATC1

/* ESP-01 (#65): UART1 (RF2 = U1RX <- TX modula, RF3 = U1TX -> RX modula), vidi UART_ESP gore.
   RST modula na RD1 (aktivno nisko). EN (CH_PD) modula stalno na 3.3 V.
   Ploca Vihor: UART1 na RB12/RB13 (PPS), ESP_RST = RB10. */
#define ESP_RST_TRIS      TRISDbits.TRISD1
#define ESP_RST_LAT       LATDbits.LATD1

#endif /* BOARD_EASYPIC */

void board_init(void);

#endif /* BOARD_H */
