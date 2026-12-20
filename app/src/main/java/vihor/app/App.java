package vihor.app;

import java.io.IOException;
import java.net.InetSocketAddress;

import javafx.application.Application;
import javafx.fxml.FXMLLoader;
import javafx.scene.Scene;
import javafx.stage.Stage;

/**
 * Ulazna tačka aplikacije: učitava prozor iz main.fxml i pokreće server za vozilo.
 *
 * <p>Port i adresa se mogu promijeniti sistemskim svojstvima, npr. za simulator na istom računaru:
 * {@code -Dvihor.port=8084 -Dvihor.bind=127.0.0.1}. Bez njih server sluša na svim mrežnim
 * interfejsima, na portu 8084.
 */
public class App extends Application {

    private MainController controller;

    @Override
    public void start(Stage stage) throws IOException {
        FXMLLoader loader = new FXMLLoader(App.class.getResource("main.fxml"));
        Scene scene = new Scene(loader.load());
        controller = loader.getController();
        controller.installShortcuts(scene);

        stage.setTitle("Vihor – upravljanje borbenim vozilom");
        stage.setMinWidth(900);
        stage.setMinHeight(600);
        stage.setScene(scene);
        stage.show();

        controller.startServer(serverAddress());
    }

    @Override
    public void stop() {
        if (controller != null) {
            controller.shutdown();
        }
    }

    private static InetSocketAddress serverAddress() {
        int port = Integer.getInteger("vihor.port", VehicleServer.DEFAULT_PORT);
        String bind = System.getProperty("vihor.bind");
        return bind == null || bind.isBlank() ? new InetSocketAddress(port) : new InetSocketAddress(bind, port);
    }

    public static void main(String[] args) {
        launch(args);
    }
}
