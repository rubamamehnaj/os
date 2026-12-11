/*
 * ============================================================================
 *  Course      : CSC413 / CSE315 - Design of Operating System
 *  Assignment  : Programming Assignment - Autumn 2026 (Mandatory Section)
 *  Problem     : A. Parallel Prime Number Counter
 * ============================================================================
 *
 *  What the program does:
 *  The parent process asks the user for the upper limit N and the number of
 *  worker processes W, and then creates exactly W child processes with fork().
 *  The parent sends each child a range [start, end] through a pipe. The child
 *  counts the prime numbers in that range and sends the count back to the
 *  parent through another pipe. The parent adds up all the counts.
 *
 *  The user can choose how the work is given out:
 *    Mode 1 - Equal ranges: 1..N is cut into W equal parts, one part per child.
 *    Mode 2 - Dynamic batches (the enhancement): the parent gives out small
 *             batches of 500 numbers. Whichever child finishes first gets the
 *             next batch, until all the numbers up to N are given out.
 *
 *  Error reporting: if a child receives an invalid range (start > end or
 *  start < 0), it sends back -1 and the parent prints an error message.
 *
 *  How to compile : make     (or: gcc -O2 -Wall -o prime_counter prime_counter.c)
 *  How to run     : ./prime_counter
 * ============================================================================
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>        /* fork, pipe, read, write, close */
#include <sys/wait.h>      /* waitpid */
#include <time.h>          /* clock_gettime */

#define MAX_WORKERS 64     /* the most worker processes the user may ask for */
#define BATCH_SIZE 500     /* how many numbers are in one batch in mode 2 */

#define MODE_EQUAL_RANGES 1
#define MODE_DYNAMIC_BATCHES 2

/* The message the parent sends to a child: "count the primes from start to end". */
struct Task {
    long start;
    long end;
};

/* The message a child sends back to the parent. */
struct Result {
    int workerNumber;      /* which child sent this answer (0 to W-1) */
    long start;            /* the range the child worked on */
    long end;
    long primeCount;       /* how many primes it found, or -1 if the range was invalid */
    double secondsBusy;    /* how long the child needed to count this range */
};

/*
 * The pipes are global, so every function below can use them.
 *   taskPipe[k] : parent -> child k   (every child has its own task pipe)
 *   resultPipe  : children -> parent (one pipe that all the children share)
 * For every pipe, index [0] is the read end and index [1] is the write end.
 * workerPid[k] is the process ID of child k (the parent needs it for waitpid).
 */
int taskPipe[MAX_WORKERS][2];
int resultPipe[2];
pid_t workerPid[MAX_WORKERS];

/*
 * How much work each child did (filled in by the parent from the answers).
 * Printed at the end, so we can SEE the load balance: with equal ranges the
 * child with the big numbers is busy much longer than the others; with dynamic
 * batches all the children are busy for about the same time.
 */
int workerTasksDone[MAX_WORKERS];
long workerNumbersChecked[MAX_WORKERS];
double workerBusySeconds[MAX_WORKERS];


/*
 * currentTimeInSeconds
 * --------------------
 * Returns the current time in seconds, read from CLOCK_MONOTONIC (a clock that
 * only goes forward, even if the computer's date is changed). We call it at the
 * start and at the end of something and subtract, to measure how long it took.
 */
double currentTimeInSeconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec + now.tv_nsec / 1e9;
}


/*
 * isPrime
 * -------
 * Returns 1 if "number" is a prime number and 0 if it is not.
 * Numbers smaller than 2 are not prime. For the other numbers we try every
 * divisor from 2 up to the square root of the number (divisor * divisor <= number).
 * We can stop at the square root: if the number had a divisor bigger than its
 * square root, it would also have a matching divisor smaller than the square
 * root, and we would already have found that one.
 */
int isPrime(long number)
{
    if (number < 2)
        return 0;
    for (long divisor = 2; divisor * divisor <= number; divisor++) {
        if (number % divisor == 0)
            return 0;
    }
    return 1;
}


/*
 * countPrimesInRange
 * ------------------
 * Counts how many prime numbers there are from "start" to "end" (both included)
 * by checking every number of the range with isPrime(). This is the real work
 * that every child process does.
 */
long countPrimesInRange(long start, long end)
{
    long primeCount = 0;
    for (long number = start; number <= end; number++) {
        if (isPrime(number))
            primeCount++;
    }
    return primeCount;
}


