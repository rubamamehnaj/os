package client;

import java.awt.BorderLayout;
import java.awt.Font;
import java.awt.GridLayout;

import javax.swing.BorderFactory;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JPanel;
import javax.swing.JScrollPane;
import javax.swing.JTextArea;
import javax.swing.SwingUtilities;

import common.AnalysisResult;

/**
 * MonitorClientWindow (the GUI of the client)
 * -------------------------------------------
 * A small Swing window: the dashboard the user looks at. At the top it shows the
 * connection to the server, the CPU load, the memory use and the status that the
 * server calculated. Below that is a log of everything that happened (connected,
 * connection lost, reconnecting, every result).
 * The window only SHOWS results. All the analytics run on the server.
 *
 * Swing rule: a window may only be changed by Swing's own thread (the "event
 * dispatch thread"). Our network loop runs in the main thread, so every method
 * below uses SwingUtilities.invokeLater(), which asks the Swing thread to make
 * the change for us.
 */
public class MonitorClientWindow {

    private final JFrame frame;
    private final JLabel connectionLabel = new JLabel("not connected yet");
    private final JLabel cpuLabel = new JLabel("-");
    private final JLabel memoryLabel = new JLabel("-");
    private final JLabel statusLabel = new JLabel("-");
    private final JTextArea logArea = new JTextArea(12, 80);

    /**
     * Constructor
     * -----------
     * Builds the window: a panel with four "name: value" rows at the top, and the
     * log (a text area inside a scroll pane) below it. Closing the window ends
     * the client program.
     */
    public MonitorClientWindow(String clientName) {
        frame = new JFrame("Resource Monitor - " + clientName);

        JPanel valuesPanel = new JPanel(new GridLayout(4, 2, 10, 4));
        valuesPanel.setBorder(BorderFactory.createEmptyBorder(10, 10, 10, 10));
        valuesPanel.add(new JLabel("Server:"));
        valuesPanel.add(connectionLabel);
        valuesPanel.add(new JLabel("CPU (average / maximum):"));
        valuesPanel.add(cpuLabel);
        valuesPanel.add(new JLabel("Memory used:"));
        valuesPanel.add(memoryLabel);
        valuesPanel.add(new JLabel("Status (from the server):"));
        valuesPanel.add(statusLabel);

        logArea.setEditable(false);
        logArea.setFont(new Font(Font.MONOSPACED, Font.PLAIN, 12));

        frame.add(valuesPanel, BorderLayout.NORTH);
        frame.add(new JScrollPane(logArea), BorderLayout.CENTER);
        frame.setDefaultCloseOperation(JFrame.EXIT_ON_CLOSE);
        frame.pack();
        frame.setVisible(true);
    }

    /**
     * showConnection
     * --------------
     * Shows the state of the connection, for example "connected to localhost"
     * or "connection lost, reconnecting...".
     */
    public void showConnection(String connectionText) {
        SwingUtilities.invokeLater(() -> connectionLabel.setText(connectionText));
    }

    /**
     * showResult
     * ----------
     * Shows the numbers of the newest AnalysisResult that came back from the server.
     */
    public void showResult(AnalysisResult result) {
        SwingUtilities.invokeLater(() -> {
            cpuLabel.setText(String.format("%.0f%% / %.0f%%  (last %d samples)",
                    result.averageCpu * 100, result.maximumCpu * 100, result.numberOfSamples));
            memoryLabel.setText(String.format("%.0f%%", result.memoryUsed * 100));
            statusLabel.setText(result.status);
        });
    }

    /**
     * addLogLine
     * ----------
     * Adds one line at the bottom of the log and scrolls down, so the newest
     * line is always visible.
     */
    public void addLogLine(String line) {
        SwingUtilities.invokeLater(() -> {
            logArea.append(line + "\n");
            logArea.setCaretPosition(logArea.getDocument().getLength());
        });
    }
}
