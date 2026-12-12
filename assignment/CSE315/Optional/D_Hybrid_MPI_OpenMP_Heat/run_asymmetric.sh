#!/bin/bash
# Asymmetric run: 70/30 rows (change it with RATIO=0.65), directed MPI_Send/MPI_Recv.
# The cores are chosen the same way as in run_symmetric.sh, for example:
#   P_CORES=0-7 E_CORES=16-23 P_THREADS=8 E_THREADS=8 ./run_asymmetric.sh
cd "$(dirname "$0")"
source ./choose_cores.sh
RATIO=${RATIO:-0.70}

mpirun --bind-to none --oversubscribe \
  -np 1 -x OMP_NUM_THREADS=$P_THREADS taskset -c $P_CORES ./hybrid_heat_hpc --mode=asymmetric --ratio=$RATIO : \
  -np 1 -x OMP_NUM_THREADS=$E_THREADS taskset -c $E_CORES ./hybrid_heat_hpc --mode=asymmetric --ratio=$RATIO
