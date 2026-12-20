package vihor.app;

import java.io.File;
import java.io.IOException;
import java.net.InetSocketAddress;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.format.DateTimeFormatter;
import java.util.List;
import java.util.function.Function;

import javafx.application.Platform;
import javafx.beans.property.ReadOnlyStringWrapper;
import javafx.collections.FXCollections;
import javafx.collections.ListChangeListener;
import javafx.collections.ObservableList;
import javafx.collections.transformation.FilteredList;
import javafx.fxml.FXML;
import javafx.scene.Node;
import javafx.scene.Scene;
import javafx.scene.control.Alert;
import javafx.scene.control.Button;
import javafx.scene.control.CheckBox;
import javafx.scene.control.Label;
import javafx.scene.control.ProgressBar;
import javafx.scene.control.ScrollBar;
import javafx.scene.control.TableColumn;
import javafx.scene.control.TableRow;
import javafx.scene.control.TableView;
import javafx.scene.input.KeyCode;
import javafx.scene.input.KeyEvent;
import javafx.scene.input.MouseEvent;
import javafx.scene.input.ScrollEvent;
import javafx.scene.layout.BorderPane;
import javafx.scene.layout.GridPane;
import javafx.scene.layout.HBox;
import javafx.scene.shape.Circle;
import javafx.stage.FileChooser;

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
    @FXML private CheckBox showInfo;
    @FXML private CheckBox showWarn;
    @FXML private CheckBox showError;
    @FXML private CheckBox showStat;
    @FXML private CheckBox autoScroll;
    @FXML private TableView<LogLine> logTable;
    @FXML private TableColumn<LogLine, String> colVehicleTime;
    @FXML private TableColumn<LogLine, String> colReceived;
    @FXML private TableColumn<LogLine, String> colLevel;
    @FXML private TableColumn<LogLine, String> colModule;
    @FXML private TableColumn<LogLine, String> colBody;
    @FXML private Label tablePlaceholder;

    private static final DateTimeFormatter RECEIVED_FORMAT = DateTimeFormatter.ofPattern("HH:mm:ss");

    private final AppState state = new AppState();

    /** Svi redovi loga (od vozila i od aplikacije), redom kako su stigli. */
    private final ObservableList<LogLine> lines = FXCollections.observableArrayList();

    /** Redovi koji prolaze filter; njih prikazuje tabela. */
    private final FilteredList<LogLine> visibleLines = new FilteredList<>(lines);

    private VehicleServer server;

    @FXML
    private void initialize() {
        setupTable();
        onFilterChanged();
        refresh();
    }

    // ---------------------------------------------------------------- tabela i filter

    private void setupTable() {
        column(colVehicleTime, LogLine::vehicleTimeText);
        column(colReceived, l -> l.received().format(RECEIVED_FORMAT));
        column(colLevel, l -> l.level().label());
        column(colModule, LogLine::module);
        column(colBody, LogLine::body);
        logTable.setItems(visibleLines);
        logTable.setColumnResizePolicy(TableView.CONSTRAINED_RESIZE_POLICY_FLEX_LAST_COLUMN);

        // Boja reda po nivou: WARN žuto, ERROR crveno, APP sivo, neispravan red posebno.
        logTable.setRowFactory(table -> new TableRow<>() {
            @Override
            protected void updateItem(LogLine line, boolean empty) {
                super.updateItem(line, empty);
                setVariant(this, "row-", empty || line == null ? "empty" : rowKind(line));
            }
        });

        // Auto-skrol: nova vidljiva poruka pomjera tabelu na dno.
        visibleLines.addListener((ListChangeListener<LogLine>) change -> {
            if (autoScroll.isSelected() && !visibleLines.isEmpty()) {
                logTable.scrollTo(visibleLines.size() - 1);
            }
        });

        // Kad korisnik skroluje gore (točkić ili traka za skrolovanje), auto-skrol se isključuje.
        logTable.addEventFilter(ScrollEvent.SCROLL, e -> {
            if (e.getDeltaY() > 0) {
                autoScroll.setSelected(false);
            }
        });
        logTable.addEventFilter(MouseEvent.MOUSE_PRESSED, e -> {
            if (isOnVerticalScrollBar(e)) {
                autoScroll.setSelected(false);
            }
        });
    }

    @FXML
    private void onFilterChanged() {
        boolean info = showInfo.isSelected();
        boolean warn = showWarn.isSelected();
        boolean error = showError.isSelected();
        boolean stat = showStat.isSelected();
        visibleLines.setPredicate(line -> isVisible(line, info, warn, error, stat));
        refreshPlaceholder();
    }

    @FXML
    private void onAutoScrollChanged() {
        if (autoScroll.isSelected() && !visibleLines.isEmpty()) {
            logTable.scrollTo(visibleLines.size() - 1);
        }
    }

    /**
     * Pravilo filtera: STAT redovi zavise samo od checkboxa STAT, ostali od svog nivoa.
     * Neispravni redovi se uvijek prikazuju.
     */
    static boolean isVisible(LogLine line, boolean info, boolean warn, boolean error, boolean stat) {
        if (VehicleStatus.isStat(line)) {
            return stat;
        }
        return switch (line.level()) {
            case INFO -> info;
            case WARN -> warn;
            case ERROR -> error;
            case INVALID -> true;
        };
    }

    private static String rowKind(LogLine line) {
        if (line.isFromApp()) {
            return "app";
        }
        return switch (line.level()) {
            case INFO -> "info";
            case WARN -> "warn";
            case ERROR -> "error";
            case INVALID -> "invalid";
        };
    }

    private void refreshPlaceholder() {
        if (lines.isEmpty()) {
            tablePlaceholder.setText(state.state() == ConnectionState.NOT_CONNECTED
                    ? "Nema poruka. Čeka se da se vozilo spoji na port " + state.port() + "."
                    : "Nema poruka.");
        } else {
            tablePlaceholder.setText("Nema poruka za izabrani filter.");
        }
    }

    private static void column(TableColumn<LogLine, String> column, Function<LogLine, String> value) {
        column.setCellValueFactory(cell -> new ReadOnlyStringWrapper(value.apply(cell.getValue())));
    }

    private static boolean isOnVerticalScrollBar(MouseEvent e) {
        for (Node n = e.getPickResult().getIntersectedNode(); n != null; n = n.getParent()) {
            if (n instanceof ScrollBar bar && bar.getOrientation() == javafx.geometry.Orientation.VERTICAL) {
                return true;
            }
        }
        return false;
    }

    /** Pokreće server. Poziva ga {@link App} kad je prozor učitan. */
    public void startServer(InetSocketAddress address) {
        server = new VehicleServer(address, new ServerEvents(), Platform::runLater);
        server.start();
    }

    /**
     * SPACE šalje STOP (app-gui.md). Hvata se na nivou cijele scene, prije kontrola, pa SPACE
     * nikad ne aktivira dugme koje je slučajno u fokusu (npr. START).
     */
    public void installShortcuts(Scene scene) {
        scene.addEventFilter(KeyEvent.KEY_PRESSED, e -> {
            if (e.getCode() == KeyCode.SPACE) {
                e.consume();
                onStop();
            }
        });
        scene.addEventFilter(KeyEvent.KEY_RELEASED, e -> {
            if (e.getCode() == KeyCode.SPACE) {
                e.consume();
            }
        });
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

    /** Briše tabelu i brojač neispravnih redova. Konekcija i panel stanja ostaju. */
    @FXML
    private void onClear() {
        lines.clear();
        state.clearLog();
        refresh();
    }

    /** Čuva sve primljene redove u tekstualni fajl, bez obzira na filter. */
    @FXML
    private void onSave() {
        LocalDateTime now = LocalDateTime.now();
        FileChooser chooser = new FileChooser();
        chooser.setTitle("Sačuvaj log");
        chooser.setInitialFileName(LogFile.suggestedName(now));
        chooser.getExtensionFilters().add(new FileChooser.ExtensionFilter("Tekstualni fajl (*.txt)", "*.txt"));
        File file = chooser.showSaveDialog(root.getScene().getWindow());
        if (file == null) {
            return;
        }
        try {
            LogFile.write(file.toPath(), List.copyOf(lines), now);
        } catch (IOException e) {
            Alert alert = new Alert(Alert.AlertType.ERROR, "Log nije sačuvan: " + e.getMessage());
            alert.setHeaderText(null);
            alert.initOwner(root.getScene().getWindow());
            alert.showAndWait();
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

        refreshPlaceholder();
    }

    /** Postavlja jednu CSS klasu iz grupe (npr. "mode-run"), a ostale iz iste grupe uklanja. */
    private static void setVariant(Node node, String prefix, String value) {
        node.getStyleClass().removeIf(c -> c.startsWith(prefix));
        node.getStyleClass().add(prefix + value);
    }
}
