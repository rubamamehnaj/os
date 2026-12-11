#!/bin/bash
# Live core affinity check. Run this in a SECOND terminal while
# ./run_symmetric.sh or ./run_asymmetric.sh is running.
# For every running hybrid_heat_hpc process (one per MPI rank) it shows:
#   - the cores the process is allowed to use (taskset -cp),
#   - the core each of its threads is running on right now (ps, column CORE).
PIDS=$(pgrep -x hybrid_heat_hpc)
if [ -z "$PIDS" ]; then
    echo "No hybrid_heat_hpc process is running. Start ./run_symmetric.sh first."
    exit 1
fi
for PID in $PIDS; do
    echo "=== MPI rank process $PID ==="
    taskset -cp "$PID"
    ps -L -o tid=THREAD -o psr=CORE -o pcpu=CPU% -p "$PID"
done
