/*
 * ============================================================================
 *  Course      : CSC413 / CSE315 - Design of Operating System
 *  Assignment  : Programming Assignment - Autumn 2026 (Mandatory Section)
 *  Problem     : E. Real-Time Periodic & Aperiodic Task Scheduler
 *                   (RM / EDF + Polling Server)
 * ============================================================================
 *
 *  What the program does:
 *  The user types the periodic tasks (execution time C, period T and relative
 *  deadline D of each task, with D <= T) and chooses the scheduling algorithm:
 *    1 = Rate Monotonic (RM): fixed priorities. The task with the shorter period
 *        has the higher priority.
 *    2 = Earliest Deadline First (EDF): dynamic priorities. The job whose
 *        absolute deadline (arrival time + D) is closest runs first.
 *  A job of a task arrives at 0, T, 2T, ... and must be finished D time units
 *  after it arrived. Most task sets use D = T (the deadline is the end of the period).
 *
 *  First the program does the schedulability test: it computes the total
 *  utilization U = sum of C/T and compares it with the Liu & Layland bound
 *  n * (2^(1/n) - 1) for RM, and with 1.0 for EDF.
 *
 *  Then it simulates one hyperperiod (the LCM of all periods) one time unit at a
 *  time, and logs every context switch, every server invocation and every
 *  deadline miss with its time.
 *
 *  Polling server (the enhancement): a periodic server task with period Ts = 10
 *  and capacity Cs = 2 serves aperiodic jobs that arrive at random times.
 *  At the start of every period the server gets a budget of 2 time units. When
 *  the server is scheduled and an aperiodic job is waiting, it runs the job and
 *  uses up its budget. If no job is waiting, it suspends at once and loses the
 *  rest of its budget until its next period. The server is scheduled like a
 *  normal periodic task with C = 2 and T = 10, so it is also counted in U.
 *
 *  How to compile : make     (or: g++ -O2 -std=c++17 -Wall -o rt_scheduler rt_scheduler.cpp)
 *  How to run     : ./rt_scheduler                 (type the input yourself)
 *                   ./rt_scheduler < sample_rm.txt
 *                   ./rt_scheduler < sample_edf.txt
 * ============================================================================
 */
#include <stdio.h>
#include <math.h>         // pow
#include <string>
#include <vector>
#include <deque>
#include <random>         // mt19937
#include <algorithm>      // stable_sort

using namespace std;

const int SERVER_PERIOD = 10;            // Ts
const int SERVER_CAPACITY = 2;           // Cs: the budget the server gets in every period
const int NUMBER_OF_APERIODIC_JOBS = 3;
const int MAX_APERIODIC_TIME = 3;        // an aperiodic job needs 1 to 3 time units
const int RANDOM_SEED = 7;               // fixed seed, so every run makes the same "random" jobs

const int RATE_MONOTONIC = 1;
const int EARLIEST_DEADLINE_FIRST = 2;

const int IDLE = -1;                     // means: nothing runs in this time unit
const int SERVER = -2;                   // means: the polling server runs in this time unit

/* One periodic task. It releases a new job at time 0, T, 2T, 3T, ... */
struct PeriodicTask {
    string name;               // T1, T2, ...
    int executionTime;         // C: CPU time one job needs
    int period;                // T: time between two jobs
    int relativeDeadline;      // D: a job must be finished D time units after it arrives (D <= T)
    int remainingTime;         // CPU time the current job still needs (0 = no unfinished job)
    int absoluteDeadline;      // arrival time + D: the time by which the current job must be finished
};

/* One aperiodic job. It is served by the polling server. */
struct AperiodicJob {
    string name;               // A1, A2, ... (in order of arrival)
    int arrivalTime;
    int executionTime;
    int remainingTime;
    bool finished;
};

