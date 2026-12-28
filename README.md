# Vihor

Autonomna mobilna platforma sa integrisanim elektromagnetskim topom. Vozilo se zasniva na JoyCar platformi (Joy-IT), a naša ploča (PCB) zamjenjuje micro:bit i upravlja kretanjem, senzorima, topom i WiFi komunikacijom. Vozilo autonomno traži i gađa pokretnu metu na suparničkom vozilu istog tipa, izbjegava prepreke, a START i STOP, stanje vozila i log poruke idu preko WiFi-ja između vozila i aplikacije na računaru.

Projekat iz računarske elektronike (RE/MKS 26/27).

## Sistem u kratkim crtama

| Dio | Opis |
|---|---|
| Mikrokontroler | PIC24FJ64GA702 |
| WiFi | ESP8266 (ESP-01), AT komande preko UART-a |
| Senzori | HC-SR04 (prepreke), IR Distance Click (meta) |
| Vozilo | JoyCar (motori i drajveri na JoyCar ploči, I2C) |
| Napajanje | 4 × AA baterije, naponi sa zaglavlja JoyCar ploče |
| Top | Elektromagnetski top (coilgun), kit HU-064A sa svojim baterijama (2 × AA) |
| Aplikacija | Java (JavaFX), TCP server: komande START i STOP, stanje vozila i prikaz logova |

## Dokumentacija

| Dokument | Sadržaj |
|---|---|
| [Specifikacija zahtjeva](docs/Specifikacija-zahtjeva.md) | Funkcionalni i nefunkcionalni zahtjevi, mašine stanja, format logova |
| [HW/SW interfejs](docs/architecture/hwsw-interface.md) | Napajanje, pinovi mikrokontrolera, JoyCar interfejs, komunikacioni protokol |
| [Hardverska arhitektura](docs/architecture/hardware.md) | Blok dijagram, napajanje, konektori, mjerenja |
| [Softverska arhitektura](docs/architecture/software.md) | Moduli firmvera, mašine stanja, aplikacija |
| [Aplikacija: interfejs i poruke](docs/architecture/app-interface.md) | Komande, format log poruka, tok veze između vozila i aplikacije |
| [Aplikacija: dizajn GUI-ja](docs/architecture/app-gui.md) | Izgled prozora, stanja aplikacije i ponašanje dugmadi, sa skicama |
| [Spisak komponenti](docs/components.md) | Sve komponente sa slikama i osnovnim podacima |
| [Električna šema (PDF)](docs/Vihor.pdf) | Svi listovi šeme: naslovni list, blok šema i moduli |

## Aplikacija

PC aplikacija je u folderu `app/` (Java + JavaFX, Maven).

- **Potrebno:** JDK **21** ili noviji. Maven ne treba instalirati: wrapper (`mvnw`) ga sam preuzme pri prvom pokretanju.
- **Pokretanje** iz foldera `app/`:

  ```
  ./mvnw javafx:run        (Linux, macOS)
  .\mvnw.cmd javafx:run    (Windows)
  ```

- **Testiranje bez vozila:** dok aplikacija radi, u drugom terminalu iz foldera `app/` pokreni `python3 tools/lazno_vozilo.py` (na Windowsu `python tools/lazno_vozilo.py`). Skripta glumi vozilo: šalje HELLO i STAT, odgovara na START i STOP, a komande su opisane na vrhu skripte.
- Aplikacija čeka vozilo na portu **8084**. Firewall na računaru mora propustiti taj port: Windows pri prvom pokretanju pita da li Java smije koristiti mrežu, i treba dozvoliti bar za privatne mreže.
- Na Javi 24 i novijoj JavaFX 21 ispisuje upozorenje `sun.misc.Unsafe ... will be removed in a future release`. Upozorenje je bezopasno.
- Komande i format poruka su u [app-interface.md](docs/architecture/app-interface.md), a izgled i ponašanje ekrana u [app-gui.md](docs/architecture/app-gui.md).

## Organizacija rada