/*
 * runWorker
 * ---------
 * This is the code of one child process (child number "workerNumber").
 * The child keeps reading tasks from its own task pipe. For every task it:
 *   1. checks that the range is valid (start <= end and start >= 0),
 *   2. counts the primes in the range, or uses -1 if the range is invalid,
 *   3. writes a Result message into the shared result pipe. The message also
 *      says how long the counting took, so the parent can show the load balance.
 * read() returns 0 when the parent closes its end of the task pipe. That means
 * there is no more work, so the child exits.
 * A Result message (40 bytes) is much smaller than PIPE_BUF (4096 bytes on Linux),
 * so each write() into the shared pipe arrives in one piece. Because of that the
 * answers of different children can never get mixed together.
 */
void runWorker(int workerNumber)
{
    struct Task task;
    while (read(taskPipe[workerNumber][0], &task, sizeof(task)) == sizeof(task)) {
        struct Result result;
        result.workerNumber = workerNumber;
        result.start = task.start;
        result.end = task.end;

        double countingStart = currentTimeInSeconds();
        if (task.start > task.end || task.start < 0)
            result.primeCount = -1;                       /* invalid range: report an error */
        else
            result.primeCount = countPrimesInRange(task.start, task.end);
        result.secondsBusy = currentTimeInSeconds() - countingStart;

        if (write(resultPipe[1], &result, sizeof(result)) != sizeof(result))
            exit(1);
    }
    exit(0);
}


/*
 * createPipes
 * -----------
 * Creates one task pipe for every worker and the one shared result pipe.
 * This has to be done BEFORE fork(), because a child process only gets copies
 * of the pipes that already exist when it is created.
 * Returns 0 if everything worked and -1 if a pipe could not be created.
 */
int createPipes(int numberOfWorkers)
{
    if (pipe(resultPipe) == -1)
        return -1;
    for (int worker = 0; worker < numberOfWorkers; worker++) {
        if (pipe(taskPipe[worker]) == -1)
            return -1;
    }
    return 0;
}


/*
 * closePipeEndsNotUsedByWorker
 * ----------------------------
 * After fork() the child has a copy of EVERY pipe end. Child number
 * "workerNumber" only needs two of them:
 *   - the read end of its own task pipe (to receive tasks), and
 *   - the write end of the result pipe (to send answers).
 * All the other ends are closed. This is important: a pipe only reports
 * end-of-file (read() returns 0) when EVERY write end of it is closed. If a
 * child kept a write end of a task pipe open, read() on that pipe would never
 * return 0 and the child would wait forever instead of exiting.
 */
void closePipeEndsNotUsedByWorker(int workerNumber, int numberOfWorkers)
{
    for (int worker = 0; worker < numberOfWorkers; worker++) {
        close(taskPipe[worker][1]);              /* only the parent writes tasks */
        if (worker != workerNumber)
            close(taskPipe[worker][0]);          /* the task pipes of the other children */
    }
    close(resultPipe[0]);                        /* only the parent reads the results */
}


/*
 * closePipeEndsNotUsedByParent
 * ----------------------------
 * The parent only WRITES into the task pipes and only READS from the result
 * pipe, so it closes the other ends after all the children are created.
 * Closing its own copy of the result pipe's write end also means that, if all
 * the children died, read() on the result pipe would return 0 instead of
 * blocking forever.
 */
void closePipeEndsNotUsedByParent(int numberOfWorkers)
{
    for (int worker = 0; worker < numberOfWorkers; worker++)
        close(taskPipe[worker][0]);
    close(resultPipe[1]);
}


/*
 * startWorkers
 * ------------
 * Creates exactly "numberOfWorkers" child processes with fork().
 * fork() returns 0 inside the new child and the child's PID inside the parent.
 * The child closes the pipe ends it does not need and then runs runWorker(),
 * which never returns (it ends with exit()), so the child never runs the rest
 * of main().
 * fflush(stdout) is called first. Otherwise text that is still waiting in the
 * parent's output buffer would be copied into every child and printed again.
 * Returns 0 if everything worked and -1 if fork() failed.
 */