/*
 * The data of the simulator is global, so every function below can use it.
 *   tasks             : the periodic tasks typed by the user
 *   aperiodicJobs     : the random aperiodic jobs
 *   serverQueue       : aperiodic jobs that have arrived and are waiting for the
 *                       server, in arrival order (first come, first served)
 *   serverBudget      : how much time the server may still use in its current period
 *   serverDeadline    : the end of the server's current period (used by EDF)
 *   serverRanLastUnit : true if the server had the CPU in the previous time unit
 */
vector<PeriodicTask> tasks;
vector<AperiodicJob> aperiodicJobs;
deque<int> serverQueue;
int algorithm;
int serverBudget = 0;
int serverDeadline = 0;
bool serverRanLastUnit = false;
int deadlineMisses = 0;


/*
 * readInput
 * ---------
 * Reads the number of periodic tasks, then the execution time C, the period T
 * and the relative deadline D of each task, and finally the algorithm
 * (1 = RM, 2 = EDF). The tasks are named T1, T2, T3, ... in the order they are typed.
 * If you are not sure what to use for D, use D = T (the deadline is the end of
 * the period).
 * Returns false if the input is wrong: C must be at least 1, D must be from 1 to T
 * (so a job is always finished or dropped before the next job of the same task
 * arrives), and the algorithm must be 1 or 2.
 */
bool readInput()
{
    int numberOfTasks;
    printf("Number of periodic tasks: ");
    if (scanf("%d", &numberOfTasks) != 1 || numberOfTasks < 1)
        return false;

    for (int taskNumber = 1; taskNumber <= numberOfTasks; taskNumber++) {
        PeriodicTask newTask;
        newTask.name = "T" + to_string(taskNumber);
        printf("Execution time C, period T and deadline D of %s (D <= T): ", newTask.name.c_str());
        if (scanf("%d %d %d", &newTask.executionTime, &newTask.period, &newTask.relativeDeadline) != 3)
            return false;
        if (newTask.executionTime < 1 || newTask.relativeDeadline < 1 ||
            newTask.relativeDeadline > newTask.period)
            return false;
        newTask.remainingTime = 0;
        newTask.absoluteDeadline = 0;
        tasks.push_back(newTask);
    }

    printf("Algorithm (1 = Rate Monotonic, 2 = Earliest Deadline First): ");
    if (scanf("%d", &algorithm) != 1)
        return false;
    return algorithm == RATE_MONOTONIC || algorithm == EARLIEST_DEADLINE_FIRST;
}


/*
 * greatestCommonDivisor
 * ---------------------
 * Euclid's algorithm: gcd(a, b) = gcd(b, a mod b), and gcd(a, 0) = a.
 * We keep replacing the pair (a, b) by (b, a mod b) until b becomes 0.
 */
int greatestCommonDivisor(int firstNumber, int secondNumber)
{
    while (secondNumber != 0) {
        int remainder = firstNumber % secondNumber;
        firstNumber = secondNumber;
        secondNumber = remainder;
    }
    return firstNumber;
}


/*
 * leastCommonMultiple
 * -------------------
 * lcm(a, b) = a / gcd(a, b) * b. We divide before we multiply, so the number
 * in the middle of the calculation stays small.
 */
int leastCommonMultiple(int firstNumber, int secondNumber)
{
    return firstNumber / greatestCommonDivisor(firstNumber, secondNumber) * secondNumber;
}


/*
 * calculateHyperperiod
 * --------------------
 * The hyperperiod is the LCM of the periods of all tasks, the server included.
 * All periodic tasks start together at time 0, and after one hyperperiod they
 * all start together again, so the pattern of releases and deadlines repeats.
 * That is why simulating one hyperperiod is enough. (Because D <= T, every job
 * of the hyperperiod also has its deadline inside it.)
 */
int calculateHyperperiod()
{
    int hyperperiod = SERVER_PERIOD;
    for (int taskIndex = 0; taskIndex < (int)tasks.size(); taskIndex++)
        hyperperiod = leastCommonMultiple(hyperperiod, tasks[taskIndex].period);
    return hyperperiod;
}


