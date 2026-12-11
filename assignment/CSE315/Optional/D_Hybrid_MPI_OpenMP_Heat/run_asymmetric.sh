#!/bin/bash
# Asymmetric run: 70/30 rows (change with RATIO=0.65), directed MPI_Send/MPI_Recv.
# Same core settings as run_symmetric.sh.
P_CORES=${P_CORES:-0-3}
E_CORES=${E_CORES:-4-7}
P_THREADS=${P_THREADS:-4}
E_THREADS=${E_THREADS:-4}
RATIO=${RATIO:-0.70}

mpirun --bind-to none \
  -np 1 -x OMP_NUM_THREADS=$P_THREADS taskset -c $P_CORES ./hybrid_heat_hpc --mode=asymmetric --ratio=$RATIO : \
  -np 1 -x OMP_NUM_THREADS=$E_THREADS taskset -c $E_CORES ./hybrid_heat_hpc --mode=asymmetric --ratio=$RATIO
