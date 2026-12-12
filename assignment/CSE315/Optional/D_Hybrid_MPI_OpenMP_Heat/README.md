# Optional D: Hybrid Heterogeneous Cluster Computing (P-cores vs E-cores, MPI + OpenMP)

## Files
- `hybrid_heat_hpc.c`: the starter code, completed and split into functions, with comments above every function
- `Makefile`: builds the program
- `run_symmetric.sh` and `run_asymmetric.sh`: the two launch scripts (one machine, two CPU sets)
- `choose_cores.sh`: used by the two launch scripts to choose and check the CPUs of each rank
- `run_two_nodes.sh`: the launch script for two machines
- `hosts.txt`: the MPI hostfile for two machines
- `find_cores.sh`: topology inspection, to find the P-core and E-core CPU numbers
- `show_affinity.sh`: shows the live core affinity of the running ranks
- `benchmark_output.txt`: the output of my benchmark run (shown below)
- `REPORT.pdf`: this README

## What the question asks, and where I did it
- **I.1 Topology inspection with `lscpu -e` or `hwloc-ls`, to find the P-cores and E-cores.** `find_cores.sh` runs both. On a hybrid Intel CPU it also reads the P-core and E-core lists from `/sys/devices/cpu_core/cpus` and `/sys/devices/cpu_atom/cpus`.
- **I.2 Cluster configuration: 2 nodes or VMs with passwordless SSH and Open MPI, or 2 separate CPU sets on one hybrid computer, with rank 0 only on P-cores and rank 1 only on E-cores.**
  - Two machines: `hosts.txt`, `run_two_nodes.sh`, and the SSH steps in "Running on two machines" below.
  - One machine: `run_symmetric.sh` / `run_asymmetric.sh` pin each rank with `taskset`. `choose_cores.sh` picks the real P-cores and E-cores automatically on a hybrid Intel CPU.
- **II. The 2D heat stencil (N = 4096, 500 iterations), with each cell set to the average of its 4 neighbours.** `updateGrid`, using OpenMP.
- **Mode 1, symmetric:** a 50/50 row split and paired `MPI_Sendrecv` (`exchangeHaloSymmetric`).
- **Mode 2, asymmetric:** a 70/30 compute-weighted split and directed `MPI_Send` / `MPI_Recv` with custom tags (`exchangeHaloAsymmetric`, `TAG_HALO_DOWN` and `TAG_HALO_UP`).
- **III. The starter hybrid MPI + OpenMP code.** It was completed and split into functions (see below).
- **IV and V. Deliverables:**
  - `hybrid_heat_hpc.c`;
  - the hostfile;
  - the launch scripts for the symmetric and asymmetric runs;
  - a benchmark table that compares the halo (barrier) wait times of the P-core and E-core ranks (below).
- **Viva:**
  - `MPI_THREAD_FUNNELED` and how `MPI_Sendrecv` avoids deadlock are explained at the end.
  - The live core affinity demo uses `show_affinity.sh`, `taskset -cp` or `htop`.

## What the program does
It simulates a square metal plate of 4096 × 4096 cells for 500 time steps. In every step each cell becomes the average of its four neighbours, so the heat spreads out.

Two MPI ranks share the work by rows. Rank 0 runs on the **P-cores** (fast) and rank 1 on the **E-cores** (slow). Every step has two parts:
1. **Halo exchange.** The two ranks swap their border rows, because each one needs the other's edge row to update its own edge row. Only the main thread calls MPI (`MPI_THREAD_FUNNELED`).
2. **Compute.** Each rank updates its rows with OpenMP threads.

The two modes:
- **`--mode=symmetric`:** the rows are split 50 / 50, and the halo exchange uses `MPI_Sendrecv`.
- **`--mode=asymmetric`:** the rows are split 70 / 30 (change it with `--ratio=`). The halo exchange uses directed `MPI_Send` / `MPI_Recv`: rank 0 sends first, and rank 1 receives first.

**Correctness check.** The plate starts as a smooth "hill" of heat that is 0 on every edge. For this starting shape the exact answer is known: every step multiplies the hill by `cos(π/(N−1))`. The program compares its result with that and prints PASS or FAIL.