/*
 * printSchedulabilityTest
 * -----------------------
 * Computes the total CPU utilization U = C1/T1 + C2/T2 + ... + Cs/Ts. The
 * polling server is counted as one more periodic task (C = 2, T = 10), so
 * n = number of tasks + 1.
 *   - RM : if U <= n * (2^(1/n) - 1) (the Liu & Layland bound), RM is sure to
 *          meet every deadline. If U is above the bound, RM may still work,
 *          because this test is sufficient but not necessary. The simulation
 *          shows what really happens.
 *   - EDF: EDF meets every deadline if and only if U <= 1.
 * Both tests are for tasks with D = T. If some task has D < T, its jobs have less
 * time, so the tests are only a guide; we print a note, and the simulation
 * shows the real result.
 * A tiny tolerance (0.000001) is used when comparing with 1.0, because adding up
 * fractions as double numbers can give 1.0000000001 instead of exactly 1.
 */
void printSchedulabilityTest()
{
    int taskCount = tasks.size() + 1;                          // n in the formula: + 1 for the polling server
    double utilization = (double)SERVER_CAPACITY / SERVER_PERIOD;

    printf("\nSchedulability test (the polling server counts as a task with C = %d, T = %d):\n",
           SERVER_CAPACITY, SERVER_PERIOD);
    printf("  U = ");
    for (int taskIndex = 0; taskIndex < (int)tasks.size(); taskIndex++) {
        utilization += (double)tasks[taskIndex].executionTime / tasks[taskIndex].period;
        printf("%d/%d + ", tasks[taskIndex].executionTime, tasks[taskIndex].period);
    }
    printf("%d/%d = %.3f\n", SERVER_CAPACITY, SERVER_PERIOD, utilization);

    double rmBound = taskCount * (pow(2.0, 1.0 / taskCount) - 1);
    printf("  RM bound for n = %d: %d * (2^(1/%d) - 1) = %.3f -> ", taskCount, taskCount, taskCount, rmBound);
    if (utilization <= rmBound)
        printf("U <= bound, RM is guaranteed to meet all deadlines\n");
    else
        printf("U > bound, RM is NOT guaranteed (the simulation shows what happens)\n");

    printf("  EDF bound: ");
    if (utilization <= 1.0 + 0.000001)
        printf("U <= 1, EDF meets all deadlines\n");
    else
        printf("U > 1, the CPU is overloaded, EDF will miss deadlines\n");

    for (int taskIndex = 0; taskIndex < (int)tasks.size(); taskIndex++) {
        if (tasks[taskIndex].relativeDeadline < tasks[taskIndex].period) {
            printf("  Note: some tasks have D < T. These two tests assume D = T, so here they are\n"
                   "        only a guide. The simulation below shows the real result.\n");
            break;
        }
    }
}


/*
 * arrivesEarlier
 * --------------
 * Compare function for stable_sort(): returns true if the first job arrives
 * before the second one, so the jobs get sorted by arrival time.
 */
bool arrivesEarlier(const AperiodicJob& firstJob, const AperiodicJob& secondJob)
{
    return firstJob.arrivalTime < secondJob.arrivalTime;
}


/*
 * createAperiodicJobs
 * -------------------
 * Creates NUMBER_OF_APERIODIC_JOBS jobs. Each one gets a random arrival time
 * inside the hyperperiod and a random execution time from 1 to MAX_APERIODIC_TIME.
 * We use mt19937, the standard C++ random number generator, with a fixed seed.
 * mt19937 gives the same numbers on every computer and every compiler, so every
 * run shows the same jobs and the output can be checked.
 * The jobs are then sorted by arrival time and named A1, A2, A3.
 * (stable_sort keeps two jobs with the same arrival time in the order they were made.)
 */