- Zadaci se vode na GitHub Projects tabli **Vihor SCRUM Board**, svaki zadatak je issue sa labelom `hardware` ili `software`.
- Grana `main` sadrži stabilnu verziju, a rad se objedinjuje u granu `dev`.
- Za svaki zadatak se pravi nova grana iz `dev`, imenovana kao `<broj-issuea>-kratak-opis` (npr. `3-hardverska-arhitektura-sistema`).
- Izmjene idu preko Pull Requesta prema `dev`, uz pregled barem jedne osobe. U opisu se navodi `Refs #<broj>`, a issue se zatvara ručno kad je zadatak gotov.
- Dokumenti nose broj verzije u zaglavlju, a ne u imenu grane ili fajla.

## Struktura repozitorija

```
.
├── README.md
├── LICENSE
├── .gitattributes              podešavanja gita za KiCad fajlove
├── .github/                    šabloni za issue i pull request
├── docs/
│   ├── Specifikacija-zahtjeva.md
│   ├── components.md
│   ├── Vihor.pdf               električna šema (svi listovi)
│   ├── images/                 slike komponenti
│   ├── resources/              dijagrami (mašine stanja, aktivnosti) i skice aplikacije
│   └── architecture/
│       ├── app-gui.md
│       ├── app-interface.md
│       ├── hwsw-interface.md
│       ├── hardware.md
│       └── software.md
├── hardware/
│   ├── Vihor/                  KiCad projekat (šema i ploča)
│   ├── libs/                   simboli, footprinti i 3D modeli (PIC, ESP-01, ivični konektor)
│   ├── bom/                    spisak dijelova (BOM) i narudžba za Mouser
│   └── fab/                    Gerber i drill fajlovi za izradu ploče (JLCPCB)
├── firmware/
│   ├── vihor.X/                MPLAB X projekat (XC-DSC): biblioteke i jedan program iz tests/
│   ├── lib/                    biblioteke: drajveri (board, tick, uart, i2c, adc) i po jedna za svaku komponentu
│   ├── tests/                  test za svaku biblioteku, demo mini misije i TCP server za test na računaru
│   └── legacy/                 stari mikroC testovi sa početka ispitivanja dijelova
└── app/                        PC aplikacija (Java 21, JavaFX, Maven wrapper)
    ├── tools/                  lazno_vozilo.py: lažno vozilo za testiranje (Python)
    └── src/main/
        ├── java/vihor/app/     server za vozilo, parser poruka, stanja i kontroler prozora
        └── resources/vihor/app/  main.fxml (prozor, Scene Builder) i app.css (izgled)
```

## Stanje projekta

Stanje na kraju sprinta Firmver (decembar 2026):

- **Dokumentacija:** specifikacija zahtjeva, HW/SW interfejs, hardverska i softverska arhitektura, dokumenti aplikacije i spisak komponenti su usklađeni sa šemom, kodom i rezultatima mjerenja.
- **Ploča:** PCB v1.1 je naručena (release [v0.3.1-pcb](https://github.com/lukavidic/Vihor/releases/tag/v0.3.1-pcb), BOM 0.5). Spisak dijelova je u `hardware/bom/`, a fajlovi za izradu u `hardware/fab/`.
- **Firmver:** biblioteke za sve komponente (motori, HC-SR04, IR senzor, servo, napon baterije, top i ESP-01) su u `firmware/lib/` i ispitane su na razvojnoj ploči EasyPIC Fusion v7 (dsPIC33FJ256GP710A umjesto našeg PIC-a). Testni programi su u `firmware/tests/`, mjerenja u `docs/architecture/hwsw-interface.md`, a rezultati testova na [Wikiju](https://github.com/lukavidic/Vihor/wiki).
- **Top:** kit HU-064A je isporučen i izmjeren. Biblioteka `coilgun` je ispitana bez kita (LED-ovi i otpornici umjesto topa), a pravo punjenje i pucanje ostaje u #59.
- **Aplikacija:** gotova i ispitana na Windowsu i Linuxu, i sa pravim ESP-01. Lažno vozilo `app/tools/lazno_vozilo.py` glumi sva stanja vozila, pa se aplikacija može isprobati bez ploče.
- **Demo:** mini misija (`firmware/tests/demo_misija.c`, #95) spaja sve komponente na EasyPIC-u. START i STOP stižu iz aplikacije preko ESP-01, a logovi i stanje vozila se vide u aplikaciji. Top u demu nije spojen (FIRE je samo stanje i poruka).

## Licenca

Vidi [LICENSE](LICENSE).
