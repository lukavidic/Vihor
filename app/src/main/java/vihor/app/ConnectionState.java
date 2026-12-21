package vihor.app;

/**
 * Stanja aplikacije iz docs/architecture/app-gui.md (2).
 */
public enum ConnectionState {

    /** Od pokretanja dok ne stigne prvi HELLO. */
    NOT_CONNECTED("Konekcija nije uspostavljena", "Konekcija nije uspostavljena"),

    /** Vozilo je spojeno, a Mod je IDLE ili FAILSAFE. */
    WAITING_START("Konekcija uspostavljena", "Konekcija uspostavljena – čeka START"),

    /** Vozilo je spojeno i Mod je RUN. */
    RUNNING("Konekcija uspostavljena", "Konekcija uspostavljena – vozi"),

    /** Konekcija je pukla, a novi HELLO još nije stigao. */
    LOST("Konekcija prekinuta", "Konekcija prekinuta");

    private final String title;
    private final String fullName;

    ConnectionState(String title, String fullName) {
        this.title = title;
        this.fullName = fullName;
    }

    /** Tekst u traci statusa. */
    public String title() {
        return title;
    }

    /** Puni naziv stanja, kao u dokumentaciji. */
    public String fullName() {
        return fullName;
    }

    public boolean isConnected() {
        return this == WAITING_START || this == RUNNING;
    }
}
