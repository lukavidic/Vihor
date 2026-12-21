/*
 * wifi_secrets.example.h - primjer podataka za WiFi (#65)
 *
 * Kopirati ovaj fajl u wifi_secrets.h (isti folder, firmware/lib/) i upisati
 * prave podatke. wifi_secrets.h je u firmware/.gitignore i NE ide u repozitorijum.
 */
#ifndef WIFI_SECRETS_H
#define WIFI_SECRETS_H

#define WIFI_SSID         "ime_mreze"        /* mreza na 2.4 GHz (ESP-01 ne vidi 5 GHz) */
#define WIFI_PASS         "lozinka"
#define WIFI_SERVER_IP    "192.168.1.100"    /* IPv4 adresa racunara (Windows: ipconfig) */
#define WIFI_SERVER_PORT  8084U              /* app-interface.md, 2 */

#endif
