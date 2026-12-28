# Aplikacija: dizajn GUI-ja

**Projekat:** Autonomna mobilna platforma sa integrisanim elektromagnetskim topom
**Verzija:** 0.2
**Svrha:** Izgled prozora PC aplikacije i ponašanje u svakom stanju konekcije. Komande i format poruka su u [app-interface.md](app-interface.md).

---

## 1. Prozor

- **Traka statusa:** lampica i stanje konekcije, IP vozila, verzija firmvera i `CONN` iz `HELLO`, broj neispravnih redova.
- **START i STOP:** STOP šalje komandu **odmah, bez potvrde**, i radi i na taster SPACE.
- **Panel stanja:** Mod, stanja mašina (NAV, TUR), baterija i napon topa, iz poruke `STAT` (svake 1 s). Baterija je zelena od 30 %, žuta ispod 30 %, crvena na 5 % i niže.
- **Filter:** INFO, WARN, ERROR i STAT (STAT je po defaultu sakriven), auto-skrol, Obriši i Sačuvaj log.
- **Tabela logova:** vrijeme vozila, vrijeme prijema, nivo, modul, poruka. WARN redovi su žuti, ERROR crveni, a neispravni redovi imaju nivo `?`.

Izvorni fajl skica: [app-gui.drawio](../resources/app-gui.drawio).

## 2. Stanja i ponašanje

### Konekcija nije uspostavljena

![Konekcija nije uspostavljena](../resources/app-gui-1-nije-uspostavljena.png)

- Stanje po pokretanju aplikacije. Aplikacija čeka vozilo na portu 8084.
- **START i STOP su onemogućeni.** Panel stanja je prazan.
- Kad se vozilo spoji i pošalje `HELLO`, prelazi se u "Konekcija uspostavljena".

### Konekcija uspostavljena – čeka START

![Konekcija uspostavljena – čeka START](../resources/app-gui-2-ceka-start.png)

- Vozilo je spojeno i miruje (Mod `IDLE` ili `FAILSAFE`).
- **START i STOP su omogućeni.** Poslije klika na START dugme je onemogućeno do prvog `STAT`-a poslije odgovora `RES=OK` (tada je Mod već `RUN`, [app-interface.md](app-interface.md), 3), da se START ne pošalje dva puta. Na `RES=REJECTED` ili `RES=IGNORED` START je odmah ponovo omogućen.
- Ako vozilo odbije START (npr. zbog baterije), odgovor se vidi u logu.

### Konekcija uspostavljena – vozi

![Konekcija uspostavljena – vozi](../resources/app-gui-3-vozi.png)

- Vozilo radi (Mod `RUN`).
- **STOP je omogućen, START nije.**
- Kad Mod pređe u `IDLE` ili `FAILSAFE`, vraća se u "čeka START".

### Konekcija prekinuta

![Konekcija prekinuta](../resources/app-gui-4-prekinuta.png)

- Nastaje kad 3 s ne stigne nijedna poruka ili se socket zatvori.
- **START i STOP su onemogućeni.** Vozilo samo staje (FAILSAFE, NFR-04).
- Panel pokazuje zadnje poznato stanje, posivljeno. Log ostaje, a aplikacija dodaje red `APP` o prekidu.
- Kad vozilo ponovo pošalje `HELLO`, prelazi se u "čeka START". Vozilo ne nastavlja samo, START treba ponovo pritisnuti.

### Pregled

| Stanje | START | STOP |
|---|---|---|
| Konekcija nije uspostavljena | — | — |
| Konekcija uspostavljena – čeka START | da | da |
| Konekcija uspostavljena – vozi | — | da |
| Konekcija prekinuta | — | — |

Filter, Obriši i Sačuvaj log rade u svim stanjima.
