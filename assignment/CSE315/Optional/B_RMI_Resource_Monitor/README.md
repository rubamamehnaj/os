# Optional B: Distributed Client-Server Resource Monitor (Java RMI)

This is a system resource dashboard split into a **client** (a GUI dashboard) and a **server**. They talk over TCP/IP with Java RMI.
- The client measures its own CPU and memory and shows the results in a window.
- The server does the analytics.
- The client survives server crashes and network hangs.

The architecture justification report is in `ARCHITECTURE.md`.

## Files
- `src/common/MonitorService.java`: the remote interface (`ping`, `analyze`)
- `src/common/TelemetryData.java`: the DTO sent from client to server (CPU load, memory)
- `src/common/AnalysisResult.java`: the DTO sent from server to client (averages, status)
- `src/server/MonitorServiceImpl.java`: the analytics, moved out of the client
- `src/server/MonitorServer.java`: starts the registry and publishes the service
- `src/client/MonitorClient.java`: measures, sends and shows; has the timeouts, heartbeat and reconnect
- `src/client/MonitorClientWindow.java`: the client's GUI window (Swing)
- `build.sh` / `build.bat`: compile everything into the folder `out`
- `run_server.sh` / `run_server.bat`: start the server
- `run_client.sh` / `run_client.bat`: start a client
- `client_window.png`: a screenshot of the client window
- `REPORT.pdf`: this README and the architecture report together

Every class and every method has a comment above it that explains what it does.

## What the question asks, and where I did it
- **Refactor a local system resource dashboard into a decoupled client-server system over TCP/IP, using Java RMI.** The before and after are explained in `ARCHITECTURE.md`. The client and the server are separate programs, each started with its own script.
- **Task 1, service extraction:** the analytics were moved out of the client GUI application into an independent server process.
  - The analytics are the average and maximum CPU over the last 30 samples, the memory use, and the status.
  - They now live in `MonitorServiceImpl.analyze` and its helper methods. The GUI (`MonitorClientWindow`) only shows the results.
- **Task 2, remote serialization:** the remote interface is `MonitorService extends Remote`, and the serializable DTOs `TelemetryData` and `AnalysisResult` carry the structured telemetry and the results over localhost or a LAN.
- **Task 3, fault tolerance:**
  - connection timeouts: `setUpTimeouts` and `TimeoutSocketFactory`;
  - heartbeat pings: `ping()`, every 2 s;
  - automatic reconnection after a server restart or a network drop: `connectWithRetries`, with exponential back-off.
- **Deliverables:**
  - the full client and server source code;
  - startup scripts for Linux (`.sh`) and Windows (`.bat`);
  - the architecture justification report (`ARCHITECTURE.md`);
  - for the live multi-terminal run, see the demo steps below.

## How to compile and run (Java 8 or newer)
```
./build.sh                         (Windows: build.bat)
./run_server.sh                    terminal 1
./run_client.sh localhost pc-1     terminal 2  (opens the client window)
./run_client.sh localhost pc-2     terminal 3  (a second client, optional)
```
**Over a LAN:**
- Start the server with its own IP address, for example `./run_server.sh 192.168.1.23`.
- Open TCP ports 1099 and 1100 in the server's firewall.
- On each client computer run `./run_client.sh 192.168.1.23 pc-1`.

**No screen.** On a computer with no screen (for example over SSH), the client skips the window and only prints in the terminal.

## How my program works
- **Server.**
  - `MonitorServer` starts the RMI registry on port 1099 and registers a `MonitorServiceImpl` object (port 1100) under the name "MonitorService".
  - For every client, `analyze()` keeps the last 30 CPU readings. It computes the average and the maximum, the memory use, and a status ("OK", "HIGH CPU" or "HIGH MEMORY").
  - Small helper methods do each step: `getHistoryOf`, `average`, `maximum`, `memoryUsedFraction`, `decideStatus`.
- **Client.**
  - `main()` opens the window, then repeats two steps forever:
    - `connectWithRetries()` looks up the server in the registry, waiting 1, 2, 4, 8, 16 s between failed tries.
    - `sendSamplesUntilConnectionLost()` sends a heartbeat (`ping`) and a measurement (`analyze`) every 2 s, and shows the result. When a call throws a `RemoteException`, it returns, and `main()` connects again.
  - `log()` writes every message to the terminal and to the log in the window.
