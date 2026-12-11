#!/bin/bash
# Symmetric run: 50/50 rows, MPI_Sendrecv.  Rank 0 on the P-cores, rank 1 on the E-cores.
# Find your core numbers with:  lscpu -e
#   (Intel 12th-14th gen on Linux: cat /sys/devices/cpu_core/cpus = P-cores,
#                                  cat /sys/devices/cpu_atom/cpus = E-cores)
P_CORES=${P_CORES:-0-3}      # CPUs for rank 0
E_CORES=${E_CORES:-4-7}      # CPUs for rank 1
P_THREADS=${P_THREADS:-4}    # OpenMP threads of rank 0
E_THREADS=${E_THREADS:-4}    # OpenMP threads of rank 1

mpirun --bind-to none \
  -np 1 -x OMP_NUM_THREADS=$P_THREADS taskset -c $P_CORES ./hybrid_heat_hpc --mode=symmetric : \
  -np 1 -x OMP_NUM_THREADS=$E_THREADS taskset -c $E_CORES ./hybrid_heat_hpc --mode=symmetric
