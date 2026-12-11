package common;

import java.io.Serializable;

/**
 * TelemetryData (a Data Transfer Object, client -> server)
 * --------------------------------------------------------
 * One measurement of the client computer: its CPU load and its memory.
 * It implements Serializable, so RMI can turn the object into bytes, send them
 * over the TCP connection, and build an identical object on the server.
 * The fields are "final": a DTO only carries data, nobody changes it.
 */
public class TelemetryData implements Serializable {

    /* Version number of this class. The client and the server must use the same
       version, otherwise RMI refuses to read the object. */
    private static final long serialVersionUID = 1L;

    public final String clientName;
    public final long timestamp;      // when the measurement was taken (milliseconds)
    public final double cpuLoad;      // 0.0 (idle) to 1.0 (100% busy)
    public final long totalMemory;    // bytes
    public final long freeMemory;     // bytes

    /**
     * Creates a measurement. The time stamp is set to "now".
     */
    public TelemetryData(String clientName, double cpuLoad, long totalMemory, long freeMemory) {
        this.clientName = clientName;
        this.timestamp = System.currentTimeMillis();
        this.cpuLoad = cpuLoad;
        this.totalMemory = totalMemory;
        this.freeMemory = freeMemory;
    }
}
