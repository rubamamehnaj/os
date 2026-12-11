package common;

import java.io.Serializable;

/**
 * AnalysisResult (a Data Transfer Object, server -> client)
 * ---------------------------------------------------------
 * The result that the server calculates from the client's recent measurements.
 * Like TelemetryData, it is Serializable so RMI can send it over the network.
 */
public class AnalysisResult implements Serializable {

    private static final long serialVersionUID = 1L;

    public final int numberOfSamples;   // how many recent measurements the averages are based on
    public final double averageCpu;     // 0.0 to 1.0
    public final double maximumCpu;     // 0.0 to 1.0
    public final double memoryUsed;     // 0.0 to 1.0 (part of the memory that is in use)
    public final String status;         // "OK", "HIGH CPU" or "HIGH MEMORY"

    /**
     * Creates a result with all its values.
     */
    public AnalysisResult(int numberOfSamples, double averageCpu, double maximumCpu,
                          double memoryUsed, String status) {
        this.numberOfSamples = numberOfSamples;
        this.averageCpu = averageCpu;
        this.maximumCpu = maximumCpu;
        this.memoryUsed = memoryUsed;
        this.status = status;
    }

    /**
     * toString
     * --------
     * Makes the one-line text that the client prints, with the values as percentages,
     * for example "CPU avg 12%, max 30% over 5 samples | memory 41% | OK".
     */
    @Override
    public String toString() {
        return String.format("CPU avg %.0f%%, max %.0f%% over %d samples | memory %.0f%% | %s",
                averageCpu * 100, maximumCpu * 100, numberOfSamples, memoryUsed * 100, status);
    }
}
