#!/bin/bash
# Symmetric run: 50/50 rows, MPI_Sendrecv. Rank 0 on the P-cores, rank 1 on the E-cores.
# Without settings, choose_cores.sh picks the cores (real P/E cores, or two halves).
# To choose them yourself (find the numbers with ./find_cores.sh), put the settings
# on the SAME line as the script, for example:
#   P_CORES=0-7 E_CORES=16-23 P_THREADS=8 E_THREADS=8 ./run_symmetric.sh
cd "$(dirname "$0")"
source ./choose_cores.sh

# --bind-to none   : mpirun must not move the ranks; taskset pins them instead
# --oversubscribe  : allow 2 ranks even if Open MPI counts only 1 core (e.g. hyper-threads)
mpirun --bind-to none --oversubscribe \
  -np 1 -x OMP_NUM_THREADS=$P_THREADS taskset -c $P_CORES ./hybrid_heat_hpc --mode=symmetric : \
  -np 1 -x OMP_NUM_THREADS=$E_THREADS taskset -c $E_CORES ./hybrid_heat_hpc --mode=symmetric