### The functions in hybrid_heat_hpc.c
- `cellIndex`: the position of cell (row, column) in the flat array.
- `startingTemperature`: the hill shape at the start.
- `rowsOfRankZero`: how many rows the P-core rank gets (50% or the ratio).
- `fillStartingGrid`: fills this rank's rows and its two halo rows.
- `listCoresOfMyThreads`: asks every OpenMP thread which core it runs on, to show the pinning.
- `exchangeHaloSymmetric`: the `MPI_Sendrecv` row swap.
- `exchangeHaloAsymmetric`: the ordered `MPI_Send` / `MPI_Recv` row swap.
- `updateGrid`: one time step with `#pragma omp parallel for`.
- `maximumError`: compares the result with the exact answer.
- `printRankLine`: prints each rank's times, rank 0 first.

**What I changed in the starter code**
- **A real starting temperature.** The starter grid was all zeros, so nothing happened.
- **A fixed outer edge.** The outer edge of the plate is never updated.
- **Directed Send/Recv** for the asymmetric mode.
- **Separate timers** for computing and for waiting in the halo exchange.
- **A pinning check.** The program prints the core each thread runs on.
- **Functions.** The long `main()` was split into the functions above.

## How to compile and run (Linux)
```
sudo apt update
sudo apt install build-essential openmpi-bin libopenmpi-dev hwloc
make
./find_cores.sh               # shows which CPU numbers are P-cores and E-cores
./run_symmetric.sh
./run_asymmetric.sh
```
**Which cores the ranks use.** The two scripts call `choose_cores.sh`, which decides like this:
1. If you give `P_CORES` and `E_CORES`, those are used. They must be on the **same line** as the script, for example:
   ```
   P_CORES=0-7 E_CORES=16-23 P_THREADS=8 E_THREADS=8 ./run_symmetric.sh
   ```
   (Typed on a line of their own, they are not passed to the script.)
2. Otherwise, on a hybrid Intel CPU, it uses the real P-cores and E-cores from `/sys/devices/cpu_core/cpus` and `/sys/devices/cpu_atom/cpus`.
3. Otherwise it splits the CPUs into two halves: the first half goes to rank 0 and the second half to rank 1.

Each rank gets one OpenMP thread per CPU, unless you set `P_THREADS` / `E_THREADS`. Before starting MPI, the script checks that the CPUs really exist. If they don't, it prints the CPUs you are allowed to use.

How the pinning works:
- `taskset -c <cores>` keeps a rank, and all its OpenMP threads, on those cores.
- `--bind-to none` stops `mpirun` from moving them.
- `--oversubscribe` lets `mpirun` start the 2 ranks even when Open MPI counts only one core. This happens, for example, on a cloud machine whose 2 CPUs are two hyper-threads of one core. Without it, `mpirun` stops with "All nodes which are allocated for this job are already filled".
- On Intel 12th–14th gen laptops, `cat /sys/devices/cpu_core/cpus` lists the P-cores and `cat /sys/devices/cpu_atom/cpus` lists the E-cores.
- To show the pinning live, run `htop` (turn on the CPU column), or `taskset -cp <pid>`.

**Finding the cores (topology inspection).**
```
./find_cores.sh
```
It prints `lscpu -e` (CPU number, core number, maximum frequency) and `hwloc-ls`.
- **P-cores** have the higher maximum frequency, and two CPU numbers per core (Hyper-Threading).
- **E-cores** have one CPU number per core.

On my 2-core VM it says there are no P-core / E-core groups (it is not a hybrid CPU), so I used CPU 0 and CPU 1.

**Showing the core affinity live.** While `run_symmetric.sh` or `run_asymmetric.sh` is running, run `./show_affinity.sh` in a second terminal (or use `htop` with the CPU column turned on). This is what it showed during my symmetric run:
```
=== MPI rank process 1290 ===
pid 1290's current affinity list: 0
THREAD CORE CPU%
  1290    0 92.6
  1293    0  0.0
  1295    0  0.0
=== MPI rank process 1291 ===
pid 1291's current affinity list: 1
THREAD CORE CPU%
  1291    1 92.8
  1292    1  0.0
  1294    1  0.0
```
- Rank 0 may only use CPU 0, and rank 1 may only use CPU 1.
- Every thread of each rank really runs on its own rank's CPU. (The two threads at 0% are MPI's helper threads.)

## Running on two machines (nodes or VMs)
1. Install the same Open MPI on both machines: `sudo apt install build-essential openmpi-bin libopenmpi-dev`.
2. Set up passwordless SSH from the machine where you start the run (do this once):
   ```
   ssh-keygen -t ed25519          (press Enter for every question)
   ssh-copy-id user@pnode
   ssh-copy-id user@enode
   ssh enode hostname              (must work without asking for a password)
   ```
