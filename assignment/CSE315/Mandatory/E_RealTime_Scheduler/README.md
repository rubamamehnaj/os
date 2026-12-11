# Problem E: Real-Time Periodic & Aperiodic Task Scheduler (RM / EDF + Polling Server)

## Files
- `rt_scheduler.cpp`: the scheduler (all the code, with comments above every function)
- `Makefile`: builds the program
- `sample_rm.txt`, `sample_edf.txt`: my main test input, run with RM and with EDF
- `sample_deadline_rm.txt`, `sample_deadline_edf.txt`: a second test where a deadline is shorter than the period
- `REPORT.pdf`: this report

## What the question asks, and where I did it
- **A real-time scheduler and schedulability analyzer that can switch between static and dynamic priorities, with periodic hard real-time tasks and aperiodic jobs.** The algorithm is chosen in the input (1 = RM, 2 = EDF), and `simulate` runs the schedule.
- **Rate Monotonic: a shorter period gives a higher priority.** `hasHigherPriority` compares `period`.
- **EDF: the ready job closest to its absolute deadline (arrival + Di) runs first.** Every task has its own deadline D. `releasePeriodicJobs` sets `absoluteDeadline = arrival + D`, and `hasHigherPriority` compares these deadlines.
- **The schedulability test, done before the simulation, over one hyperperiod (the LCM of the periods).**
  - It computes U = Σ Ci/Ti and checks it against the Liu & Layland RM bound n(2^(1/n) − 1) and the EDF bound U ≤ 1 (`printSchedulabilityTest`).
  - The hyperperiod comes from `calculateHyperperiod`, which uses `greatestCommonDivisor` and `leastCommonMultiple`.
- **Enhancement, the polling server (Ts = 10, Cs = 2) for randomly arriving aperiodic jobs.**
  - `createAperiodicJobs`, `refillServerBudget`, `addArrivedAperiodicJobs`, `serverBeatsTask`, `chooseWhoRuns` and `runOneTimeUnit`.
  - If no aperiodic job is waiting when the server is scheduled, it suspends at once and gives up its budget until its next period (`chooseWhoRuns`).
- **Verification output: every context switch, server invocation and deadline miss, with its exact time.** The `t=...` lines printed by `simulate`, `chooseWhoRuns` and `checkDeadlineMisses`.

## How to compile and run (Linux, g++)
```
make
./rt_scheduler                    (type the input yourself)
./rt_scheduler < sample_rm.txt    (my test with Rate Monotonic)
./rt_scheduler < sample_edf.txt   (the same tasks with EDF)
./rt_scheduler < sample_deadline_rm.txt    (second test, D < T, with RM)
./rt_scheduler < sample_deadline_edf.txt   (second test, D < T, with EDF)
```
Input:
- the number of periodic tasks;
- the execution time C, the period T and the relative deadline D of each task. D must be from 1 to T; if you are not sure, use D = T, which means the deadline is the end of the period;
- the algorithm: 1 = Rate Monotonic, 2 = Earliest Deadline First.

A job of a task arrives at 0, T, 2T, ... and must be finished by its absolute deadline, which is its arrival time + D.

## How my program works
1. **`readInput`** reads the tasks (C, T, D) and the algorithm.
2. **`printSchedulabilityTest`** computes U = Σ C/T and compares it with the bounds.
   - The polling server is counted as one more task with C = 2 and T = 10, because it also uses the CPU.
   - RM uses the Liu & Layland bound n(2^(1/n) − 1); EDF uses U ≤ 1.
   - Both tests are for D = T. If a task has D < T, the program prints a note that the tests are only a guide, and the simulation shows the real result.
3. **`calculateHyperperiod`** finds the LCM of all periods (using `greatestCommonDivisor` and `leastCommonMultiple`).
4. **`createAperiodicJobs`** makes 3 aperiodic jobs.
   - Each gets a random arrival time and needs 1 to 3 time units.
   - I use `mt19937` with a fixed seed (7), so every run (on any computer) gives the same jobs.
