package vihor.app;

import java.time.LocalTime;

/**
 * Jedan red u tabeli logova.
 *
 * @param vehicleTime vrijeme sa vozila u sekundama od uključenja, ili null (neispravan red ili red aplikacije)
 * @param received    vrijeme prijema na računaru
 * @param level       nivo poruke
 * @param module      modul (SYS, NAV...), "APP" za redove aplikacije, ili "" za neispravan red
 * @param body        tijelo poruke; za neispravan red cijeli primljeni tekst
 * @param raw         red tačno onako kako je primljen (za čuvanje loga u fajl)
 */
public record LogLine(Double vehicleTime, LocalTime received, Level level, String module, String body, String raw) {

    /** Modul za redove koje dodaje sama aplikacija (npr. prekid konekcije). */
    public static final String APP_MODULE = "APP";

    /** Red koji dodaje aplikacija, npr. "Konekcija prekinuta: 3 s bez poruka od vozila". */
    public static LogLine app(Level level, String text, LocalTime received) {
        return new LogLine(null, received, level, APP_MODULE, text, level.label() + " " + APP_MODULE + ": " + text);
    }

    public boolean isValid() {
        return level != Level.INVALID;
    }

    public boolean isFromApp() {
        return APP_MODULE.equals(module);
    }

    /** Oznaka za podatak koji ne postoji (vrijeme vozila, prazno polje u panelu stanja). */
    public static final String NONE = "-";

    /** Vrijeme vozila za kolonu Vozilo, npr. "25.3s", ili "-" ako ga nema. */
    public String vehicleTimeText() {
        return vehicleTime == null ? NONE : String.format(java.util.Locale.ROOT, "%.1fs", vehicleTime);
    }
}
