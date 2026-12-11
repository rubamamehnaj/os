# Architecture Justification Report: Distributed Resource Monitor (Java RMI)

CSC413 / CSE315, Optional Problem B

## 1. Before and after
**Before:** a local resource dashboard. One GUI program measured CPU and memory, calculated the statistics and showed them in its window, all in a single process.

**After:** the program is split in two. The client keeps the window (`MonitorClientWindow`) and the measuring. The calculations moved to the server.

```
  CLIENT (each monitored PC)                        SERVER
  +-----------------------------+                   +----------------------------------+
  | measure CPU + memory        |   TelemetryData   | MonitorServiceImpl               |
  | every 2 s                   | ----------------> |   keeps the last 30 samples      |
  |                             |                   |   of each client                 |
  | show the result in the      | <---------------- |   average, max, memory %, status |
  | window (Swing GUI)          |   AnalysisResult  |                                  |
  | timeouts, heartbeat,        |                   | RMI registry (port 1099)         |
  | reconnect                   |                   |                                  |
  +-----------------------------+   TCP 1099/1100   | service object (port 1100)       |
                                                    +----------------------------------+
```

## 2. Why Java RMI
- Both sides are written in Java. With RMI, a remote service is just a Java interface, `MonitorService extends Remote`, so there is no separate interface language or code generator.
- RMI is part of every JDK from Java 8 onwards, so no extra libraries are needed.
- Objects are sent with Java serialization, so our own classes can be used as messages directly.
- gRPC would be the better choice if clients in other languages had to connect, or if the service ran over the internet.

## 3. Operational Task 1: what moved to the server
The **analytics** moved to the server:
- keeping a window of recent CPU readings for each client;
- calculating the average and maximum;
- calculating memory use;
- deciding the status ("OK", "HIGH CPU" above 80% average, "HIGH MEMORY" above 90%).

Benefits:
- The rules live in one place and can change without touching the clients.
- The server sees every client's history.
- The client stays small: it only measures and displays. The window code (`MonitorClientWindow`) contains no calculations at all.

## 4. Operational Task 2: remote interface and DTOs

```java
public interface MonitorService extends Remote {
    long ping() throws RemoteException;                              // heartbeat
    AnalysisResult analyze(TelemetryData data) throws RemoteException;
}
```

- **The DTOs.**
  - `TelemetryData`: client name, time, CPU load, total and free memory.
  - `AnalysisResult`: number of samples, average CPU, maximum CPU, memory used, status.

  Both implement `Serializable` with a fixed `serialVersionUID`.
- **`RemoteException`.** Every remote method declares it, because any call can fail on the network.
- **Fixed port.** The service object is exported on port 1100 instead of a random port, so only two firewall rules are needed: 1099 and 1100.

## 5. Operational Task 3: fault tolerance

| Problem | What the client does |
|---|---|
| Server crashes or is stopped | The next heartbeat (`ping()`, every 2 s) fails with `ConnectException`. The client stops sending and starts reconnecting. |
| Server restarts | Reconnecting means a fresh `lookup` in the registry, because the restarted server has a new object and the old stub is useless. Attempts are spaced 1, 2, 4, 8 and then 16 s apart (exponential back-off), so a dead server is not flooded with requests. |
| Server hangs, or the network drops packets | Timeouts end every wait after 3 s. That covers connecting (a custom `RMISocketFactory`), the RMI handshake (`sun.rmi.transport.tcp.handshakeTimeout`) and each reply (`sun.rmi.transport.tcp.responseTimeout`). The call fails with a `RemoteException` instead of blocking forever. |
| Machine switched off (LAN) | The connect timeout gives up after 3 s instead of the operating system's default of more than a minute. |

Measured on the build machine:
- **Crash:** detected at the next heartbeat. The client reconnected 2 s after the server was restarted.
- **Freeze:** with the server frozen by `kill -STOP`, the failure was detected about 6–7 s later. That is up to 2 s until the next heartbeat, then two 3 s timeouts: the first while RMI checks its reused connection, the second while it opens a new one. The client reconnected as soon as the server was resumed.

## 6. Concurrency
- RMI runs each incoming call on its own thread, so two clients can be inside `analyze()` at the same time.
- The method is `synchronized`, so the shared history map is updated by one call at a time.
- The client's network loop runs in the main thread: measure, send, show, sleep. The window is drawn by Swing's own event thread. The loop never changes the window directly; it hands every change to that thread with `SwingUtilities.invokeLater()`, because Swing is not thread-safe.

## 7. Limitations and possible improvements
- Samples taken while the server is down are lost. The client could keep them in a list and send them after reconnecting.
- The server keeps its history in memory, so a restart starts from zero. A database or file would keep it.
- There is no encryption or login. Production use would add `javax.rmi.ssl` sockets and an authentication token. It would also add a deserialization filter (`jdk.serialFilter`), because receiving serialized objects from unknown machines is a security risk.