5. **`simulate`** runs one hyperperiod, one time unit at a time:
   - `checkDeadlineMisses`: a job whose deadline is now but still has work left → **DEADLINE MISS** in the log.
   - `releasePeriodicJobs`: every T time units a task releases a new job, with absolute deadline = arrival + D.
   - `refillServerBudget`: at t = 0, 10, 20, ... the server gets a full budget of 2.
   - `addArrivedAperiodicJobs`: arriving aperiodic jobs wait in the server's queue (first come, first served).
   - `chooseWhoRuns`:
     - `pickPeriodicTask` finds the best periodic job, using `hasHigherPriority`. RM picks the shorter period; EDF picks the earlier deadline.
     - `serverBeatsTask` decides if the server goes first. The server is compared like a task with T = 10, and it can only run while it has budget.
     - When the server is chosen, the program logs a **server invocation**.
     - If no aperiodic job is waiting, the server **suspends** and loses its budget until its next period. This is the polling server rule.
   - A **context switch** is logged whenever what runs is different from the last time unit.
   - `runOneTimeUnit` runs the task, or the server's first job, for 1 time unit.
6. **`printSummary`** prints the number of deadline misses and the aperiodic jobs served.

## My main test
Two periodic tasks, T1 (C = 3, T = 8, D = 8) and T2 (C = 8, T = 20, D = 20), plus the polling server:
```
Schedulability test (the polling server counts as a task with C = 2, T = 10):
  U = 3/8 + 8/20 + 2/10 = 0.975
  RM bound for n = 3: 3 * (2^(1/3) - 1) = 0.780 -> U > bound, RM is NOT guaranteed (the simulation shows what happens)
  EDF bound: U <= 1, EDF meets all deadlines
  Hyperperiod = LCM of all periods (Ts = 10 included) = 40

Aperiodic jobs (random, seed 7):
  A1 arrives at t=1 and needs 3 unit(s)
  A2 arrives at t=3 and needs 1 unit(s)
  A3 arrives at t=15 and needs 2 unit(s)
```

### Rate Monotonic (`sample_rm.txt`)
```
t=0: context switch idle -> T1
t=1: aperiodic job A1 arrives (needs 3 unit(s))
t=3: aperiodic job A2 arrives (needs 1 unit(s))
t=3: server invoked (budget 2, 2 aperiodic job(s) waiting)
t=3: context switch T1 -> Server(A1)
t=5: context switch Server(A1) -> T2
t=8: context switch T2 -> T1
t=11: server invoked (budget 2, 2 aperiodic job(s) waiting)
t=11: context switch T1 -> Server(A1)
t=12: server finished A1 (it arrived at t=1)
t=12: context switch Server(A1) -> Server(A2)
t=13: server finished A2 (it arrived at t=3)
t=13: context switch Server(A2) -> T2
t=15: aperiodic job A3 arrives (needs 2 unit(s))
t=16: context switch T2 -> T1
t=19: context switch T1 -> T2
t=20: DEADLINE MISS - T2 still needed 1 unit(s)
t=20: server invoked (budget 2, 1 aperiodic job(s) waiting)
t=20: context switch T2 -> Server(A3)
t=22: server finished A3 (it arrived at t=15)
t=22: context switch Server(A3) -> T2
t=24: context switch T2 -> T1
t=27: context switch T1 -> T2
t=30: server invoked (budget 2, 0 aperiodic job(s) waiting)
t=30: no aperiodic job waiting -> server suspends until t=40
t=32: context switch T2 -> T1
t=35: context switch T1 -> T2
t=36: context switch T2 -> idle

End of the hyperperiod (t=40)
Deadline misses: 1
Aperiodic jobs finished: 3 of 3
```

### Earliest Deadline First (`sample_edf.txt`)
```
t=0: context switch idle -> T1
t=1: aperiodic job A1 arrives (needs 3 unit(s))
t=3: aperiodic job A2 arrives (needs 1 unit(s))
t=3: server invoked (budget 2, 2 aperiodic job(s) waiting)
t=3: context switch T1 -> Server(A1)
t=5: context switch Server(A1) -> T2
t=8: context switch T2 -> T1
t=11: server invoked (budget 2, 2 aperiodic job(s) waiting)
t=11: context switch T1 -> Server(A1)
t=12: server finished A1 (it arrived at t=1)
t=12: context switch Server(A1) -> Server(A2)
t=13: server finished A2 (it arrived at t=3)
t=13: context switch Server(A2) -> T2
t=15: aperiodic job A3 arrives (needs 2 unit(s))
t=18: context switch T2 -> T1
t=21: server invoked (budget 2, 1 aperiodic job(s) waiting)
t=21: context switch T1 -> Server(A3)
t=23: server finished A3 (it arrived at t=15)
t=23: context switch Server(A3) -> T2
t=24: context switch T2 -> T1
t=27: context switch T1 -> T2
t=30: server invoked (budget 2, 0 aperiodic job(s) waiting)
t=30: no aperiodic job waiting -> server suspends until t=40
t=32: context switch T2 -> T1
t=35: context switch T1 -> T2
t=37: context switch T2 -> idle

End of the hyperperiod (t=40)
Deadline misses: 0
Aperiodic jobs finished: 3 of 3
```

