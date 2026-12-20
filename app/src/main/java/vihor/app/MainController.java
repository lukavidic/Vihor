package vihor.app;

import java.net.InetSocketAddress;
import java.time.LocalTime;

import javafx.application.Platform;
import javafx.collections.FXCollections;
import javafx.collections.ObservableList;
import javafx.fxml.FXML;
import javafx.scene.Node;
import javafx.scene.control.Button;
import javafx.scene.control.Label;
import javafx.scene.control.ProgressBar;
import javafx.scene.layout.BorderPane;
import javafx.scene.layout.GridPane;
import javafx.scene.layout.HBox;
import javafx.scene.shape.Circle;

/**
 * Kontroler glavnog prozora (main.fxml). Prima događaje od {@link VehicleServer}-a,
 * predaje ih {@link AppState}-u i poslije svakog događaja osvježi ekran.
 */
public class MainController {

    @FXML private BorderPane root;
    @FXML private HBox statusBar;
    @FXML private Circle lamp;
    @FXML private Label stateLabel;
    @FXML private Label detailsLabel;
    @FXML private Label invalidLabel;
    @FXML private Button startButton;
    @FXML private Button stopButton;
    @FXML private Label hintLabel;
    @FXML private GridPane statePanel;
    @FXML private Label modeLabel;
    @FXML private Label panelCaption;
    @FXML private Label navLabel;
    @FXML private Label turLabel;
    @FXML private ProgressBar batteryBar;
    @FXML private Label batteryLabel;
    @FXML private Label vcapLabel;

    private final AppState state = new AppState();

    /** Svi redovi loga (od vozila i od aplikacije), redom kako su stigli. */
    private final ObservableList<LogLine> lines = FXCollections.observableArrayList();

    private VehicleServer server;

    @FXML
    private void initialize() {
        refresh();
    }

    /** Pokreće server. Poziva ga {@link App} kad je prozor učitan. */
    public void startServer(InetSocketAddress address) {
        server = new VehicleServer(address, new ServerEvents(), Platform::runLater);
        server.start();
    }

    /** Gasi server pri zatvaranju prozora. */
    public void shutdown() {
        if (server != null) {
            server.stop();
        }
    }

    // ---------------------------------------------------------------- dugmad

    @FXML
    private void onStart() {
        if (state.canStart() && server != null && server.sendCommand("START")) {
            state.startSent();
        }
        refresh();
    }

    @FXML
    private void onStop() {
        // STOP ide odmah, bez potvrde (app-gui.md).
        if (state.canStop() && server != null) {
            server.sendCommand("STOP");
        }
    }

    // ---------------------------------------------------------------- događaji servera

    /** Događaji servera. Stižu u JavaFX niti (Platform.runLater), pa smiju mijenjati ekran. */
    private final class ServerEvents implements VehicleServer.Listener {

        @Override
        public void onListening(int port) {
            state.listening(port);
            refresh();
        }

        @Override
        public void onServerError(String message) {
            lines.add(state.serverError(message, LocalTime.now()));
            refresh();
        }

        @Override
        public void onLine(LogLine line) {
            state.line(line);
            lines.add(line);
            refresh();
        }

        @Override
        public void onVehicleConnected(String ip, String firmware, String connectionNumber) {
            state.vehicleConnected(ip, firmware, connectionNumber);
            refresh();
        }

        @Override
        public void onHelloTimeout(String ip) {
            lines.add(state.helloTimeout(ip, LocalTime.now()));
            refresh();
        }

        @Override
        public void onConnectionLost(String reason) {
            lines.add(state.connectionLost(reason, LocalTime.now()));
            refresh();
        }
    }

    // ---------------------------------------------------------------- prikaz

    /** Prepisuje stanje iz {@link AppState}-a na ekran. */
    private void refresh() {
        ConnectionState s = state.state();

        stateLabel.setText(s.title());
        detailsLabel.setText(state.details());
        invalidLabel.setText(state.invalidText());
        setVariant(statusBar, "conn-", switch (s) {
            case NOT_CONNECTED -> "none";
            case WAITING_START, RUNNING -> "ok";
            case LOST -> "lost";
        });
        setVariant(detailsLabel, "error-", state.hasServerError() && s == ConnectionState.NOT_CONNECTED ? "yes" : "no");

        startButton.setDisable(!state.canStart());
        stopButton.setDisable(!state.canStop());
        hintLabel.setText(state.hint());

        VehicleStatus st = state.status();
        modeLabel.setText(st == null ? LogLine.NONE : AppState.orNone(st.mode()));
        navLabel.setText(st == null ? LogLine.NONE : AppState.orNone(st.nav()));
        turLabel.setText(st == null ? LogLine.NONE : AppState.orNone(st.tur()));
        batteryLabel.setText(AppState.batteryText(st));
        vcapLabel.setText(AppState.vcapText(st));
        Integer percent = st == null ? null : st.battery();
        batteryBar.setProgress(percent == null ? 0 : Math.max(0, Math.min(100, percent)) / 100.0);
        setVariant(batteryBar, "battery-", AppState.batteryLevel(percent));
        setVariant(modeLabel, "mode-", st == null || st.mode() == null ? "none" : st.mode().toLowerCase());

        boolean dimmed = s == ConnectionState.LOST;
        setVariant(statePanel, "panel-", dimmed ? "dimmed" : "live");
        panelCaption.setVisible(dimmed);
    }

    /** Postavlja jednu CSS klasu iz grupe (npr. "mode-run"), a ostale iz iste grupe uklanja. */
    private static void setVariant(Node node, String prefix, String value) {
        node.getStyleClass().removeIf(c -> c.startsWith(prefix));
        node.getStyleClass().add(prefix + value);
    }
}
