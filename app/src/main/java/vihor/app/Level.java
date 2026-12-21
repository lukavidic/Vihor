package vihor.app;

/**
 * Nivo log poruke. INVALID je za red koji ne odgovara formatu i prikazuje se kao "?".
 */
public enum Level {
    INFO("INFO"),
    WARN("WARN"),
    ERROR("ERROR"),
    INVALID("?");

    private final String label;

    Level(String label) {
        this.label = label;
    }

    /** Tekst koji se prikazuje u koloni Nivo. */
    public String label() {
        return label;
    }
}