3. Copy this folder to the **same path** on both machines, and run `make` on both.
4. Put the two machine names in `hosts.txt`: the P-core machine first, then the E-core machine.
5. Run `./run_two_nodes.sh symmetric` and `./run_two_nodes.sh asymmetric`. `--map-by node` puts rank 0 on the first machine and rank 1 on the second.

I tested `run_two_nodes.sh` on my single VM with a hostfile that lists `localhost slots=2`, so both ranks ran on the same machine. The run worked and passed the check.

## My benchmark
My test machine is a 2-core cloud VM without real E-cores. To make CPU 1 act like a slow E-core, I kept it busy with another program while the benchmark ran, so rank 1 only got about half of that core:
```
taskset -c 1 yes > /dev/null &
P_CORES=0 E_CORES=1 ./run_symmetric.sh
P_CORES=0 E_CORES=1 ./run_asymmetric.sh
kill %1
```
Settings: rank 0 on CPU 0, rank 1 on CPU 1, 1 thread each, N = 4096, 500 steps.
```
Rank 0 (P-cores): CPUs 0, 1 thread(s) | Rank 1 (E-cores): CPUs 1, 1 thread(s)
=== SYMMETRIC mode, N = 4096, 500 steps ===
[Rank 0] cores: 0 | threads: 1 | rows: 2048 (50%) | compute: 10.645 s | halo wait: 8.223 s
[Rank 1] cores: 1 | threads: 1 | rows: 2048 (50%) | compute: 18.847 s | halo wait: 0.035 s
Total execution time: 18.882 s
Check against exact answer: max error 2.1e-12 -> PASS
Rank 0 (P-cores): CPUs 0, 1 thread(s) | Rank 1 (E-cores): CPUs 1, 1 thread(s)
=== ASYMMETRIC mode, N = 4096, 500 steps ===
[Rank 0] cores: 0 | threads: 1 | rows: 2867 (70%) | compute: 13.057 s | halo wait: 0.572 s
[Rank 1] cores: 1 | threads: 1 | rows: 1229 (30%) | compute: 10.978 s | halo wait: 2.649 s
Total execution time: 13.630 s
Check against exact answer: max error 2.1e-12 -> PASS
```

| Mode | Rows P / E | Compute P / E (s) | Halo wait P / E (s) | Total (s) |
|---|---|---|---|---|
| Symmetric (`MPI_Sendrecv`) | 2048 / 2048 | 10.65 / 18.85 | **8.22** / 0.04 | 18.88 |
| Asymmetric 70/30 (`Send` / `Recv`) | 2867 / 1229 | 13.06 / 10.98 | **0.57** / 2.65 | **13.63** |

Both runs passed the exact-answer check. The asymmetric split was **1.39× faster (+38.5%)**, close to the +36% in the assignment's expected output.

**Why.**
- In the symmetric run the fast P-core rank finishes its half in 10.6 s, and then spends 8.2 s waiting for the slow rank at the halo exchanges.
- Giving the fast rank 70% of the rows makes both ranks finish their work at about the same time, so almost nobody waits.
- On a real hybrid laptop the numbers will be different, but the pattern stays the same.

**The split must match the speed difference.** In my `run_two_nodes.sh` test both ranks had equally fast cores. There the 70/30 split was the slower choice: rank 1 waited 8.0 s for rank 0, and the total was 14.4 s, compared with 12.1 s for a 50/50 split on the same cores. The 70/30 split only pays off when rank 1 really is slower.

## Viva talking points
- **`MPI_THREAD_FUNNELED`.**
  - Only the main thread makes MPI calls. The OpenMP threads only compute, and the halo exchange is outside the parallel loop.
  - This level is enough here, and it is cheaper than letting every thread call MPI.
- **How `MPI_Sendrecv` prevents deadlock.**
  - If both ranks first call a blocking `MPI_Send` with a large message, each waits for the other to post a receive.
  - Nobody does, so both wait forever. This circular wait is a deadlock.
  - `MPI_Sendrecv` gives MPI the send and the receive together, so it can do both at once.
  - In asymmetric mode the same problem is avoided by the **order** of the calls: rank 0 sends then receives, and rank 1 receives then sends.
- **Why the fast rank waits (the straggler effect).**
  - The halo exchange forces the ranks to stay in step, so the whole program runs at the speed of the slowest rank.
  - Load balancing (70/30) fixes that.
