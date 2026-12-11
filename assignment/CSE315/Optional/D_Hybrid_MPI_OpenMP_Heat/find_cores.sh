#!/bin/bash
# Topology inspection: which logical CPUs are P-cores and which are E-cores?
#   P-cores: higher maximum frequency (MAXMHZ), and two logical CPUs per core
#            (Hyper-Threading / SMT: two CPU numbers with the same CORE number).
#   E-cores: lower maximum frequency, one logical CPU per core.
echo "=== lscpu -e ==="
lscpu -e=CPU,CORE,SOCKET,ONLINE,MAXMHZ
echo
if [ -r /sys/devices/cpu_core/cpus ] && [ -r /sys/devices/cpu_atom/cpus ]; then
    P_LIST=$(cat /sys/devices/cpu_core/cpus)
    E_LIST=$(cat /sys/devices/cpu_atom/cpus)
    echo "P-cores (from /sys/devices/cpu_core/cpus): $P_LIST"
    echo "E-cores (from /sys/devices/cpu_atom/cpus): $E_LIST"
    echo
    echo "Use them like this:"
    echo "  P_CORES=$P_LIST E_CORES=$E_LIST ./run_symmetric.sh"
    echo "  P_CORES=$P_LIST E_CORES=$E_LIST ./run_asymmetric.sh"
else
    echo "This CPU has no separate P-core and E-core groups (it is not a hybrid Intel CPU)."
    echo "Pick two different sets of CPUs from the list above for P_CORES and E_CORES."
fi
if command -v hwloc-ls > /dev/null; then
    echo
    echo "=== hwloc-ls ==="
    hwloc-ls --no-io
fi
