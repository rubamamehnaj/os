package server;

import java.rmi.registry.LocateRegistry;
import java.rmi.registry.Registry;

import common.MonitorService;

/**
 * MonitorServer (the program that starts the server)
 * --------------------------------------------------
 * 1. Starts an RMI registry on port 1099. The registry is like a phone book:
 *    clients ask it for "MonitorService" and get back a stub (a local object
 *    that forwards every method call over the network to the server).
 * 2. Creates the remote object (MonitorServiceImpl) on port 1100.
 * 3. Registers it in the registry under the name "MonitorService".
 * After that, main() ends, but the program keeps running, because RMI's own
 * threads wait for calls. Stop the server with Ctrl+C.
 * On a LAN, start it with -Djava.rmi.server.hostname=<this computer's IP>, so the
 * stubs that clients receive contain the right address (see run_server.sh).
 */
public class MonitorServer {

    private static final int REGISTRY_PORT = 1099;
    private static final int SERVICE_PORT = 1100;

    public static void main(String[] args) throws Exception {
        Registry registry = LocateRegistry.createRegistry(REGISTRY_PORT);
        MonitorServiceImpl service = new MonitorServiceImpl(SERVICE_PORT);
        registry.rebind(MonitorService.NAME, service);
        System.out.println("Monitor server ready (registry port " + REGISTRY_PORT
                + ", service port " + SERVICE_PORT + ")");
    }
}