int startWorkers(int numberOfWorkers)
{
    fflush(stdout);
    for (int worker = 0; worker < numberOfWorkers; worker++) {
        workerPid[worker] = fork();
        if (workerPid[worker] == -1)
            return -1;
        if (workerPid[worker] == 0) {                     /* we are inside the child */
            closePipeEndsNotUsedByWorker(worker, numberOfWorkers);
            runWorker(worker);                            /* never returns */
        }
    }
    closePipeEndsNotUsedByParent(numberOfWorkers);
    return 0;
}


/*
 * sendTask
 * --------
 * Writes one Task message [start, end] into the task pipe of the given child.
 */
void sendTask(int workerNumber, long start, long end)
{
    struct Task task;
    task.start = start;
    task.end = end;
    if (write(taskPipe[workerNumber][1], &task, sizeof(task)) != sizeof(task))
        perror("write");
}


/*
 * giveEqualRanges   (mode 1)
 * ---------------
 * Splits 1..N into W ranges of N / W numbers each and sends one range to each
 * child. N / W is rounded down, so the LAST child also gets the numbers that
 * are left over. Example: N = 10, W = 3 gives 1-3, 4-6 and 7-10.
 * Returns the number of tasks that were sent (always W).
 * Note: if W is bigger than N, then N / W = 0 and the first children get an
 * empty range like [1, 0]. That is an invalid range (start > end), and it is an
 * easy way to test the error reporting (the -1 answer).
 */
int giveEqualRanges(long upperLimit, int numberOfWorkers)
{
    long rangeSize = upperLimit / numberOfWorkers;
    for (int worker = 0; worker < numberOfWorkers; worker++) {
        long start = worker * rangeSize + 1;
        long end = (worker + 1) * rangeSize;
        if (worker == numberOfWorkers - 1)
            end = upperLimit;                             /* the last child takes the leftover numbers */
        sendTask(worker, start, end);
    }
    return numberOfWorkers;
}


/*
 * giveNextBatch   (mode 2)
 * -------------
 * Sends the next batch of (up to) 500 numbers to the given child.
 * "nextNumber" points to the first number that has not been given to anyone
 * yet. After the batch is sent, it is moved forward to the number after the
 * batch. The last batch can be smaller than 500, so that it stops exactly at N.
 * Returns 1 if a batch was sent and 0 if all the numbers were already given out.
 */
int giveNextBatch(int workerNumber, long *nextNumber, long upperLimit)
{
    if (*nextNumber > upperLimit)
        return 0;

    long batchStart = *nextNumber;
    long batchEnd = batchStart + BATCH_SIZE - 1;
    if (batchEnd > upperLimit)
        batchEnd = upperLimit;

    sendTask(workerNumber, batchStart, batchEnd);
    *nextNumber = batchEnd + 1;
    return 1;
}


/*
 * giveFirstBatches   (mode 2)
 * ----------------
 * At the start every child gets one batch, so that all of them can begin
 * working at the same time. After that, a child only gets a new batch when it
 * sends back an answer (see collectResults).
 * Returns the number of batches that were sent.
 */
int giveFirstBatches(int numberOfWorkers, long *nextNumber, long upperLimit)
{
    int batchesSent = 0;
    for (int worker = 0; worker < numberOfWorkers; worker++)
        batchesSent += giveNextBatch(worker, nextNumber, upperLimit);
    return batchesSent;
}


/*
 * collectResults
 * --------------
 * Reads the answers of the children from the shared result pipe and adds up the
 * prime counts. "tasksNotAnswered" is the number of tasks that were sent but have
 * no answer yet. We keep reading until it becomes 0.
 *   - If an answer is -1, the child received an invalid range: we print an error
 *     and add one to *errorCount.
 *   - Otherwise we add the count to the total, and note how much work the child
 *     did (for the summary at the end).
 *   - In mode 2 the child that just answered is free, so it gets the next batch
 *     straight away. All the children write into the same pipe, so the first
 *     answer we read comes from the child that finished first. This is how
 *     "whichever child finishes first gets the next batch" works.
 * Returns the total number of primes found.
 */
