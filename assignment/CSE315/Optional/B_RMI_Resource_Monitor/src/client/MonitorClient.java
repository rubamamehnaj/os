package client;

import java.awt.GraphicsEnvironment;
import java.io.IOException;
import java.lang.management.ManagementFactory;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.rmi.RemoteException;
import java.rmi.registry.LocateRegistry;
import java.rmi.registry.Registry;
import java.rmi.server.RMISocketFactory;
import java.text.SimpleDateFormat;
import java.util.Date;

import javax.swing.SwingUtilities;

import common.AnalysisResult;
import common.MonitorService;
import common.TelemetryData;

/**
 * MonitorClient (the client program)
 * ----------------------------------
 * The client is the resource dashboard that the user sees: a small window
 * (MonitorClientWindow). Every 2 seconds the client:
 *   1. sends a heartbeat (ping) to check that the server is alive,
 *   2. measures this computer's CPU load and memory (a TelemetryData object),
 *   3. sends the measurement to the server and shows the AnalysisResult it gets back.
 * The client itself does no analytics any more; that part was moved to the server.
 * Every message is also printed in the terminal. On a computer without a screen
 * (for example over SSH), the window is skipped and only the terminal is used.
 *
 * Fault tolerance:
 *   - timeouts  : a connection attempt or a remote call gives up after 3 s, so the
 *                 client never hangs forever on a frozen server or a dead network;
 *   - heartbeat : ping() before every sample; an exception means the link is down;
 *   - reconnect : the client looks the server up again and again, waiting
 *                 1, 2, 4, 8, 16 s between tries, until the server is back.
 *
 * Usage: java -cp out client.MonitorClient [server-host] [client-name]
 */
public class MonitorClient {

    private static final int REGISTRY_PORT = 1099;
    private static final int SAMPLE_INTERVAL_MS = 2000;     // one heartbeat and sample every 2 s
    private static final int TIMEOUT_MS = 3000;             // give up on a connect or a call after 3 s
    private static final int FIRST_RETRY_DELAY_MS = 1000;
    private static final int LONGEST_RETRY_DELAY_MS = 16000;

    /* The GUI window, or null when there is no screen (then only the terminal is used). */
    private static MonitorClientWindow window = null;

    /**
     * main
     * ----
     * Reads the server address and the client name from the command line (the
     * defaults are "localhost" and this computer's name), opens the window (if
     * there is a screen) and sets up the timeouts. Then it runs forever: connect
     * to the server, send samples until the connection is lost, connect again,
     * and so on. Closing the window ends the program.
     */
    public static void main(String[] args) throws Exception {
        String serverHost = args.length > 0 ? args[0] : "localhost";
        String clientName = args.length > 1 ? args[1] : InetAddress.getLocalHost().getHostName();

        if (!GraphicsEnvironment.isHeadless())
            SwingUtilities.invokeAndWait(() -> window = new MonitorClientWindow(clientName));
        setUpTimeouts();

        while (true) {
            MonitorService server = connectWithRetries(serverHost);
            log("Connected to server at " + serverHost);
            showConnection("connected to " + serverHost);
            sendSamplesUntilConnectionLost(server, clientName);
        }
    }

    /**
     * connectWithRetries
     * ------------------
     * Keeps trying to connect until it works. After every failed try it waits, and
     * the waiting time doubles each time: 1, 2, 4, 8, 16, 16, ... seconds. This is
     * called exponential back-off. If the server is down for a long time, the client
     * does not flood the network with connection attempts.
     */
    private static MonitorService connectWithRetries(String serverHost) throws InterruptedException {
        int retryDelayMs = FIRST_RETRY_DELAY_MS;
        while (true) {
            MonitorService server = lookUpServer(serverHost);
            if (server != null)
                return server;

            log("Server not reachable, retrying in " + retryDelayMs / 1000 + " s");
            showConnection("not reachable, retrying in " + retryDelayMs / 1000 + " s");
            Thread.sleep(retryDelayMs);
            retryDelayMs = Math.min(retryDelayMs * 2, LONGEST_RETRY_DELAY_MS);
        }
    }

