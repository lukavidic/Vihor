package vihor.app;

import java.io.BufferedInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.time.LocalTime;
import java.util.Map;
import java.util.concurrent.Executor;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

/**
 * TCP server na koji se spaja vozilo (app-interface.md, 2 i 5).
 *
 * <ul>
 *   <li>Radi u posebnim nitima, pa GUI nikad ne čeka na mrežu.</li>
 *   <li>Prima jedno vozilo. Nova konekcija zamjenjuje staru.</li>
 *   <li>Konekcija je uspostavljena tek kad stigne HELLO. Ako ne stigne za 5 s, konekcija se zatvara.</li>
 *   <li>Dok je konekcija uspostavljena, šalje PING svake sekunde.</li>
 *   <li>Ako 3 s ne stigne nijedan red, ili vozilo zatvori konekciju, javlja prekid.</li>
 * </ul>
 *
 * <p>Svi događaji se predaju {@link Listener}-u preko zadatog {@link Executor}-a. Za GUI je to
 * {@code Platform::runLater}, pa listener smije direktno mijenjati ekran.
 */
public final class VehicleServer {

    public static final int DEFAULT_PORT = 8084;

    static final long PING_PERIOD_MS = 1000;
    static final long LINK_TIMEOUT_MS = 3000;
    static final long HELLO_TIMEOUT_MS = 5000;
    private static final long TICK_MS = 100;

    /** Događaji servera. Pozivaju se preko executora zadatog u konstruktoru. */
    public interface Listener {

        /** Server je otvorio port i čeka vozilo. */
        void onListening(int port);

        /** Port nije mogao biti otvoren (npr. zauzet). */
        void onServerError(String message);

        /** Primljen je red od vozila (ispravan ili neispravan). Prazni redovi se ne javljaju. */
        void onLine(LogLine line);

        /** Stigao je HELLO: konekcija je uspostavljena. */
        void onVehicleConnected(String ip, String firmware, String connectionNumber);

        /** Neko se spojio, ali HELLO nije stigao za 5 s, pa je konekcija zatvorena. */
        void onHelloTimeout(String ip);

        /** Uspostavljena konekcija je prekinuta. */
        void onConnectionLost(String reason);
    }

    private final InetSocketAddress bindAddress;
    private final Listener listener;
    private final Executor callbacks;
    private final ScheduledExecutorService scheduler =
            Executors.newSingleThreadScheduledExecutor(r -> daemon(r, "vihor-net-timer"));

    private volatile boolean running;
    private volatile ServerSocket serverSocket;
    private Connection current; // zaštićeno sa synchronized (this)

    /** Server na svim mrežnim interfejsima, na zadatom portu. */
    public VehicleServer(int port, Listener listener, Executor callbacks) {
        this(new InetSocketAddress(port), listener, callbacks);
    }

    /** Server na zadatoj adresi (npr. samo localhost za testove i simulator). */
    public VehicleServer(InetSocketAddress bindAddress, Listener listener, Executor callbacks) {
        this.bindAddress = bindAddress;
        this.listener = listener;
        this.callbacks = callbacks;
    }

    /** Otvara port i počinje da prima vozilo. */
    public void start() {
        running = true;
        daemon(this::acceptLoop, "vihor-net-accept").start();
        scheduler.scheduleAtFixedRate(this::tick, TICK_MS, TICK_MS, TimeUnit.MILLISECONDS);
    }

    /** Zatvara port i konekciju. Poziva se pri gašenju aplikacije. */
    public void stop() {
        running = false;
        closeQuietly(serverSocket);
        Connection c;
        synchronized (this) {
            c = current;
            current = null;
        }
        if (c != null) {
            c.close();
        }
        scheduler.shutdownNow();
    }

    /**
     * Šalje komandu vozilu (START ili STOP). Slanje ide u mrežnoj niti, pa GUI ne čeka.
     *
     * @return false ako konekcija nije uspostavljena, pa komanda nije poslana
     */
    public boolean sendCommand(String command) {
        Connection c = currentConnection();
        if (c == null || !c.established) {
            return false;
        }
        scheduler.execute(() -> send(c, command));
        return true;
    }

    // ---------------------------------------------------------------- niti

    private void acceptLoop() {
        try (ServerSocket ss = new ServerSocket()) {
            ss.bind(bindAddress);
            serverSocket = ss;
            notify(l -> l.onListening(ss.getLocalPort()));
            while (running) {
                Socket socket = ss.accept();
                socket.setTcpNoDelay(true);
                accept(socket);
            }
        } catch (IOException e) {
            if (running) {
                notify(l -> l.onServerError("Port " + bindAddress.getPort() + " nije moguće otvoriti: " + e.getMessage()));
            }
        }
    }

