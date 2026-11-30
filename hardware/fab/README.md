# Fajlovi za proizvodnju ploče

**Verzija:** 0.1 (nacrt)
**Verzija ploče:** v1.0
**Proizvođač ploče:** JLCPCB (jlcpcb.com)
**Dijelovi:** Mouser, vidi [`../bom/README.md`](../bom/README.md)

## Fajlovi

| Fajl | Sadržaj |
|---|---|
| `vihor-gerber-v1.0.zip` | Gerber i drill fajlovi, uploaduje se na JLCPCB |
| `gerber/` | isti fajlovi nespakovani (za pregled) |

Sadržaj (provjereno 30.11.2026): bakar, maska i natpisi za obje strane (`.gtl`, `.gbl`, `.gts`, `.gbs`, `.gto`, `.gbo`), obris (`.gm1`, 51.60 × 51.60 mm), rupe u jednom fajlu (`Vihor.drl`: 48 × 0.4 mm, 2 × 0.8 mm, 32 × 1.0 mm, 4 × 1.1 mm) i `Vihor-job.gbrjob`.

Fajlovi su izvezeni iz `hardware/Vihor/Vihor.kicad_pcb` (KiCad 10): Gerber sa Protel nastavcima, bez X2 formata, 4.6 mm; drill Excellon, mm, apsolutno ishodište, PTH i NPTH u jednom fajlu.

## Postavke narudžbe (JLCPCB)

| Postavka | Vrijednost |
|---|---|
| Base Material | FR-4 |
| Layers | 2 |
| Dimensions | 51.6 × 51.6 mm (popuni se samo iz Gerbera) |
| PCB Qty | 5 (najmanja količina) |
| Product Type | Industrial/Consumer electronics |
| Different Design | 1 |
| Delivery Format | Single PCB |
| PCB Thickness | 1.6 mm |
| PCB Color | Green |
| Silkscreen | White |
| Surface Finish | ENIG |
| Outer Copper Weight | 1 oz |
| Via Covering | Tented |
| Gold Fingers | No |
| Mark on PCB | Remove Mark (bez broja narudžbe na ploči, bez doplate) |
| Material Type | FR4 TG135 |
| Gold Thickness (ENIG) | 1 U" |
| Min via hole size | 0.3 mm (0.4/0.45) |
| Board Outline Tolerance | ±0.2 mm |
| Electrical Test | Flying Probe Fully Test |
| PCB Build Time | 3 days |

Napomene:
- **Prsti J5:** cijela ploča je ENIG, pa su i prsti pozlaćeni. Opcija "Gold Fingers" (tvrdo zlato i zakošena ivica 45°) nije potrebna jer se ploča u utor stavlja rijetko, pa je izabrano **No**.
- **Broj narudžbe:** izabrano je "Remove Mark", pa JLCPCB ne štampa svoj broj na ploči.
- **Maska:** globalno proširenje maske i minimalna širina mosta maske su postavljeni na 0 u KiCadu (Board Setup → Solder Mask/Paste), jer JLCPCB primjenjuje svoja pravila.

## Dijelovi koji se ne ugrađuju

- DNP: R12, R14, R16, R17 (razlozi u `docs/architecture/hardware.md`, odjeljak 9.3).
- Dijelovi za top F1, R5, R7 i D1 se ne ugrađuju i ne naručuju dok ne stignu podaci o topu. Ploča radi bez njih (JP1 skinut).

## Cijena i rok

| Stavka | Vrijednost |
|---|---|
| Ploče (5 kom.) | 20.90 USD (osnovna cijena 4.00 + ENIG 16.90) |
| Dostava do BiH | 11.83 USD (E-POST, 0.17 kg) |
| **Ukupno** | **32.73 USD** |
| Rok izrade | 3 dana |
| Rok dostave | 15–20 radnih dana (E-POST) |

Cijene i rokovi su očitani sa jlcpcb.com 30.11.2026 i mijenjaju se. Brža dostava (npr. UPS) je skuplja.

## Kako naručiti

1. jlcpcb.com → **Order now** → **Add gerber file** → `vihor-gerber-v1.0.zip`.
2. Provjeriti da je sajt prepoznao "2 layer board of 51.6×51.6mm" i u pregledniku (Gerber Viewer): prsti J5 na donjoj ivici, rupe, natpisi.
3. Postaviti opcije prema tabeli iznad.
4. Dodati u korpu i naručiti.
