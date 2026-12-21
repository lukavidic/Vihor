package vihor.app;

import java.time.LocalTime;
import java.util.Locale;
import java.util.Map;

/**
 * Stanje aplikacije i pravila iz docs/architecture/app-gui.md: u kojem je stanju konekcija,
 * šta piše u traci statusa i koja su dugmad omogućena.
 *
 * <p>Nema JavaFX koda, pa se pravila mogu provjeriti bez prozora. Ekran ({@link MainController})
 * poslije svakog događaja samo pročita stanje odavde.
 */
public final class AppState {

    /** Nivo baterije ispod kojeg je upozorenje (FR-13). */
    public static final int BATTERY_LOW = 30;

    /** Nivo baterije na kojem je stanje kritično (FR-13). */
    public static final int BATTERY_CRITICAL = 5;

    private int port;
    private String serverError;
    private boolean connected;
    private boolean everConnected;
    private String vehicleIp;
    private String firmware;
    private String connectionNumber;
    private VehicleStatus status;
    private StartPhase startPhase = StartPhase.NONE;
    private int invalidCount;

    /**
     * Šta se čeka poslije klika na START. Dok je START "u toku", dugme je onemogućeno,
     * da se komanda ne pošalje dva puta.
     */
    private enum StartPhase {
        /** START nije poslan, ili je odgovor obrađen. */
        NONE,
        /** START je poslan, čeka se odgovor CMD=START. */
        WAIT_REPLY,
        /** Stigao je RES=OK, čeka se prvi STAT da se vidi da li je Mod RUN. */
        WAIT_STAT
    }

    // ---------------------------------------------------------------- događaji

    public void listening(int port) {
        this.port = port;
        this.serverError = null;
    }

    /** Port nije moguće otvoriti. Vraća red za log. */
    public LogLine serverError(String message, LocalTime now) {
        this.serverError = message;
        return LogLine.app(Level.ERROR, message, now);
    }

    public void vehicleConnected(String ip, String firmware, String connectionNumber) {
        this.connected = true;
        this.everConnected = true;
        this.vehicleIp = ip;
        this.firmware = firmware;
        this.connectionNumber = connectionNumber;
        this.status = null;
        this.startPhase = StartPhase.NONE;
    }

    /**
     * Primljen red od vozila: broji neispravne, čita STAT i odgovor na START.
     *
     * <p>Poslije klika na START dugme ostaje onemogućeno:
     * <ul>
     *   <li>do odgovora {@code CMD=START}: ako je {@code RES=REJECTED} ili {@code RES=IGNORED}, START je odmah ponovo omogućen;</li>
     *   <li>poslije {@code RES=OK} do prvog STAT-a: ako je Mod RUN, aplikacija prelazi u "vozi", a ako nije
     *       (vozilo je odmah stalo), START je ponovo omogućen.</li>
     * </ul>
     */
    public void line(LogLine line) {
        if (!line.isValid()) {
            invalidCount++;
            return;
        }
        if (VehicleStatus.isStat(line)) {
            status = VehicleStatus.fromStat(line.body());
            if (startPhase == StartPhase.WAIT_STAT || status.isRunning()) {
                startPhase = StartPhase.NONE;
            }
            return;
        }
        Map<String, String> kv = LogParser.keyValues(line.body());
        if ("SYS".equals(line.module()) && "START".equals(kv.get("CMD")) && startPhase == StartPhase.WAIT_REPLY) {
            startPhase = "OK".equals(kv.get("RES")) ? StartPhase.WAIT_STAT : StartPhase.NONE;
        }
    }

    /** Uspostavljena konekcija je prekinuta. Vraća red za log. */
    public LogLine connectionLost(String reason, LocalTime now) {
        connected = false;
        startPhase = StartPhase.NONE;
        return LogLine.app(Level.WARN, "Konekcija prekinuta: " + reason, now);
    }

    /** Neko se spojio, ali nije poslao HELLO. Vraća red za log. */
    public LogLine helloTimeout(String ip, LocalTime now) {
        return LogLine.app(Level.WARN, "Konekcija od " + ip + " zatvorena: HELLO nije stigao za 5 s", now);
    }

    /** START je poslan: dugme je onemogućeno dok vozilo ne odgovori (vidi {@link #line}). */
    public void startSent() {
        startPhase = StartPhase.WAIT_REPLY;
    }

    /** Dugme Obriši: brojač neispravnih redova kreće od nule. */
    public void clearLog() {
        invalidCount = 0;
    }

    // ---------------------------------------------------------------- šta prikazati

    public ConnectionState state() {
        if (!connected) {
            return everConnected ? ConnectionState.LOST : ConnectionState.NOT_CONNECTED;
        }
        return status != null && status.isRunning() ? ConnectionState.RUNNING : ConnectionState.WAITING_START;
    }

    public boolean canStart() {
        return state() == ConnectionState.WAITING_START && startPhase == StartPhase.NONE;
    }

    public boolean canStop() {
        return connected;
    }

    /** Tekst desno od naziva stanja u traci statusa. */
    public String details() {
        return switch (state()) {
            case NOT_CONNECTED -> serverError != null ? serverError
                    : port == 0 ? "Pokretanje servera..." : "Čeka se vozilo na portu " + port;
            case WAITING_START, RUNNING -> "Vozilo " + vehicleIp + "  ·  FW " + orNone(firmware) + "  ·  CONN=" + orNone(connectionNumber);
            case LOST -> "Posljednje vozilo " + vehicleIp + "  ·  čeka ponovnu konekciju";
        };
    }

    /** Napomena ispod dugmadi. */
    public String hint() {
        return switch (state()) {
            case NOT_CONNECTED -> "START i STOP su onemogućeni dok se vozilo ne spoji.";
            case WAITING_START, RUNNING -> "STOP radi i na SPACE.";
            case LOST -> "Dugmad su onemogućena. Vozilo je samo stalo (FAILSAFE).";
        };
    }

    public String invalidText() {
        return "Neispravnih redova: " + invalidCount;
    }

    public boolean hasServerError() {
        return serverError != null;
    }

    /** Posljednje stanje vozila iz STAT, ili null. U stanju LOST je to zadnje poznato stanje. */
    public VehicleStatus status() {
        return state() == ConnectionState.NOT_CONNECTED ? null : status;
    }

    public int invalidCount() {
        return invalidCount;
    }

    /** Port na kojem server čeka vozilo (0 dok se server ne pokrene). */
    public int port() {
        return port == 0 ? VehicleServer.DEFAULT_PORT : port;
    }

    // ---------------------------------------------------------------- formatiranje za panel

    /** "29 %  ·  5.06 V", ili "-". */
    public static String batteryText(VehicleStatus s) {
        if (s == null || s.battery() == null) {
            return LogLine.NONE;
        }
        String volts = s.vbat() == null ? "" : String.format(Locale.ROOT, "  ·  %.2f V", s.vbat());
        return s.battery() + " %" + volts;
    }

    /** "4.8 V", ili "-". */
    public static String vcapText(VehicleStatus s) {
        return s == null || s.vcap() == null ? LogLine.NONE : String.format(Locale.ROOT, "%.1f V", s.vcap());
    }

    /** Klasa za boju baterije: ok (od 30 %), low (ispod 30 %) ili critical (5 % i manje). */
    public static String batteryLevel(Integer percent) {
        if (percent == null) {
            return "none";
        }
        if (percent <= BATTERY_CRITICAL) {
            return "critical";
        }
        return percent < BATTERY_LOW ? "low" : "ok";
    }

    public static String orNone(String s) {
        return s == null || s.isEmpty() ? LogLine.NONE : s;
    }
}