void createAperiodicJobs(int hyperperiod)
{
    mt19937 randomGenerator(RANDOM_SEED);
    for (int jobNumber = 1; jobNumber <= NUMBER_OF_APERIODIC_JOBS; jobNumber++) {
        AperiodicJob newJob;
        newJob.arrivalTime = randomGenerator() % hyperperiod;
        newJob.executionTime = 1 + randomGenerator() % MAX_APERIODIC_TIME;
        newJob.remainingTime = newJob.executionTime;
        newJob.finished = false;
        aperiodicJobs.push_back(newJob);
    }
    stable_sort(aperiodicJobs.begin(), aperiodicJobs.end(), arrivesEarlier);

    printf("\nAperiodic jobs (random, seed %d):\n", RANDOM_SEED);
    for (int jobIndex = 0; jobIndex < (int)aperiodicJobs.size(); jobIndex++) {
        aperiodicJobs[jobIndex].name = "A" + to_string(jobIndex + 1);
        printf("  %s arrives at t=%d and needs %d unit(s)\n", aperiodicJobs[jobIndex].name.c_str(),
               aperiodicJobs[jobIndex].arrivalTime, aperiodicJobs[jobIndex].executionTime);
    }
}


/*
 * checkDeadlineMisses
 * -------------------
 * Every periodic job must be finished by its absolute deadline (arrival + D).
 * If a job's deadline is exactly now and it still has work left, it has missed
 * its deadline: we print a DEADLINE MISS line with the time, count it, and drop
 * the rest of the job, so it does not take CPU time away from the next jobs.
 */
void checkDeadlineMisses(int currentTime)
{
    for (int taskIndex = 0; taskIndex < (int)tasks.size(); taskIndex++) {
        PeriodicTask& task = tasks[taskIndex];
        if (task.remainingTime > 0 && task.absoluteDeadline == currentTime) {
            printf("t=%d: DEADLINE MISS - %s still needed %d unit(s)\n",
                   currentTime, task.name.c_str(), task.remainingTime);
            deadlineMisses++;
            task.remainingTime = 0;
        }
    }
}


/*
 * releasePeriodicJobs
 * -------------------
 * A periodic task releases a new job every time the current time is a multiple
 * of its period (0, T, 2T, ...). The new job needs C time units, and its absolute
 * deadline is its arrival time + D (EDF uses this deadline to choose).
 */
void releasePeriodicJobs(int currentTime)
{
    for (int taskIndex = 0; taskIndex < (int)tasks.size(); taskIndex++) {
        PeriodicTask& task = tasks[taskIndex];
        if (currentTime % task.period == 0) {
            task.remainingTime = task.executionTime;
            task.absoluteDeadline = currentTime + task.relativeDeadline;
        }
    }
}


/*
 * refillServerBudget
 * ------------------
 * At the start of every server period (t = 0, 10, 20, ...) the polling server
 * gets a full budget of Cs = 2 time units. Budget that was not used in the last
 * period is not kept. The server's deadline (only used by EDF) is the end of
 * this new period.
 */
void refillServerBudget(int currentTime)
{
    if (currentTime % SERVER_PERIOD == 0) {
        serverBudget = SERVER_CAPACITY;
        serverDeadline = currentTime + SERVER_PERIOD;
    }
}


/*
 * addArrivedAperiodicJobs
 * -----------------------
 * The aperiodic jobs that arrive now are added to the back of the server's queue.
 * The server serves them in arrival order (first come, first served).
 */
void addArrivedAperiodicJobs(int currentTime)
{
    for (int jobIndex = 0; jobIndex < (int)aperiodicJobs.size(); jobIndex++) {
        if (aperiodicJobs[jobIndex].arrivalTime == currentTime) {
            serverQueue.push_back(jobIndex);
            printf("t=%d: aperiodic job %s arrives (needs %d unit(s))\n", currentTime,
                   aperiodicJobs[jobIndex].name.c_str(), aperiodicJobs[jobIndex].executionTime);
        }
    }
}


