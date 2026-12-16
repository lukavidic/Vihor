/*
 * test_i2c.c - test oporavka I2C magistrale (issue #82)
 * Ploca: EasyPIC Fusion v7, dsPIC33FJ256GP710A, kompajler XC-DSC
 *
 * Povezivanje (kao za test motora; micro:bit NIJE u utoru):
 *   RG2 (SCL1) -> P19,  RG3 (SDA1) -> P20,  GND -> GND,  JoyCar ukljucen.
 *   SW12 prekidaci 1 i 2 ON, terminal na USB UART A, 9600 8N1.
 *
 * Komande:
 *   s  skeniranje adresa 0x08..0x77 (ocekuje se 0x38 0x60 0x70)
 *   l  nivo linija SCL i SDA
 *   z  ZAGLAVI magistralu: rucno pocne citanje sa 0x60 (registar MODE1) i stane usred bajta.
 *      Uredjaj tada drzi SDA na 0 (ako je bit koji salje 0), kao poslije reseta MCU-a usred citanja.
 *   r  oporavak (i2c_bus_clear), pa ispis broja impulsa
 *   c  stalno citanje (za test sa resetom: dok tece, pritisnuti RESET na ploci)
 *
 * Test 1 (bez reseta): z -> l (SDA = 0) -> s (skeniranje samo oporavi magistralu i nadje uredjaje)
 * Test 2 (sa resetom): c -> RESET usred citanja -> poslije starta ispis "oporavak pri pokretanju"
 * Test 3 (sigurno zaglavljena pri resetu): z -> RESET -> "SDA je bio na 0 ... oslobodjen", pa s
 */
#include "board.h"
#include <libpic30.h>
#include "tick.h"
#include "uart.h"
#include "i2c.h"

#define DBG       UART_DEBUG
#define ADR_PWM   0x60      /* PWM kontroler motora na JoyCar-u (vlastita adresa) */

static void half(void) { __delay32(FCY / 200000UL + 1); }

/* rucno (bit po bit): linija na 0 = izlaz 0, linija na 1 = otpustena (pull-up) */
static void scl(bool v) { I2C_SCL_LAT = 0; I2C_SCL_TRIS = v ? 1 : 0; half(); }
static void sda(bool v) { I2C_SDA_LAT = 0; I2C_SDA_TRIS = v ? 1 : 0; half(); }

static void ispis_linija(void)
{
    uart_puts(DBG, "SCL = ");
    uart_putc(DBG, I2C_SCL_PORT ? '1' : '0');
    uart_puts(DBG, "   SDA = ");
    uart_putc(DBG, I2C_SDA_PORT ? '1' : '0');
    uart_puts(DBG, I2C_SDA_PORT ? "\r\n" : "   (SDA na 0: magistrala zaglavljena)\r\n");
}

static void ispis_oporavka(const char *kad, int8_t r)
{
    uart_puts(DBG, kad);
    if (r == I2C_ERR_BUS) uart_puts(DBG, ": magistrala i dalje zaglavljena (JoyCar ukljucen? zice?)\r\n");
    else if (r == 0) uart_puts(DBG, ": SDA je bio na 1, magistrala slobodna (9 impulsa + STOP za svaki slucaj)\r\n");
    else uart_puts(DBG, ": SDA je bio na 0 (zaglavljena) i oslobodjen (9 impulsa + STOP)\r\n");
}

static void skeniranje(void)
{
    uart_puts(DBG, "I2C skeniranje:");
    bool nasao = false;
    for (uint8_t a = 0x08; a <= 0x77; a++) {
        if (i2c_probe(a)) { uart_puts(DBG, " 0x"); uart_put_hex8(DBG, a); nasao = true; }
    }
    uart_puts(DBG, nasao ? "\r\n" : " nijedan uredjaj\r\n");
}

/* Pocne citanje i stane poslije ACK-a, prije prvog bita podatka */
static void zaglavi(void)
{
    uint8_t reg = 0x00;                       /* pokazivac na MODE1 */
    if (i2c_write(ADR_PWM, &reg, 1) != I2C_OK) { uart_puts(DBG, "0x60 ne odgovara\r\n"); return; }

    I2C1CONbits.I2CEN = 0;                    /* modul iskljucen, linije rucno */
    sda(1); scl(1);
    sda(0); scl(0);                           /* START */
    uint8_t b = (uint8_t)((ADR_PWM << 1) | 1);/* adresa + citanje */
    for (uint8_t k = 0; k < 8; k++) {
        sda((b & 0x80) != 0); scl(1); scl(0);
        b <<= 1;
    }
    sda(1); scl(1);                           /* 9. takt: ACK od uredjaja */
    bool ack = !I2C_SDA_PORT;
    scl(0);                                   /* uredjaj sad postavlja prvi bit podatka na SDA */
    scl(1);                                   /* SCL pusten, i nista vise: bajt ostaje nezavrsen */
    uart_puts(DBG, ack ? "Citanje prekinuto usred bajta. " : "Nema ACK od 0x60. ");
    ispis_linija();
}

int main(void)
{
    board_init();
    tick_init();
    uart_init(UART_DEBUG, DEBUG_BAUD);
    int8_t r0 = i2c_init(I2C_HZ);

    uart_puts(DBG, "\r\n=== Vihor: test oporavka I2C (#82) ===\r\n");
    uart_puts(DBG, "s skeniranje, l linije, z zaglavi, r oporavak, c stalno citanje\r\n");
    ispis_oporavka("Oporavak pri pokretanju", r0);

    bool citaj = false;
    uint32_t n_cit = 0;
    uint32_t t_led = tick_ms();
    uint32_t t_cit = tick_ms();

    while (1) {
        if (tick_elapsed(t_led, 500)) { t_led += 500; LED_TOGGLE(); }

        if (citaj) {                          /* citanje bez pauze, da reset sigurno pogodi sredinu */
            uint8_t reg = 0x00, v;
            if (i2c_write_read(ADR_PWM, &reg, 1, &v, 1) == I2C_OK) n_cit++;
            if (tick_elapsed(t_cit, 1000)) {
                t_cit += 1000;
                uart_puts(DBG, "citanja: ");
                uart_put_u32(DBG, n_cit);
                uart_puts(DBG, "  (pritisni RESET)\r\n");
            }
        }

        int16_t c = uart_getc(DBG);
        if (c == 's') skeniranje();
        else if (c == 'l') ispis_linija();
        else if (c == 'z') { citaj = false; zaglavi(); }
        else if (c == 'r') { ispis_oporavka("Oporavak", i2c_bus_clear()); I2C1CONbits.I2CEN = 1; }
        else if (c == 'c') { citaj = !citaj; t_cit = tick_ms(); uart_puts(DBG, citaj ? "Stalno citanje UKLJUCENO\r\n" : "Stalno citanje iskljuceno\r\n"); }
    }
    return 0;
}
