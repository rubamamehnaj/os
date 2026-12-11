#!/bin/bash
# Run on TWO machines: rank 0 on the first host in hosts.txt (the P-core machine)
# and rank 1 on the second host (the E-core machine). --map-by node puts one
# rank on each machine, in the order of the hostfile.
# Before the first run (see README, "Running on two machines"):
#   1. the same Open MPI version on both machines,
#   2. passwordless SSH from this machine to both (ssh-keygen + ssh-copy-id),
#   3. this folder, with the compiled program, at the same path on both machines.
# Usage: ./run_two_nodes.sh [symmetric|asymmetric]          (default: asymmetric)
MODE=${1:-asymmetric}
HOSTFILE=${HOSTFILE:-hosts.txt}
export OMP_NUM_THREADS=${OMP_NUM_THREADS:-4}     # OpenMP threads on each machine

mpirun --hostfile "$HOSTFILE" --map-by node -np 2 -x OMP_NUM_THREADS \
       ./hybrid_heat_hpc --mode="$MODE"
