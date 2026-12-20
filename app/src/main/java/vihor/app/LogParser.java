package vihor.app;

import java.time.LocalTime;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Čita redove koje šalje vozilo, prema docs/architecture/app-interface.md (4.1 i 6).
 *
 * <p>Format reda: {@code [vrijeme s] NIVO MODUL: tijelo}. Zaglavlje mora odgovarati tačno,
 * a tijelo se ne mora razumjeti. Neispravan red nikad ne baca izuzetak, nego se vraća sa
 * nivoom {@link Level#INVALID}.
 */
public final class LogParser {

    /** Najveća dužina reda u bajtovima, uključujući '\n'. */
    public static final int MAX_LINE_BYTES = 100;

    /** Najveća dužina samog teksta reda, bez '\n'. */
    public static final int MAX_TEXT_LENGTH = MAX_LINE_BYTES - 1;

    private static final Pattern LINE =
            Pattern.compile("^\\[(\\d+\\.\\d)s\\] (INFO|WARN|ERROR) ([A-Z]{3}): (.*)$");

    private LogParser() {
    }

    /**
     * Pretvara jedan primljeni red u {@link LogLine}.
     *
     * @param text     red bez '\n' (završni '\r' se uklanja)
     * @param received vrijeme prijema
     * @return red za tabelu, ili null za prazan red (prazni redovi se ignorišu)
     */
    public static LogLine parse(String text, LocalTime received) {
        if (text == null) {
            return null;
        }
        if (text.endsWith("\r")) {
            text = text.substring(0, text.length() - 1);
        }
        if (text.isEmpty()) {
            return null;
        }
        if (text.length() > MAX_TEXT_LENGTH) {
            return invalid(text.substring(0, MAX_TEXT_LENGTH), received);
        }
        Matcher m = LINE.matcher(text);
        if (!m.matches()) {
            return invalid(text, received);
        }
        double time = Double.parseDouble(m.group(1));
        Level level = Level.valueOf(m.group(2));
        return new LogLine(time, received, level, m.group(3), m.group(4), text);
    }

    private static LogLine invalid(String text, LocalTime received) {
        return new LogLine(null, received, Level.INVALID, "", text, text);
    }

    /**
     * Izvlači parove {@code KLJUČ=vrijednost} iz tijela poruke. Riječi bez '=' se preskaču.
     * Primjer: "STAT MODE=RUN BAT=72" daje {MODE=RUN, BAT=72}.
     */
    public static Map<String, String> keyValues(String body) {
        Map<String, String> result = new LinkedHashMap<>();
        if (body == null || body.isBlank()) {
            return result;
        }
        for (String word : body.trim().split(" +")) {
            int eq = word.indexOf('=');
            if (eq > 0) {
                result.put(word.substring(0, eq), word.substring(eq + 1));
            }
        }
        return result;
    }

    /** Prva riječ tijela, obično naziv događaja (STAT, HELLO, FIRE...), ili "" ako je nema. */
    public static String event(String body) {
        if (body == null || body.isBlank()) {
            return "";
        }
        String first = body.trim().split(" +", 2)[0];
        return first.contains("=") ? "" : first;
    }
}