/*
 * hasHigherPriority
 * -----------------
 * Returns true if task number firstTask should run before task number secondTask:
 *   RM : the task with the shorter period has the higher priority (it never changes);
 *   EDF: the job with the earlier absolute deadline has the higher priority.
 * If both are equal it returns false, so the task that was typed first keeps the CPU.
 */
bool hasHigherPriority(int firstTask, int secondTask)
{
    if (algorithm == RATE_MONOTONIC)
        return tasks[firstTask].period < tasks[secondTask].period;
    return tasks[firstTask].absoluteDeadline < tasks[secondTask].absoluteDeadline;
}


/*
 * pickPeriodicTask
 * ----------------
 * Looks at every periodic task that has an unfinished job and returns the one
 * with the highest priority, or IDLE if no periodic job is ready.
 */
int pickPeriodicTask()
{
    int bestTask = IDLE;
    for (int taskIndex = 0; taskIndex < (int)tasks.size(); taskIndex++) {
        if (tasks[taskIndex].remainingTime == 0)
            continue;                                   // this task has no job ready
        if (bestTask == IDLE || hasHigherPriority(taskIndex, bestTask))
            bestTask = taskIndex;
    }
    return bestTask;
}


/*
 * serverBeatsTask
 * ---------------
 * Decides if the polling server should get the CPU instead of the best periodic
 * task. The server can only run while it still has budget. Otherwise it is
 * compared like a normal periodic task with T = 10:
 *   RM : it wins if its period (10) is shorter than or equal to the task's period;
 *   EDF: it wins if its deadline (the end of its current period) is earlier than
 *        or equal to the task's deadline.
 * When both are equal, the server wins.
 */
bool serverBeatsTask(int bestTask)
{
    if (serverBudget == 0)
        return false;
    if (bestTask == IDLE)
        return true;
    if (algorithm == RATE_MONOTONIC)
        return SERVER_PERIOD <= tasks[bestTask].period;
    return serverDeadline <= tasks[bestTask].absoluteDeadline;
}


/*
 * chooseWhoRuns
 * -------------
 * Decides what gets the CPU in this time unit: a periodic task (its number), the
 * polling server (SERVER), or nothing (IDLE).
 * When the server is chosen and it did not run in the previous time unit, this is
 * a server invocation and we log it. If no aperiodic job is waiting at that moment,
 * the server suspends right away: its budget becomes 0 until its next period
 * starts, and the CPU goes to the best periodic task instead. This rule is what
 * makes it a POLLING server.
 */
int chooseWhoRuns(int currentTime)
{
    int bestTask = pickPeriodicTask();
    if (!serverBeatsTask(bestTask))
        return bestTask;

    if (!serverRanLastUnit)
        printf("t=%d: server invoked (budget %d, %d aperiodic job(s) waiting)\n",
               currentTime, serverBudget, (int)serverQueue.size());

    if (serverQueue.empty()) {
        int nextPeriodStart = (currentTime / SERVER_PERIOD + 1) * SERVER_PERIOD;
        printf("t=%d: no aperiodic job waiting -> server suspends until t=%d\n",
               currentTime, nextPeriodStart);
        serverBudget = 0;
        return bestTask;
    }
    return SERVER;
}


/*
 * nameOf
 * ------
 * Returns the name we print in the log for what is running: the task name
 * ("T1"), "Server(A1)" when the server runs aperiodic job A1, or "idle".
 */
string nameOf(int whoRuns)
{
    if (whoRuns == IDLE)
        return "idle";
    if (whoRuns == SERVER)
        return "Server(" + aperiodicJobs[serverQueue.front()].name + ")";
    return tasks[whoRuns].name;
}


