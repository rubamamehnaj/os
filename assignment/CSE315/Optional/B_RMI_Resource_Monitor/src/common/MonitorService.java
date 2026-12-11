package common;

import java.rmi.Remote;
import java.rmi.RemoteException;

/**
 * MonitorService (the remote interface)
 * -------------------------------------
 * This interface lists the methods that a client can call on the server over
 * the network. Both the client and the server have a copy of it.
 * It extends java.rmi.Remote, which tells Java RMI that the methods may be
 * called from another computer. Every method must declare RemoteException,
 * because any remote call can fail: the server can crash, the network can go
 * down, or the call can time out.
 */
public interface MonitorService extends Remote {

    /** The name under which the server registers itself in the RMI registry. */
    String NAME = "MonitorService";

    /**
     * ping (the heartbeat)
     * --------------------
     * Returns the server's clock. The client calls it before every sample. If it
     * answers, the server is alive; if it throws RemoteException, the link is down.
     */
    long ping() throws RemoteException;

    /**
     * analyze
     * -------
     * The client sends one measurement (a TelemetryData object). The server
     * runs the analytics on it and sends back the result (an AnalysisResult object).
     */
    AnalysisResult analyze(TelemetryData data) throws RemoteException;
}
