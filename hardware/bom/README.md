# Spisak komponenti za narudžbu (BOM)

**Verzija:** 0.5
**Ploča:** Vihor v1.1 (nakon #60)
**Dobavljač dijelova:** Mouser (mouser.com) · **Ploča:** JLCPCB, vidi [`../fab/README.md`](../fab/README.md)

Količine su za **1 ploču**, sa rezervom za sitne SMD dijelove. Za drugu ploču dovoljno je udvostručiti kolonu "Po ploči" (rezerve su već uračunate).

Šifra proizvođača (MPN) je ono što se ukucava u pretragu na Mouseru. Mouser broj je šifra dijela kod Mousera (tabela 1 provjerena 29.11.2026, tabela 2 i D1 provjereni 16.12.2026).

## 1. Dijelovi koji se naručuju

| Oznake | Vrijednost | Kućište (footprint) | Tip | Proizvođač | MPN | Po ploči | Naručiti | Mouser broj |
|---|---|---|---|---|---|---|---|---|
| R1, R2, R3, R4, R6, R8, R10, R15 | 10k | 0805 | otpornik 1 % | Yageo | RC0805FR-0710KL | 8 | 20 | 603-RC0805FR-0710KL |
| R5, R9, R13, R18 | 1k | 0805 | otpornik 1 % | Yageo | RC0805FR-071KL | 4 | 10 | 603-RC0805FR-071KL |
| R11 | 0R | 0805 | kratkospojnik 0 Ω | Yageo | RC0805JR-070RL | 1 | 10 | 603-RC0805JR-070RL |
| C3, C4, C6 | 100nF | 0805 | keramički X7R, 50 V | KEMET | C0805C104K5RACTU | 3 | 10 | 80-C0805C104K5R |
| C2, C5, C7 | 10uF | 0805 | keramički X5R, 25 V | Samsung | CL21A106KAYNNNE | 3 | 10 | 187-CL21A106KAYNNNE |
| C1 | 100uF | radijalni Ø6.3 mm, korak 2.5 mm | elektrolitski, 10 V, 105 °C | Nichicon | UPM1A101MED1TD | 1 | 2 | 647-UPM1A101MED1TD |
| D2 | LED zelena | 0805 | LED | Lite-On | LTST-C171GKT | 1 | 5 | 859-LTST-C171GKT |
| D1 | zener 3.3 V | SOD-123 | zener 500 mW, zaštita ulaza VCAP_SENSE | Diodes Inc. | BZT52C3V3-7-F | 1 | 5 | 621-BZT52C3V3-F |
| SW1 | taster | 6 × 6 mm, THT | taster | TE Connectivity | 1825910-6 | 1 | 2 | 650-1825910-6 |
| J1, J2, J3, J4, J6, JP1, TP7 | letvica muška | 2.54 mm, 1 red | letvica 1 × 40, lomi se na komade (4+6+5+2+4+2+1 = 24 pina; u TP7 se lemi 1 pin za kvačicu mase sonde) | Würth | 61304011121 | 1 | 2 | 710-61304011121 |
| JP1 | kratkospojnik | 2.54 mm | jumper kapica | Würth | 60900213421 | 1 | 3 | 710-60900213421 |
| U1 (podnožje) | letvica ženska 2 × 4 | 2.54 mm, 2 reda | podnožje za ESP-01 | Würth | 61300821821 | 1 | 2 | 710-61300821821 |

## 2. Dijelovi za prepravku kita topa (#59)

Nisu na našoj ploči: leme se na pločicu kita HU-064A, da bi PIC preko J2 mogao puniti top, mjeriti napon kondenzatora i pucati (`docs/architecture/hwsw-interface.md`, odjeljak 5). Tačna šema prepravke je u #59.

| Dio | Vrijednost | Kućište | Namjena | Proizvođač | MPN | Naručiti | Mouser broj |
|---|---|---|---|---|---|---|---|
| MOSFET | N-kanal 55 V, logic level | TO-220 | uključuje punjenje (umjesto ruke na K1), gejt na TOP_CHARGE | Infineon | IRLZ44NPBF | 2 | 942-IRLZ44NPBF |
| tiristor (SCR) | 500 V, 12 A | TO-220 | ispaljivanje (paralelno sa K2), gejt na TOP_FIRE | WeEn | BT151-500R,127 | 2 | 771-BT151-500R |
| dioda | 1000 V, 3 A | DO-201 | preko kalema | Diotec | 1N5408 | 2 | 637-1N5408 |
| otpornik | 1M, 1/4 W, 1 % | THT | djelitelj napona C1 (gornji) | Yageo | MFR-25FRF52-1M | 5 | 603-MFR-25FRF521M |
| otpornik | 33k, 1/4 W, 1 % | THT | djelitelj napona C1 (donji) | Yageo | MFR-25FRF52-33K | 5 | 603-MFR-25FRF52-33K |
| otpornik | 1k, 1/4 W, 1 % | THT | prepravka kita (#59) | Yageo | MFR-25FRF52-1K | 5 | 603-MFR-25FRF521K |
| otpornik | 150R, 1/4 W, 1 % | THT | prepravka kita (#59) | Yageo | MFR-25FRF52-150R | 5 | 603-MFR-25FRF52150R |
| otpornik | 100R, 1/4 W, 1 % | THT | prepravka kita (#59) | Yageo | MFR-25FRF52-100R | 5 | 603-MFR-25FRF52100R |

Po dva poluprovodnika (jedan rezervni), otpornici po pet.

## 3. Dijelovi koje već imamo

| Oznaka | Dio | Napomena |
|---|---|---|
| IC1 | PIC24FJ64GA702-I/SO | SOIC-28 |
| U1 | ESP-01 (ESP8266) | AT firmver 1.7.4, 9600 baud (priprema u `hardware.md`, 10.10) |
| — | HC-SR04 | na JoyCar ploči |
| — | IR Distance Click | na kuli, kabl na J1 |
| — | SG90 servo | na JoyCar zaglavlju |

## 4. Ne ugrađuju se (DNP)

| Oznake | Vrijednost | Razlog |
|---|---|---|
| R12 | 10k | donji dio djelitelja za VBAT_SENSE; JoyCar već ima djelitelj na P2 |
| R14, R16 | 10k | I2C pull-up na SDA i SCL; JoyCar ploča ih već ima (izmjereno) |
| R17 | 0R | premosnica EDGE_3V → +3.3V; ostaje otvorena dok se ne provjeri smjer napajanja na kontaktu 3V |
| R7 | — | djelitelj za napon kondenzatora je na strani topa, pa na ploči nije potreban |
| F1 | — | kit topa ima svoje baterije, VBAT_TOP (J2-1) se ne koristi; JP1 se ne stavlja |

Razlozi su detaljno u `docs/architecture/hardware.md`, odjeljak 9.3.

Na ploči ostaju prazna mjesta. Za njih nije potrebno ništa naručiti (0R i 10k iz tabele 1 imaju rezervu ako zatreba).

## 5. Ostalo (nije na šemi)

| Dio | Količina | Gdje |
|---|---|---|
| Dupont kablovi žensko–žensko, 10–20 cm | 1 set | lokalno |
| Pasta/žica za lemljenje, flux | — | imamo (laboratorija) |

## 6. Cijena

| Stavka | Iznos |
|---|---|
| Dijelovi (Mouser, tabela 1) | najviše oko 14 € (procjena 29.11.2026, po cijeni za 1 komad; za 10 i više komada je cijena niža) |
| D1 (zener) | oko 0.1 € po komadu |
| Dijelovi za prepravku topa (tabela 2) | TBD (cijene nisu očitane; jeftini standardni dijelovi) |
| Dostava | TBD (zavisi od načina slanja u trenutku narudžbe) |
| **Ukupno** | **oko 15 € + tabela 2 + dostava** |

Cijene su očitane sa Mousera 29.11.2026 i mijenjaju se. Tačan iznos se vidi u korpi kad se narudžba šalje.

## Kako naručiti

1. Na mouser.com: **Tools → BOM Tool → Upload** fajla `mouser-upload.csv`.
2. U koraku **Mapping** povezati kolone: Manufacturer Part Number, Manufacturer, **Quantity**, Customer Part Number.
3. Provjeriti da je svaki dio nađen i da su količine kao u koloni "Naručiti" u tabelama 1 i 2.
4. Dodati u korpu i naručiti.

## Fajlovi

- `vihor-bom.csv`: BOM izvezen iz KiCada (sve oznake, vrijednosti, footprinti)
- `mouser-upload.csv`: MPN i količine za Mouser BOM Tool (upload umjesto ručnog dodavanja), tabele 1 i 2
- `vihor-narudzba-mouser.xlsx`: ista narudžba u obliku tabele za profesora (Naziv, Mouser No, Količina, MouserURL)
