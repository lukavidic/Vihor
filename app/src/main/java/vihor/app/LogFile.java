package vihor.app;

import java.io.BufferedWriter;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.LocalDateTime;
import java.time.format.DateTimeFormatter;
import java.util.List;

/**
 * Čuvanje loga u tekstualni fajl (dugme "Sačuvaj log").
 *
 * <p>Čuvaju se svi redovi, bez obzira na filter. Svaki red ima vrijeme prijema na računaru i
 * tekst tačno onako kako je stigao od vozila, npr.
 * {@code 14:02:11.482  [25.3s] INFO SYS: CMD=START RES=OK}.
 */
public final class LogFile {

    private static final DateTimeFormatter RECEIVED = DateTimeFormatter.ofPattern("HH:mm:ss.SSS");
    private static final DateTimeFormatter HEADER = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm:ss");
    private static final DateTimeFormatter FILE_NAME = DateTimeFormatter.ofPattern("yyyyMMdd-HHmmss");

    private LogFile() {
    }

    /** Predloženo ime fajla, npr. "vihor-log-20261220-1840.txt". */
    public static String suggestedName(LocalDateTime now) {
        return "vihor-log-" + now.format(FILE_NAME) + ".txt";
    }

    /** Upisuje redove u fajl (UTF-8). Postojeći fajl se zamjenjuje. */
    public static void write(Path file, List<LogLine> lines, LocalDateTime now) throws IOException {
        try (BufferedWriter w = Files.newBufferedWriter(file, StandardCharsets.UTF_8)) {
            w.write("# Vihor log, sačuvan " + now.format(HEADER) + ", redova: " + lines.size());
            w.newLine();
            w.write("# vrijeme prijema  red od vozila (redovi aplikacije imaju modul APP)");
            w.newLine();
            for (LogLine line : lines) {
                w.write(line.received().format(RECEIVED) + "  " + line.raw());
                w.newLine();
            }
        }
    }
}
