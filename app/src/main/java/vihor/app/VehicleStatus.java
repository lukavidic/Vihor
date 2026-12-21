package vihor.app;

import java.util.Map;

/**
 * Stanje vozila iz poruke STAT (app-interface.md, 4.2). Puni panel stanja.
 *
 * <p>Ključ koji nedostaje ili ima neispravnu vrijednost je null, a panel tada prikazuje "-".
 *
 * @param mode    MODE: IDLE, RUN ili FAILSAFE
 * @param nav     NAV: stanje mašine stanja vozila
 * @param tur     TUR: stanje mašine stanja mete
 * @param battery BAT: nivo baterije u %
 * @param vbat    VBAT: napon baterije u V
 * @param vcap    VCAP: napon kondenzatora topa u V
 */
public record VehicleStatus(String mode, String nav, String tur, Integer battery, Double vbat, Double vcap) {

    /** Da li je red poruka stanja: {@code INFO SYS: STAT ...}. */
    public static boolean isStat(LogLine line) {
        return line.isValid() && "SYS".equals(line.module()) && "STAT".equals(LogParser.event(line.body()));
    }

    /** Čita stanje iz tijela STAT poruke. */
    public static VehicleStatus fromStat(String body) {
        Map<String, String> kv = LogParser.keyValues(body);
        return new VehicleStatus(
                kv.get("MODE"),
                kv.get("NAV"),
                kv.get("TUR"),
                toInt(kv.get("BAT")),
                toDouble(kv.get("VBAT")),
                toDouble(kv.get("VCAP")));
    }

    public boolean isRunning() {
        return "RUN".equals(mode);
    }

    private static Integer toInt(String s) {
        try {
            return s == null ? null : Integer.valueOf(s);
        } catch (NumberFormatException e) {
            return null;
        }
    }

    private static Double toDouble(String s) {
        try {
            return s == null ? null : Double.valueOf(s);
        } catch (NumberFormatException e) {
            return null;
        }
    }
}
