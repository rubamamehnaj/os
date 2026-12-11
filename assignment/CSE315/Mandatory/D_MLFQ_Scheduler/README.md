# Problem D: Aging-Enabled Multilevel Feedback Queue (MLFQ) Simulator

## Files
- `mlfq.cpp`: the simulator (all the code, with comments above every function)
- `Makefile`: builds the program
- `sample_input.txt`: the 6 processes used in my test run
- `REPORT.pdf`: this report

## What the question asks, and where I did it
- **A 3-level MLFQ where processes move between queues.** `readyQueue[1..3]` hold the queues. Processes move down in `finishOrDemote` and move up in `applyAging`, both through `moveToQueue`.
- **Queue 1: Round Robin with q = 4 ms, and every new process enters Q1.** `addNewArrivals` puts new processes in Q1, and `QUANTUM_Q1` is used in `finishOrDemote`.
- **Queue 2: Round Robin with q = 8 ms, for processes that used up their Q1 quantum.** `QUANTUM_Q2`, in `finishOrDemote`.
- **Queue 3: Shortest Remaining Time First, for CPU-bound processes demoted from Q2.** `pickProcessToRun`.
- **Aging:** at every clock tick, the program tracks how long each ready process has waited in Q2 or Q3. After more than 25 ms without the CPU, the process moves up one level. This is done in `applyAging`, called every tick, using `waitingTimeInQueue` and `AGING_LIMIT`.
- **Key metrics: a Gantt chart, and a table with the waiting time, turnaround time and response time of every process.** `printGanttChart` and `printResultTable`.

## How to compile and run (Linux, g++)
```
make
./mlfq                      (type the input yourself)
./mlfq < sample_input.txt   (use my test input)
```
Input: first the number of processes, then the arrival time and burst time of each process (P1, P2, ...).

## The scheduler
- **Q1 (high priority):** Round Robin, quantum 4 ms. Every new process starts here.
- **Q2 (medium priority):** Round Robin, quantum 8 ms. A process that used its whole Q1 quantum moves down here.
- **Q3 (low priority):** Shortest Remaining Time First (SRTF). A process that used its whole Q2 quantum moves down here.
- A lower queue only runs when all higher queues are empty, so a new process in Q1 takes the CPU away from a Q2 or Q3 process.
- **Aging:** if a process waits in Q2 or Q3 for more than 25 ms without getting the CPU, it moves one queue up.

## How my program works
The simulation goes forward 1 ms at a time. In every millisecond `main()` calls five functions:
1. `addNewArrivals`: processes that arrive now are added to the back of Q1.
2. `pickProcessToRun`: takes the front of Q1. If Q1 is empty, the front of Q2. If both are empty, the process in Q3 with the shortest remaining time.
3. `runForOneTick`: the chosen process runs for 1 ms.
   - Its remaining time goes down and its used quantum goes up.
   - The first time it runs is saved (for the response time).
   - `addToGanttChart` adds the millisecond to the chart. It joins it to the last block if the same process was running.
4. `applyAging`: every process waiting in Q2 or Q3 has waited 1 ms more. If that is more than 25 ms, `moveToQueue` puts it one queue up.
5. `finishOrDemote`:
   - If the process has finished, its finish time is saved and it leaves its queue (`removeFromQueue`).
   - If it used its whole quantum, `moveToQueue` puts it one queue down.

At the end `printGanttChart` and `printResultTable` print the results:
- Turnaround = finish − arrival
- Waiting = turnaround − burst
- Response = first run − arrival

## My test run (`./mlfq < sample_input.txt`)
Input: P1 (0, 15), P2 (2, 31), P3 (5, 10), P4 (25, 24), P5 (30, 10), P6 (32, 2), written as (arrival, burst).
```
t=38: aging - P3 waited more than 25 ms in Q2, moved up to Q1
t=46: aging - P1 waited more than 25 ms in Q3, moved up to Q2
t=64: aging - P2 waited more than 25 ms in Q3, moved up to Q2

Gantt chart:
| P1(Q1) | P2(Q1) | P3(Q1) | P1(Q2) | P2(Q2) | P4(Q1) | P2(Q2) | P5(Q1) | P6(Q1) | P2(Q2) |
0        4        8        12       20       25       29       30       34       36       38

| P3(Q1) | P4(Q2) | P5(Q2) | P3(Q2) | P1(Q2) | P4(Q3) | P2(Q2) | P4(Q3) | P2(Q3) |
38       42       50       56       58       61       64       72       81       92

Process  Arrival  Burst  Finish  Turnaround  Waiting  Response
P1             0     15      61          61       46         0
P2             2     31      92          90       59         2
P3             5     10      58          53       43         3
P4            25     24      81          56       32         0
P5            30     10      56          26       16         0
P6            32      2      36           4        2         2
Average                              48.33    33.00      1.17
```

## What happens in this run
I chose the input so that every rule of the scheduler can be seen at least once:
- **Demotion Q1 → Q2.** P1, P2 and P3 each run 4 ms in Q1 (0–12), use their whole quantum and move down to Q2.
- **Demotion Q2 → Q3.** P1 runs 8 ms in Q2 (12–20), uses its whole quantum and moves down to Q3.
- **Preemption.**
  - P2 is running in Q2 when P4 arrives in Q1 at t=25. P4 takes the CPU at once.
  - P2 continues at t=29 with the rest of its quantum, and is preempted again at t=30 by P5.
  - P2 finishes its 8 ms quantum at 36–38 and moves down to Q3.
- **Short jobs finish fast.** P6 only needs 2 ms. It arrives at t=32 and finishes at t=36 while still in Q1.
- **Aging in Q2.** P3 has been waiting in Q2 since t=12. At t=38 it has waited more than 25 ms, so it moves up to Q1 and runs at 38–42.
- **Aging in Q3.**
  - P1 has been waiting in Q3 since t=20; at t=46 it moves up to Q2 (it finishes there at 58–61).
  - P2 has been waiting in Q3 since t=38; at t=64 it moves up to Q2.
- **SRTF in Q3.**
  - At t=61 only Q3 has processes: P4 needs 12 ms more and P2 needs 19 ms, so P4 runs first.
  - At t=72 P4 needs 9 ms and P2 needs 11 ms, so P4 runs again and finishes at 81.
  - Then P2 finishes at 92.

## Viva talking points
- **Why an MLFQ needs aging.** Without aging, a long process in Q3 could wait forever while new processes keep arriving in Q1. This is called starvation. Aging gives it a higher priority after 25 ms of waiting.
- **Why Q1 has the smallest quantum.**
  - Short and interactive processes finish in Q1 quickly, so they get a good response time (P6 here).
  - Long CPU-heavy processes use up their quantum and sink to the lower queues.
- **What happens to a preempted process.** It stays at the front of its queue and keeps the part of its quantum it has already used. That is why P2 runs in Q2 at 20–25, 29–30 and 36–38: 5 + 1 + 2 = 8 ms in total.
- **Why the simulation steps 1 ms at a time.**
  - Arrivals, preemption and aging can happen at any millisecond.
  - Checking every millisecond makes the code simple and makes sure nothing is missed.
