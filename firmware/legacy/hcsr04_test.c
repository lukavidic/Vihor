/*
 * Test ECHO linije HC-SR04 na pinu P12 JoyCar ploče
 * Ploča: EasyPIC Fusion v7, dsPIC33FJ256GP710A, mikroC PRO for dsPIC
 * Takt projekta 8 MHz. Biblioteke nisu potrebne.
 *
 * Spajanje:
 *   RD0 -> pin P8 na JoyCar-u (TRIG)
 *   RD1 <- pin P12 na JoyCar-u, preko otpornika 1 kOhm u seriji
 *   GND EasyPIC-a -- GND JoyCar-a
 *   HC-SR04 u bloku US, JoyCar uključen, micro:bit nije u utoru.
 *
 * VAŽNO: na liniju ECHO se ne stavlja djelitelj napona ni pull-up otpornik.
 * Signal na P12 je oko 3.3 V (između pina E i P12 je čip oznake W1), pa bi
 * ga djelitelj spustio ispod praga jedinice i impuls se ne bi vidio.
 *
 * Program okida senzor 5 puta u sekundi i mjeri trajanje impulsa tajmerom.
 * LED diode (PORTB):
 *   RB7 = nivo linije u mirovanju (upaljena = visoko; očekuje se ugašena)
 *   RB6 = nakon okidanja se linija promijenila (impuls postoji)
 *   RB0-RB5 = udaljenost u cm (0-63), binarno
 */

#define TRIG     LATD0_bit
#define TRIG_DIR TRISD0_bit
#define ECHO     RD1_bit
#define ECHO_DIR TRISD1_bit

void main() {
  unsigned int n;
  unsigned int t;
  unsigned long us;
  unsigned int cm;
  char mir;
  unsigned char led;

  AD1PCFGL = 0xFFFF;
  AD1PCFGH = 0xFFFF;
  TRISB = 0x0000;
  LATB  = 0x00;
  TRIG_DIR = 0;
  ECHO_DIR = 1;
  TRIG = 0;

  // Timer1: takt Fcy = 4 MHz, djelitelj 1:8, jedan korak = 2 us
  T1CON = 0x8010;

  Delay_ms(500);

  while (1) {
    mir = ECHO;                    // nivo u mirovanju
    led = mir ? 0x80 : 0x00;

    TRIG = 1;
    Delay_us(15);
    TRIG = 0;

    // čekanje da se linija promijeni u odnosu na mirovanje (do oko 30 ms)
    n = 0;
    while ((ECHO == mir) && n < 3000) { Delay_us(10); n++; }

    if (n < 3000) {
      led |= 0x40;                 // promjena viđena
      TMR1 = 0;
      while ((ECHO != mir) && TMR1 < 20000) ;   // najviše 40 ms
      t = TMR1;
      us = (unsigned long)t * 2;   // trajanje u mikrosekundama
      cm = (unsigned int)(us / 58);
      if (cm > 63) cm = 63;
      led |= (unsigned char)cm;
    }

    LATB = led;
    Delay_ms(200);
  }
}
