package server;

import java.rmi.RemoteException;
import java.rmi.server.UnicastRemoteObject;
import java.util.HashMap;
import java.util.LinkedList;

import common.AnalysisResult;
import common.MonitorService;
import common.TelemetryData;

/**
 * MonitorServiceImpl (the remote object on the server)
 * ----------------------------------------------------
 * The analytics that used to run inside the old standalone dashboard now run here,
 * on the server (this is the "service extraction" part of the problem).
 * For every client the server keeps its last 30 CPU readings. From them it computes
 * the average and the maximum CPU load. It also computes how much memory is used,
 * and gives a status: "OK", "HIGH CPU" or "HIGH MEMORY".
 * The class extends UnicastRemoteObject. Creating the object "exports" it: RMI
 * starts listening on a TCP port and runs incoming calls on its own threads.
 */
public class MonitorServiceImpl extends UnicastRemoteObject implements MonitorService {

    private static final long serialVersionUID = 1L;
    private static final int READINGS_KEPT_PER_CLIENT = 30;
    private static final double HIGH_CPU_LIMIT = 0.80;      // average CPU above 80% -> "HIGH CPU"
    private static final double HIGH_MEMORY_LIMIT = 0.90;   // memory use above 90% -> "HIGH MEMORY"

    /* client name -> that client's last CPU readings (oldest first) */
    private final HashMap<String, LinkedList<Double>> cpuHistory = new HashMap<>();

    /**
     * Constructor
     * -----------
     * Exports the object on a fixed port (servicePort). A fixed port makes it easy
     * to open the port in a firewall when the client is on another computer.
     */
    public MonitorServiceImpl(int servicePort) throws RemoteException {
        super(servicePort);
    }

    /**
     * ping
     * ----
     * The heartbeat. It just returns the server's clock.
     */
    @Override
    public long ping() {
        return System.currentTimeMillis();
    }

    /**
     * analyze
     * -------
     * Adds the new CPU reading to the client's history (only the last 30 are kept),
     * then computes the results and sends them back to the client.
     * It is "synchronized" because RMI can run calls from different clients on
     * different threads at the same time, and they all use the same cpuHistory map.
     * With synchronized, only one thread at a time can be inside this method.
     */
    @Override
    public synchronized AnalysisResult analyze(TelemetryData data) {
        LinkedList<Double> cpuReadings = getHistoryOf(data.clientName);
        cpuReadings.add(data.cpuLoad);
        if (cpuReadings.size() > READINGS_KEPT_PER_CLIENT)
            cpuReadings.removeFirst();

        double averageCpu = average(cpuReadings);
        double maximumCpu = maximum(cpuReadings);
        double memoryUsed = memoryUsedFraction(data);
        String status = decideStatus(averageCpu, memoryUsed);

        System.out.printf("[%s] cpu avg %.0f%%, memory %.0f%% -> %s%n",
                data.clientName, averageCpu * 100, memoryUsed * 100, status);
        return new AnalysisResult(cpuReadings.size(), averageCpu, maximumCpu, memoryUsed, status);
    }

    /**
     * getHistoryOf
     * ------------
     * Returns the list of CPU readings of a client. The first time a client is
     * seen, an empty list is created for it and a message is printed.
     */
    private LinkedList<Double> getHistoryOf(String clientName) {
        LinkedList<Double> cpuReadings = cpuHistory.get(clientName);
        if (cpuReadings == null) {
            cpuReadings = new LinkedList<>();
            cpuHistory.put(clientName, cpuReadings);
            System.out.println("New client: " + clientName);
        }
        return cpuReadings;
    }

    /**
     * average
     * -------
     * Adds up all the readings and divides by how many there are.
     */
    private static double average(LinkedList<Double> readings) {
        double sum = 0;
        for (double reading : readings)
            sum += reading;
        return sum / readings.size();
    }

    /**
     * maximum
     * -------
     * Returns the biggest reading.
     */
    private static double maximum(LinkedList<Double> readings) {
        double biggest = 0;
        for (double reading : readings)
            biggest = Math.max(biggest, reading);
        return biggest;
    }

    /**
     * memoryUsedFraction
     * ------------------
     * The part of the client's memory that is in use: 1 - free / total.
     * If the client could not read its total memory (0), we return 0.
     */
    private static double memoryUsedFraction(TelemetryData data) {
        if (data.totalMemory <= 0)
            return 0.0;
        return 1.0 - (double) data.freeMemory / data.totalMemory;
    }

    /**
     * decideStatus
     * ------------
     * Gives the status message: "HIGH CPU" if the average CPU load is above 80%,
     * otherwise "HIGH MEMORY" if more than 90% of the memory is used, otherwise "OK".
     */
    private static String decideStatus(double averageCpu, double memoryUsed) {
        if (averageCpu > HIGH_CPU_LIMIT)
            return "HIGH CPU";
        if (memoryUsed > HIGH_MEMORY_LIMIT)
            return "HIGH MEMORY";
        return "OK";
    }
}