## What the results show
- **The server budget.**
  - At t=3 the server is invoked with A1 and A2 waiting. It runs A1 for its 2 units (3–5), and then its budget is empty.
  - A1 has to wait for the next period. At t=11 the server finishes A1 and then runs A2.
- **The polling rule.** At t=30 the server is invoked but no aperiodic job is waiting, so it suspends at once and gives up its budget until t=40.
- **RM misses a deadline, EDF does not.**
  - U = 0.975 is above the RM bound (0.780), so RM is not guaranteed.
  - In 0–20 the T2 job needs 8 units. But T1 (the highest RM priority, because its period 8 is the shortest) takes 9 units and the server takes 4.
  - At t=16 T1's new job takes the CPU from T2, even though T2's deadline (20) is closer than T1's (24). T2 misses its deadline at t=20 with 1 unit left.
  - With EDF, at t=16 T2 has the earlier deadline (20 < 24), so it keeps running, finishes at t=18, and then T1 runs 18–21 and still meets its deadline of 24.
  - U ≤ 1, so EDF meets every deadline, as the test said.

## Second test: a deadline shorter than the period (D < T)
This test shows that EDF really uses arrival + D. The tasks are T1 (C = 2, T = 5, D = 5) and T2 (C = 2, T = 10, **D = 3**). Here are the first lines of each run:
```
  Note: some tasks have D < T. These two tests assume D = T, so here they are
        only a guide. The simulation below shows the real result.

Simulation with Rate Monotonic (RM):            (./rt_scheduler < sample_deadline_rm.txt)
t=0: context switch idle -> T1
t=1: aperiodic job A1 arrives (needs 3 unit(s))
t=2: server invoked (budget 2, 1 aperiodic job(s) waiting)
t=2: context switch T1 -> Server(A1)
t=3: DEADLINE MISS - T2 still needed 2 unit(s)
...
Deadline misses: 1

Simulation with Earliest Deadline First (EDF):  (./rt_scheduler < sample_deadline_edf.txt)
t=0: context switch idle -> T2
t=1: aperiodic job A1 arrives (needs 3 unit(s))
t=2: context switch T2 -> T1
...
Deadline misses: 0
```
- **RM** looks only at the periods. T1 (period 5) goes first, then the server (period 10, which wins ties), so T2 is not finished by its deadline at t = 3.
- **EDF** sees that T2's deadline (0 + 3 = 3) is earlier than T1's (0 + 5 = 5), so it runs T2 first, and both tasks meet their deadlines.
- In this short test (hyperperiod 10) the server's 2 units are not enough for the aperiodic jobs, so they are not finished by t = 10. That is the price of the polling server's small budget.

## Viva talking points
- **RM vs EDF.** RM gives each task a fixed priority from its period. EDF looks at the deadlines of the current jobs at every moment, so a task's priority can change from job to job.
- **The Liu & Layland bound is "sufficient, not necessary".** If U is below the bound, RM is sure to work. If U is above it, RM may or may not work, so we have to simulate. For EDF, U ≤ 1 is both necessary and sufficient.
- **Why the server is counted in U.** The server can use up to 2 units of CPU every 10 units, just like a periodic task with C = 2 and T = 10.
- **Why one hyperperiod is enough.** All tasks start together at t = 0 and start together again at the LCM of their periods, so after that the same pattern repeats. Because D ≤ T, every deadline of a job in the hyperperiod is also inside it.
- **Why D ≤ T.** Then a job is always finished (or dropped as a miss) before the next job of the same task arrives, so each task has at most one job at a time.
- **Polling server vs other servers.** A polling server throws away its budget when it finds no waiting job. A job that arrives just after that has to wait until the next period. That is the price of its simple rule (a deferrable server would keep the budget).