/*
 * runOneTimeUnit
 * --------------
 * Runs the chosen task or the server for one time unit (from currentTime to
 * currentTime + 1).
 *   - A periodic task: its job needs one unit less.
 *   - The server: the aperiodic job at the front of its queue runs, and the
 *     server's budget goes down by 1. If the job is now finished, it leaves the
 *     queue and we log it.
 */
void runOneTimeUnit(int whoRuns, int currentTime)
{
    if (whoRuns == SERVER) {
        AperiodicJob& job = aperiodicJobs[serverQueue.front()];
        job.remainingTime--;
        serverBudget--;
        if (job.remainingTime == 0) {
            job.finished = true;
            serverQueue.pop_front();
            printf("t=%d: server finished %s (it arrived at t=%d)\n",
                   currentTime + 1, job.name.c_str(), job.arrivalTime);
        }
    } else if (whoRuns != IDLE) {
        tasks[whoRuns].remainingTime--;
    }
}


/*
 * simulate
 * --------
 * Runs the schedule for one hyperperiod, one time unit at a time. In every unit:
 *   1. check for deadline misses (jobs whose deadline is now but are not finished),
 *   2. release the new periodic jobs,
 *   3. refill the server's budget at the start of each server period,
 *   4. put the aperiodic jobs that arrive now into the server's queue,
 *   5. choose who runs, and log a context switch if it is not the same as before,
 *   6. run it for one time unit.
 * At the end, the deadlines that fall exactly at the end of the hyperperiod are checked.
 */
void simulate(int hyperperiod)
{
    if (algorithm == RATE_MONOTONIC)
        printf("\nSimulation with Rate Monotonic (RM):\n");
    else
        printf("\nSimulation with Earliest Deadline First (EDF):\n");

    string previousName = "idle";
    for (int currentTime = 0; currentTime < hyperperiod; currentTime++) {
        checkDeadlineMisses(currentTime);
        releasePeriodicJobs(currentTime);
        refillServerBudget(currentTime);
        addArrivedAperiodicJobs(currentTime);

        int whoRuns = chooseWhoRuns(currentTime);
        string currentName = nameOf(whoRuns);
        if (currentName != previousName)
            printf("t=%d: context switch %s -> %s\n", currentTime,
                   previousName.c_str(), currentName.c_str());

        runOneTimeUnit(whoRuns, currentTime);
        serverRanLastUnit = (whoRuns == SERVER);
        previousName = currentName;
    }
    checkDeadlineMisses(hyperperiod);
}


/*
 * printSummary
 * ------------
 * Prints the number of deadline misses and how many aperiodic jobs the server
 * finished. A job that was not finished inside the hyperperiod is named.
 */
void printSummary(int hyperperiod)
{
    printf("\nEnd of the hyperperiod (t=%d)\n", hyperperiod);
    printf("Deadline misses: %d\n", deadlineMisses);

    int finishedJobs = 0;
    for (int jobIndex = 0; jobIndex < (int)aperiodicJobs.size(); jobIndex++) {
        if (aperiodicJobs[jobIndex].finished)
            finishedJobs++;
        else
            printf("%s was not finished before t=%d\n", aperiodicJobs[jobIndex].name.c_str(), hyperperiod);
    }
    printf("Aperiodic jobs finished: %d of %d\n", finishedJobs, (int)aperiodicJobs.size());
}


/*
 * main
 * ----
 * Reads the input, prints the schedulability test and the hyperperiod, creates
 * the random aperiodic jobs, runs the simulation and prints the summary.
 */
int main()
{
    if (!readInput()) {
        printf("Invalid input. C must be at least 1, D must be from 1 to T, and the algorithm must be 1 or 2.\n");
        return 1;
    }

    printSchedulabilityTest();
    int hyperperiod = calculateHyperperiod();
    printf("  Hyperperiod = LCM of all periods (Ts = %d included) = %d\n", SERVER_PERIOD, hyperperiod);

    createAperiodicJobs(hyperperiod);
    simulate(hyperperiod);
    printSummary(hyperperiod);
    return 0;
}
