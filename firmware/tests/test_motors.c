/*
 * test_motors.c - jedinicni test biblioteke motors (issue #66)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * VOZILO PODIGNI SA STOLA (tockovi u zraku) prije ukljucivanja!
 *
 * Povezivanje (micro:bit NIJE u utoru JoyCar-a):
 *   RG2 (SCL1) -> P19 (SCL) na JoyCar zaglavlju
 *   RG3 (SDA1) -> P20 (SDA) na JoyCar zaglavlju
 *   GND EasyPIC-a -> GND JoyCar-a
 *   Bez dodatnih otpornika: JoyCar ima pull-up na 3.3 V.
 *   SW12 prekidaci 1 i 2 ON, terminal na USB UART A, 9600 8N1.
 *
 * Komande (terminal):
 *   w naprijed   s nazad   a okret lijevo   d okret desno
 *   q skretanje lijevo u voznji   e skretanje desno u voznji
 *   razmak = stop (svi kanali 0)   b = meko kocenje (svi 255)
 *   + / - brzina +-10 %   l = ogranicenje 50 % (FR-13) ukljuci/iskljuci
 *   t = automatski test (sve komande redom, po 2 s)
 *   k = kalibracija praga: PWM 60..200 korak 10, po 1.5 s (zapisati kad koji tocak krene)
 *   bilo koja komanda prekida automatski test i kalibraciju
 */
#include "board.h"
#include "tick.h"
#include "uart.h"
#include "i2c.h"
#include "motors.h"

#define DBG UART_DEBUG

static int8_t brzina = 60;           /* % */

static void ispis_rezultat(const char *naziv, int8_t r)
{
    int8_t l, d;
    motors_get_speed(&l, &d);
    uart_puts(DBG, naziv);
    uart_puts(DBG, ": L=");
    uart_put_i32(DBG, l);
    uart_puts(DBG, "% D=");
    uart_put_i32(DBG, d);
    uart_puts(DBG, "% limit=");
    uart_put_u32(DBG, motors_get_limit());
    uart_puts(DBG, "%  I2C: ");
    if (r == I2C_OK) uart_puts(DBG, "OK");
    else if (r == I2C_ERR_NACK) uart_puts(DBG, "NACK (nema odgovora 0x70)");
    else if (r == I2C_ERR_TIMEOUT) uart_puts(DBG, "TIMEOUT");
    else uart_puts(DBG, "greska magistrale");
    uart_puts(DBG, "\r\n");
}

/* ---- automatski test: niz koraka po 2 s ---- */
typedef struct { const char *naziv; int8_t l, d; } korak_t;
static const korak_t koraci[] = {
    {"Naprijed 60 %",          60,  60},
    {"Stop",                    0,   0},
    {"Nazad 60 %",            -60, -60},
    {"Stop",                    0,   0},
    {"Okret lijevo",          -60,  60},
    {"Stop",                    0,   0},
    {"Okret desno",            60, -60},
    {"Stop",                    0,   0},
    {"Skretanje lijevo",       30,  60},
    {"Skretanje desno",        60,  30},
    {"Stop",                    0,   0},
    {"Naprijed 100 % (limit 50)", 100, 100},
    {"Stop",                    0,   0},
};
#define BROJ_KORAKA (sizeof(koraci) / sizeof(koraci[0]))

static int8_t auto_korak = -1;       /* -1 = automatski test ne radi */
static uint32_t auto_t;

static void auto_start(void) { auto_korak = 0; auto_t = tick_ms() - 2000; }

static void auto_run(void)
{
    if (auto_korak < 0 || !tick_elapsed(auto_t, 2000)) return;
    auto_t = tick_ms();
    if (auto_korak >= (int8_t)BROJ_KORAKA) {
        motors_set_limit(100);
        ispis_rezultat("Automatski test gotov", motors_stop());
        auto_korak = -1;
        return;
    }
    const korak_t *k = &koraci[auto_korak];
    motors_set_limit(auto_korak == (int8_t)BROJ_KORAKA - 2 ? 50 : 100);
    ispis_rezultat(k->naziv, motors_drive(k->l, k->d));
    auto_korak++;
}