long collectResults(int mode, int tasksNotAnswered, long *nextNumber, long upperLimit, int *errorCount)
{
    long totalPrimes = 0;
    while (tasksNotAnswered > 0) {
        struct Result result;
        if (read(resultPipe[0], &result, sizeof(result)) != sizeof(result))
            break;                                        /* all the children are gone */
        tasksNotAnswered--;

        if (result.primeCount == -1) {
            printf("ERROR: worker %d received an invalid range [%ld, %ld]\n",
                   result.workerNumber, result.start, result.end);
            (*errorCount)++;
        } else {
            totalPrimes += result.primeCount;
            workerTasksDone[result.workerNumber]++;
            workerNumbersChecked[result.workerNumber] += result.end - result.start + 1;
            workerBusySeconds[result.workerNumber] += result.secondsBusy;
        }

        if (mode == MODE_DYNAMIC_BATCHES)
            tasksNotAnswered += giveNextBatch(result.workerNumber, nextNumber, upperLimit);
    }
    return totalPrimes;
}


/*
 * stopWorkers
 * -----------
 * There is no more work, so the parent closes the write ends of all the task
 * pipes. The read() of every child then returns 0 and the child exits.
 * waitpid() waits until each child has really finished, so no zombie processes
 * are left behind.
 */
void stopWorkers(int numberOfWorkers)
{
    for (int worker = 0; worker < numberOfWorkers; worker++)
        close(taskPipe[worker][1]);
    for (int worker = 0; worker < numberOfWorkers; worker++)
        waitpid(workerPid[worker], NULL, 0);
}


/*
 * printWorkerSummary
 * ------------------
 * Prints how much work every child did: how many tasks it answered, how many
 * numbers it checked, and how long it was busy counting. This makes the load
 * balance visible:
 *   - mode 1 (equal ranges): every child checks the same amount of numbers, but
 *     the child with the biggest numbers is busy much longer (load imbalance);
 *   - mode 2 (dynamic batches): a faster child simply takes more batches, so all
 *     the children are busy for about the same time.
 */
void printWorkerSummary(int numberOfWorkers)
{
    printf("\nWorker  Tasks  Numbers checked  Busy time\n");
    for (int worker = 0; worker < numberOfWorkers; worker++) {
        printf("%6d  %5d  %15ld  %7.3f s\n", worker, workerTasksDone[worker],
               workerNumbersChecked[worker], workerBusySeconds[worker]);
    }
}


/*
 * main
 * ----
 * 1. Reads N, W and the mode from the user and checks them.
 * 2. Creates the pipes and the W child processes.
 * 3. Gives out the work: equal ranges (mode 1) or the first batches (mode 2).
 * 4. Collects the answers, stops the children and prints the result, the time
 *    and how much work each child did.
 */
int main(void)
{
    long upperLimit;
    int numberOfWorkers;
    int mode;

    printf("Enter the upper limit N: ");
    if (scanf("%ld", &upperLimit) != 1)
        return 1;
    printf("Enter the number of worker processes W (1-%d): ", MAX_WORKERS);
    if (scanf("%d", &numberOfWorkers) != 1)
        return 1;
    printf("Mode (1 = equal ranges, 2 = dynamic batches of %d): ", BATCH_SIZE);
    if (scanf("%d", &mode) != 1)
        return 1;

    if (numberOfWorkers < 1 || numberOfWorkers > MAX_WORKERS ||
        (mode != MODE_EQUAL_RANGES && mode != MODE_DYNAMIC_BATCHES)) {
        printf("Invalid input.\n");
        return 1;
    }

    double startTime = currentTimeInSeconds();

    if (createPipes(numberOfWorkers) == -1) {
        perror("pipe");
        return 1;
    }
    if (startWorkers(numberOfWorkers) == -1) {
        perror("fork");
        return 1;
    }

    long nextNumber = 1;                 /* mode 2: the first number not given out yet */
    int tasksSent;
    if (mode == MODE_EQUAL_RANGES)
        tasksSent = giveEqualRanges(upperLimit, numberOfWorkers);
    else
        tasksSent = giveFirstBatches(numberOfWorkers, &nextNumber, upperLimit);

    int errorCount = 0;
    long totalPrimes = collectResults(mode, tasksSent, &nextNumber, upperLimit, &errorCount);
    stopWorkers(numberOfWorkers);

    double elapsedTime = currentTimeInSeconds() - startTime;
    printf("Primes up to %ld: %ld\n", upperLimit, totalPrimes);
    printf("Time: %.3f s\n", elapsedTime);
    if (errorCount > 0)
        printf("The result is incomplete: %d worker(s) reported an error.\n", errorCount);
    printWorkerSummary(numberOfWorkers);
    return 0;
}