    /**
     * lookUpServer
     * ------------
     * Asks the RMI registry on the server computer for "MonitorService". The
     * registry sends back a stub: a local object with the same methods as the
     * server, which forwards every call over the network.
     * Returns null if the registry cannot be reached (for example, the server is down).
     */
    private static MonitorService lookUpServer(String serverHost) {
        try {
            Registry registry = LocateRegistry.getRegistry(serverHost, REGISTRY_PORT);
            return (MonitorService) registry.lookup(MonitorService.NAME);
        } catch (Exception e) {
            return null;
        }
    }

    /**
     * sendSamplesUntilConnectionLost
     * ------------------------------
     * Every 2 seconds: heartbeat (and its round-trip time), measure, send, show.
     * A RemoteException from any call means the connection is broken: the server
     * crashed, it is frozen (the call timed out), or the network is down. Then we
     * show a message and return, so that main() connects again.
     */
    private static void sendSamplesUntilConnectionLost(MonitorService server, String clientName)
            throws InterruptedException {
        while (true) {
            try {
                long pingStartTime = System.currentTimeMillis();
                server.ping();
                long roundTripTimeMs = System.currentTimeMillis() - pingStartTime;

                AnalysisResult result = server.analyze(measureThisComputer(clientName));
                log("rtt " + roundTripTimeMs + " ms | " + result);
                if (window != null)
                    window.showResult(result);
            } catch (RemoteException e) {
                log("Connection lost (" + e.getClass().getSimpleName() + "), reconnecting...");
                showConnection("connection lost, reconnecting...");
                return;
            }
            Thread.sleep(SAMPLE_INTERVAL_MS);
        }
    }

    /**
     * log
     * ---
     * Prints a message in the terminal, and also adds it (with the time) to the
     * log in the window, if there is a window.
     */
    private static void log(String message) {
        System.out.println(message);
        if (window != null)
            window.addLogLine(new SimpleDateFormat("HH:mm:ss").format(new Date()) + "  " + message);
    }

    /**
     * showConnection
     * --------------
     * Shows the connection state in the window (if there is a window).
     */
    private static void showConnection(String connectionText) {
        if (window != null)
            window.showConnection(connectionText);
    }

    /**
     * measureThisComputer
     * -------------------
     * Reads this computer's CPU load and memory through Java's
     * OperatingSystemMXBean, which works on Windows, Linux and macOS.
     * The first CPU reading can be negative ("not measured yet"), so we use 0 then.
     */
    @SuppressWarnings("deprecation")   // these method names still work on new Java versions
    private static TelemetryData measureThisComputer(String clientName) {
        com.sun.management.OperatingSystemMXBean systemInfo =
                (com.sun.management.OperatingSystemMXBean) ManagementFactory.getOperatingSystemMXBean();
        double cpuLoad = Math.max(0.0, systemInfo.getSystemCpuLoad());
        return new TelemetryData(clientName, cpuLoad,
                systemInfo.getTotalPhysicalMemorySize(), systemInfo.getFreePhysicalMemorySize());
    }

    /**
     * setUpTimeouts
     * -------------
     * Without timeouts, a call to a frozen server can wait forever, and connecting to
     * a computer that is switched off can take minutes.
     *   - responseTimeout / handshakeTimeout: how long RMI waits for an answer on an
     *     open connection. They must be set before the first RMI call.
     *   - TimeoutSocketFactory: limits how long opening a new connection may take.
     */
    private static void setUpTimeouts() throws IOException {
        System.setProperty("sun.rmi.transport.tcp.responseTimeout", String.valueOf(TIMEOUT_MS));
        System.setProperty("sun.rmi.transport.tcp.handshakeTimeout", String.valueOf(TIMEOUT_MS));
        RMISocketFactory.setSocketFactory(new TimeoutSocketFactory());
    }

    /**
     * TimeoutSocketFactory
     * --------------------
     * RMI opens its TCP connections through a "socket factory". This one works like
     * the normal one, except that connect() gives up after TIMEOUT_MS milliseconds.
     */
    private static class TimeoutSocketFactory extends RMISocketFactory {

        @Override
        public Socket createSocket(String host, int port) throws IOException {
            Socket socket = new Socket();
            socket.connect(new InetSocketAddress(host, port), TIMEOUT_MS);
            return socket;
        }

        @Override
        public ServerSocket createServerSocket(int port) throws IOException {
            return new ServerSocket(port);
        }
    }
}
