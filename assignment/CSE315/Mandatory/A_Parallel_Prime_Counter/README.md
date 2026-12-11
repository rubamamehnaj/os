# Problem A: Parallel Prime Number Counter

## Files
- `prime_counter.c`: the program (all the code, with comments above every function)
- `Makefile`: builds the program
- `REPORT.pdf`: this report

## What the question asks, and where I did it
- **Core task:** each child gets `[start, end]` from the parent through a pipe, counts the primes, and pipes the count back. This is done in `runWorker`, `sendTask` and `collectResults`.
- **Dynamic workers:** the user enters N and W, and the parent forks exactly W children (`main` and `startWorkers`).
- **Error reporting:** a child that gets an invalid range (`start > end` or `start < 0`) writes `-1`, and the parent prints an ERROR line (`runWorker` and `collectResults`).
- **Enhancement, the dynamic master-worker load balancer:** mode 2 hands out batches of 500 numbers, and whichever child finishes first gets the next batch, until N is used up (`giveFirstBatches`, `giveNextBatch`, `collectResults`).
- **Showing the load imbalance:** at the end the program prints how much work each child did (`printWorkerSummary`). This makes the imbalance of equal ranges, and the effect of the enhancement, visible.

## How to compile and run (Linux)
```
make
./prime_counter
```
The program asks for three things:
- the upper limit N;
- the number of worker processes W;
- the mode: 1 = equal ranges, 2 = dynamic batches of 500.

## How my program works
The parent process makes:
- one **task pipe** for every child (parent → child), and
- one **result pipe** that all the children share (children → parent).

Then it creates exactly W children with `fork()`.

Each child waits for a range `[start, end]` on its task pipe and counts the primes in it. It writes the count, and how long the counting took, into the result pipe. If the range is invalid (`start > end` or `start < 0`), the child writes `-1` instead, and the parent prints an ERROR line.

- **Mode 1 (equal ranges):** the parent cuts 1..N into W equal parts. The last child also gets the numbers that are left over (for example N = 10, W = 3 gives 1–3, 4–6 and 7–10).
- **Mode 2 (dynamic batches, the enhancement):**
  - At the start the parent gives every child one batch of 500 numbers.
  - When a child sends back an answer, the parent gives that child the next batch.
  - All the children write into the same pipe, so the first answer the parent reads always comes from the child that finished first.
  - This goes on until all the numbers up to N have been given out.

At the end the parent closes the task pipes. The `read()` of every child then returns 0, so the child exits. The parent waits for all the children with `waitpid()`, so no zombie processes are left. Then it prints the total, the time, and a table of how much work each child did.

### The functions in prime_counter.c
- `currentTimeInSeconds`: reads the clock, for the timing.
- `isPrime`: checks one number by trial division up to its square root.
- `countPrimesInRange`: counts the primes from start to end.
- `runWorker`: the code of a child. It reads tasks, counts, and writes the answers.
- `createPipes`: makes all the pipes before `fork()`.
- `closePipeEndsNotUsedByWorker` and `closePipeEndsNotUsedByParent`: close the pipe ends that a process does not use.
- `startWorkers`: forks the W children.
- `sendTask`: writes one `[start, end]` message into a child's task pipe.
- `giveEqualRanges`: sends out the work in mode 1.
- `giveNextBatch` and `giveFirstBatches`: send out the work in mode 2.
- `collectResults`: reads the answers, adds up the counts, prints errors, notes each child's work, and gives out new batches in mode 2.
- `stopWorkers`: closes the task pipes and waits for the children.
- `printWorkerSummary`: prints how much work each child did.

## My results
I tested the counts against the known values: 9,592 primes up to 100,000; 78,498 up to 1,000,000; and 664,579 up to 10,000,000. All were correct in both modes.

Timing with N = 10,000,000 and W = 2 on a 2-core Linux virtual machine. One run of each mode:
```
Mode 1 (equal ranges)
Primes up to 10000000: 664579
Time: 3.888 s

Worker  Tasks  Numbers checked  Busy time
     0      1          5000000    2.305 s
     1      1          5000000    3.886 s

Mode 2 (dynamic batches)
Primes up to 10000000: 664579
Time: 3.357 s

Worker  Tasks  Numbers checked  Busy time
     0  10017          5008500    3.243 s
     1   9983          4991500    3.128 s
```
I ran each mode 3 times:
```
mode 1 (equal ranges):     3.888 s   3.912 s   3.949 s
mode 2 (dynamic batches):  3.357 s   3.452 s   3.379 s
```
The dynamic batches were about **13% faster**. The worker table shows why:
- **Mode 1:** both children check 5,000,000 numbers, but child 1 has the big numbers (5,000,001 to 10,000,000). Big numbers take longer to test, so child 1 is busy for 3.9 s while child 0 is done after 2.3 s and then does nothing. That is the load imbalance.
- **Mode 2:** each child answered about 10,000 batches, and both were busy for about 3.2 s, so neither waited. Batches of big numbers take longer, so a child that gets them simply comes back less often.

**Error case.** With N = 3 and W = 5 in mode 1, N / W = 0, so four children get the invalid range `[1, 0]`:
```
ERROR: worker 1 received an invalid range [1, 0]
ERROR: worker 3 received an invalid range [1, 0]
ERROR: worker 0 received an invalid range [1, 0]
ERROR: worker 2 received an invalid range [1, 0]
Primes up to 3: 2
Time: 0.001 s
The result is incomplete: 4 worker(s) reported an error.

Worker  Tasks  Numbers checked  Busy time
     0      0                0    0.000 s
     1      0                0    0.000 s
     2      0                0    0.000 s
     3      0                0    0.000 s
     4      1                3    0.000 s
```
The order of the ERROR lines changes from run to run, because it depends on which child answers first.

## Viva talking points
- **Why every process closes the pipe ends it does not use.**
  - A pipe only gives end-of-file (`read()` returns 0) when every write end is closed.
  - If a child kept a copy of a task pipe's write end, it would never see end-of-file and would never exit.
- **Why answers from different children never get mixed up in the shared result pipe.** A `write()` of up to `PIPE_BUF` bytes (4096 on Linux) arrives in one piece, and one Result message is only 40 bytes.
- **Why `fflush(stdout)` comes before `fork()`.** Text still in the parent's output buffer would be copied into every child and printed again.
- **Why trial division only goes up to √n.** If n has a divisor bigger than √n, it also has a matching divisor smaller than √n.
- **Why mode 2 is faster.** Testing big numbers takes longer, so equal ranges are not equal work. Small batches balance the load automatically: the worker table shows equal busy times.