- **The window** (`MonitorClientWindow`) shows four values:
  - the connection state;
  - CPU average / maximum;
  - memory used;
  - the status from the server.

  Below them is the log. The network loop runs in the main thread, so the window is only changed through `SwingUtilities.invokeLater()`, as Swing requires.
- **Timeouts.** `setUpTimeouts()` makes every connect attempt and every remote call give up after 3 s, so the client never hangs on a frozen server.

![The client window after the server was killed and restarted: it lost the connection, retried after 1, 2 and 4 s, and connected again](client_window.png)

*Figure: the client window after the server was killed and restarted. The client lost the connection, retried after 1, 2 and 4 s, and connected again.*

## My test (JDK 21, one server and two clients on one machine)
```
[00:16:49] [client] rtt 2 ms | CPU avg 1%, max 2% over 4 samples | memory 3% | OK
[00:16:50] >>> kill -9 server (crash)
[00:16:51] [client] Connection lost (ConnectException), reconnecting...
[00:16:51] [client] Server not reachable, retrying in 1 s
[00:16:52] [client] Server not reachable, retrying in 2 s
[00:16:54] [client] Server not reachable, retrying in 4 s
[00:16:58] >>> restart server
[00:16:58] [client] Connected to server at localhost
[00:16:58] [client] rtt 6 ms | CPU avg 2%, max 2% over 1 samples | memory 3% | OK
[00:17:04] [client] rtt 1 ms | CPU avg 1%, max 2% over 4 samples | memory 3% | OK
[00:17:06] >>> kill -STOP server (frozen / network hang)
[00:17:12] [client] Connection lost (ConnectIOException), reconnecting...
[00:17:15] >>> kill -CONT server
[00:17:15] [client] Connected to server at localhost
[00:17:15] [client] rtt 2 ms | CPU avg 1%, max 2% over 5 samples | memory 3% | OK
[00:17:20] >>> start a second client pc-2
[00:17:20] [client2] Connected to server at localhost
[00:17:20] [client2] rtt 2 ms | CPU avg 0%, max 0% over 1 samples | memory 2% | OK
[00:17:21] [client] rtt 2 ms | CPU avg 2%, max 11% over 8 samples | memory 2% | OK
```
I also ran the client with its window on a virtual screen (Xvfb) and killed and restarted the server. The screenshot above was taken after the reconnection.

How to read it:
- **After the crash** the sample count starts again at 1, because the restarted server has an empty history.
- **After the freeze** it goes on at 5 samples, because the same server process simply woke up.
- **The freeze was found about 6 s after `kill -STOP`.** RMI waited up to 3 s on the old connection and up to 3 s on a new one.
- **Two clients at the same time.** The server keeps a separate history for each of them.

## Fault-tolerance demo for the viva (several terminals)
1. **Server crash.** Press Ctrl+C in the server terminal.
   - The client shows `Connection lost`, then `Server not reachable, retrying in 1 s / 2 s / 4 s ...`.
   - Start the server again: the client shows `Connected to server` and carries on.
2. **Network hang** (Linux or macOS). Run `kill -STOP <server pid>`.
   - After a few seconds the client's calls time out and it starts reconnecting.
   - Run `kill -CONT <server pid>` and it reconnects.
   - On a LAN you can also unplug the server's cable or turn off its Wi-Fi for a few seconds.

## Viva talking points
- **How an RMI call works.**
  - The server puts an object in the **registry**, and the client gets a **stub** for it with `lookup`.
  - Calling a method on the stub sends the arguments over TCP (Java serialization). The method runs on the server, and the result is sent back.
- **DTOs.** `TelemetryData` and `AnalysisResult` implement `Serializable`, so they can travel over the network. The fixed `serialVersionUID` keeps the client and server versions compatible.
- **Why `analyze` is `synchronized`.** RMI can run calls from several clients on different threads at the same time, and they all use the same history map.
- **Why the client looks the server up again after a restart.** The new server process exports a new object, so the old stub does not work any more.
- **Why timeouts are needed.**
  - Without them, a call to a frozen server can wait forever, and connecting to a switched-off computer can take minutes.
  - My client gives up after 3 s when it connects, during the RMI handshake, and when it waits for each reply.
- **Why the GUI uses `invokeLater`.** Swing is not thread-safe. Only Swing's own event thread may change the window, so the network thread asks it to make each change.
