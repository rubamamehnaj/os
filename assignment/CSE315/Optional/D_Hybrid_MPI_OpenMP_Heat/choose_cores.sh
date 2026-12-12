#!/bin/bash
# choose_cores.sh - used by run_symmetric.sh and run_asymmetric.sh (not run on its own).
# Decides which CPUs rank 0 (P-cores) and rank 1 (E-cores) run on, and checks them.
#   1. If you set P_CORES and E_CORES yourself, those are used.
#   2. Otherwise, on a hybrid Intel CPU, the real P-cores and E-cores are used
#      (from /sys/devices/cpu_core/cpus and /sys/devices/cpu_atom/cpus).
#   3. Otherwise the CPUs of this computer are split into two halves:
#      the first half for rank 0, the second half for rank 1.
# P_THREADS / E_THREADS default to one OpenMP thread per CPU of each rank.

# cpu_range: writes a CPU range, for example "0-3", or just "1" if first = last
cpu_range() {
    if [ "$1" -eq "$2" ]; then echo "$1"; else echo "$1-$2"; fi
}

# count_cpus: counts the CPUs in a list like "0-3,8,10-11" (here: 4 + 1 + 2 = 7)
count_cpus() {
    local total=0 part
    for part in ${1//,/ }; do
        if [[ $part == *-* ]]; then
            total=$((total + ${part#*-} - ${part%-*} + 1))
        else
            total=$((total + 1))
        fi
    done
    echo $total
}

if [ -z "$P_CORES" ] || [ -z "$E_CORES" ]; then
    if [ -r /sys/devices/cpu_core/cpus ] && [ -r /sys/devices/cpu_atom/cpus ]; then
        P_CORES=$(cat /sys/devices/cpu_core/cpus)
        E_CORES=$(cat /sys/devices/cpu_atom/cpus)
    else
        CPU_COUNT=$(nproc)
        if [ "$CPU_COUNT" -lt 2 ]; then
            echo "This computer has only 1 CPU, but the two ranks need two different CPUs."
            exit 1
        fi
        HALF=$((CPU_COUNT / 2))
        P_CORES=$(cpu_range 0 $((HALF - 1)))
        E_CORES=$(cpu_range $HALF $((CPU_COUNT - 1)))
    fi
fi
P_THREADS=${P_THREADS:-$(count_cpus "$P_CORES")}
E_THREADS=${E_THREADS:-$(count_cpus "$E_CORES")}

# taskset only works with CPUs this shell is allowed to use, so check before starting MPI
if ! taskset -c "$P_CORES" true 2> /dev/null || ! taskset -c "$E_CORES" true 2> /dev/null; then
    echo "Cannot use the CPUs P_CORES=$P_CORES and E_CORES=$E_CORES on this computer."
    echo "CPUs this shell may use:$(taskset -cp $$ | cut -d: -f2)"
    echo "Set them on the same line as the script, for example:"
    echo "  P_CORES=0-1 E_CORES=2-3 P_THREADS=2 E_THREADS=2 $0"
    exit 1
fi
echo "Rank 0 (P-cores): CPUs $P_CORES, $P_THREADS thread(s) | Rank 1 (E-cores): CPUs $E_CORES, $E_THREADS thread(s)"