/* ---- kalibracija praga pokretanja ---- */
static int16_t kal_pwm = -1;          /* -1 = kalibracija ne radi */
static uint32_t kal_t;

static void kal_run(void)
{
    if (kal_pwm < 0 || !tick_elapsed(kal_t, 1500)) return;
    kal_t = tick_ms();
    if (kal_pwm > 200) {
        motors_stop();
        uart_puts(DBG, "Kalibracija gotova, motori stoje\r\n");
        kal_pwm = -1;
        return;
    }
    int8_t r = motors_set_raw(0, (uint8_t)kal_pwm, 0, (uint8_t)kal_pwm);  /* oba naprijed */
    uart_puts(DBG, "PWM = ");
    uart_put_u32(DBG, (uint32_t)kal_pwm);
    uart_puts(DBG, r == I2C_OK ? "  (zapisi da li se lijevi/desni vrti)\r\n" : "  I2C GRESKA\r\n");
    kal_pwm += 10;
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    i2c_init(I2C_HZ);

    uart_puts(DBG, "\r\n=== Vihor: test motora (#66) ===\r\n");
    uart_puts(DBG, "w/s/a/d/q/e voznja, razmak stop, b kocenje, +/- brzina, l limit, t auto, k kalibracija\r\n");
    tick_wait_ms(500);                       /* JoyCar ploca se pali zajedno sa EasyPIC-om */
    ispis_rezultat("Init", motors_init());

    uint32_t t_led = tick_ms();
    while (1) {
        if (tick_elapsed(t_led, 500)) { t_led += 500; LED_TOGGLE(); }

        auto_run();
        kal_run();

        int16_t c = uart_getc(DBG);
        if (c < 0) continue;
        if (auto_korak >= 0 || kal_pwm >= 0) {          /* svaka komanda prekida test */
            auto_korak = -1; kal_pwm = -1;
            motors_set_limit(100);
            ispis_rezultat("Prekinuto", motors_stop());
            continue;
        }
        switch (c) {
            case 'w': ispis_rezultat("Naprijed", motors_drive(brzina, brzina)); break;
            case 's': ispis_rezultat("Nazad", motors_drive(-brzina, -brzina)); break;
            case 'a': ispis_rezultat("Okret lijevo", motors_drive(-brzina, brzina)); break;
            case 'd': ispis_rezultat("Okret desno", motors_drive(brzina, -brzina)); break;
            case 'q': ispis_rezultat("Skretanje lijevo", motors_drive(brzina / 2, brzina)); break;
            case 'e': ispis_rezultat("Skretanje desno", motors_drive(brzina, brzina / 2)); break;
            case ' ': ispis_rezultat("Stop", motors_stop()); break;
            case 'b': ispis_rezultat("Meko kocenje", motors_brake()); break;
            case '+': if (brzina <= 90) brzina += 10;
                      uart_puts(DBG, "Brzina "); uart_put_i32(DBG, brzina); uart_puts(DBG, " %\r\n"); break;
            case '-': if (brzina >= 20) brzina -= 10;
                      uart_puts(DBG, "Brzina "); uart_put_i32(DBG, brzina); uart_puts(DBG, " %\r\n"); break;
            case 'l': motors_set_limit(motors_get_limit() == 100 ? 50 : 100);
                      uart_puts(DBG, "Ogranicenje "); uart_put_u32(DBG, motors_get_limit()); uart_puts(DBG, " %\r\n"); break;
            case 't': uart_puts(DBG, "Automatski test (bilo koji taster prekida)\r\n"); auto_start(); break;
            case 'k': uart_puts(DBG, "Kalibracija praga (bilo koji taster prekida)\r\n");
                      kal_pwm = 60; kal_t = tick_ms() - 1500; break;
            case 'i': ispis_rezultat("Init", motors_init()); break;
            default: break;
        }
    }
    return 0;
}