    private void accept(Socket socket) {
        Connection c = new Connection(socket);
        Connection old;
        synchronized (this) {
            old = current;
            current = c;
        }
        if (old != null) {
            old.close();
            if (old.established) {
                notify(l -> l.onConnectionLost("nova konekcija od " + c.ip));
            }
        }
        daemon(() -> readLoop(c), "vihor-net-reader").start();
    }

    private void readLoop(Connection c) {
        try {
            InputStream in = new BufferedInputStream(c.socket.getInputStream());
            String text;
            while ((text = readLine(in)) != null && !c.closed) {
                c.lastReceived = System.nanoTime();
                LogLine line = LogParser.parse(text, LocalTime.now());
                if (line == null) {
                    continue;
                }
                if (!c.established && isHello(line)) {
                    c.established = true;
                    Map<String, String> kv = LogParser.keyValues(line.body());
                    notify(l -> l.onVehicleConnected(c.ip, kv.get("FW"), kv.get("CONN")));
                }
                notify(l -> l.onLine(line));
            }
        } catch (IOException e) {
            // Konekcija je zatvorena (sa naše ili sa druge strane).
        }
        boolean wasEstablished = c.established;
        if (drop(c) && wasEstablished) {
            notify(l -> l.onConnectionLost("vozilo je zatvorilo konekciju"));
        }
    }

    /** Poziva se svakih 100 ms: PING i provjera rokova. */
    private void tick() {
        Connection c = currentConnection();
        if (c == null) {
            return;
        }
        long now = System.nanoTime();
        if (!c.established) {
            if (ms(now - c.connectedAt) > HELLO_TIMEOUT_MS && drop(c)) {
                notify(l -> l.onHelloTimeout(c.ip));
            }
            return;
        }
        if (ms(now - c.lastReceived) > LINK_TIMEOUT_MS) {
            if (drop(c)) {
                notify(l -> l.onConnectionLost("3 s bez poruka od vozila"));
            }
            return;
        }
        if (ms(now - c.lastPing) >= PING_PERIOD_MS) {
            c.lastPing = now;
            send(c, "PING");
        }
    }

    /** Šalje jedan red. Poziva se samo iz niti scheduler-a, pa se redovi nikad ne miješaju. */
    private void send(Connection c, String command) {
        if (c.closed) {
            return;
        }
        try {
            OutputStream out = c.socket.getOutputStream();
            out.write((command + "\n").getBytes(StandardCharsets.US_ASCII));
            out.flush();
        } catch (IOException e) {
            boolean wasEstablished = c.established;
            if (drop(c) && wasEstablished) {
                notify(l -> l.onConnectionLost("greška pri slanju: " + e.getMessage()));
            }
        }
    }

    // ---------------------------------------------------------------- pomoćno

    /**
     * Čita jedan red do '\n'. Čuva najviše 100 znakova, pa parser vidi da je red predugačak,
     * a ostatak predugačkog reda odbacuje.
     *
     * @return red bez '\n', ili null kad se konekcija zatvori
     */
    static String readLine(InputStream in) throws IOException {
        StringBuilder sb = new StringBuilder();
        int b;
        while ((b = in.read()) != -1) {
            if (b == '\n') {
                return sb.toString();
            }
            if (sb.length() <= LogParser.MAX_TEXT_LENGTH) {
                sb.append((char) b);
            }
        }
        return sb.length() > 0 ? sb.toString() : null;
    }

    private static boolean isHello(LogLine line) {
        return line.isValid() && "SYS".equals(line.module()) && "HELLO".equals(LogParser.event(line.body()));
    }

    /** Skida konekciju ako je još aktuelna i zatvara je. Vraća true samo prvi put. */
    private boolean drop(Connection c) {
        synchronized (this) {
            if (current != c) {
                return false;
            }
            current = null;
        }
        c.close();
        return true;
    }

    private synchronized Connection currentConnection() {
        return current;
    }

    private void notify(java.util.function.Consumer<Listener> event) {
        callbacks.execute(() -> event.accept(listener));
    }

    private static long ms(long nanos) {
        return TimeUnit.NANOSECONDS.toMillis(nanos);
    }

    private static Thread daemon(Runnable r, String name) {
        Thread t = new Thread(r, name);
        t.setDaemon(true);
        return t;
    }

    private static void closeQuietly(AutoCloseable c) {
        if (c != null) {
            try {
                c.close();
            } catch (Exception ignored) {
                // nema šta da se uradi
            }
        }
    }

    /** Jedna konekcija sa vozilom. */
    private static final class Connection {
        final Socket socket;
        final String ip;
        final long connectedAt = System.nanoTime();
        volatile long lastReceived = connectedAt;
        volatile long lastPing = connectedAt;
        volatile boolean established;
        volatile boolean closed;

        Connection(Socket socket) {
            this.socket = socket;
            this.ip = socket.getInetAddress().getHostAddress();
        }

        void close() {
            closed = true;
            closeQuietly(socket);
        }
    }
}
