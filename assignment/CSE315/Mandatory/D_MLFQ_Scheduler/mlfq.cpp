/*
 * ============================================================================
 *  Course      : CSC413 / CSE315 - Design of Operating System
 *  Assignment  : Programming Assignment - Autumn 2026 (Mandatory Section)
 *  Problem     : D. Aging-Enabled Multilevel Feedback Queue (MLFQ) Simulator
 * ============================================================================
 *
 *  What the program does:
 *  It reads a list of processes (arrival time and CPU burst time) and simulates
 *  how a 3-level MLFQ scheduler runs them on one CPU.
 *
 *    Q1 (high priority)   : Round Robin, quantum 4 ms. Every new process starts here.
 *    Q2 (medium priority) : Round Robin, quantum 8 ms. It gets the processes that
 *                           used a whole Q1 quantum without finishing.
 *    Q3 (low priority)    : Shortest Remaining Time First (SRTF). It gets the
 *                           processes that used a whole Q2 quantum without finishing.
 *
 *  A lower queue only runs when all the higher queues are empty. So when a new
 *  process arrives in Q1, it takes the CPU away from a Q2 or Q3 process (preemption).
 *
 *  Aging: if a process waits in Q2 or Q3 for more than 25 ms without getting the
 *  CPU, it is promoted one queue up. This stops long processes from starving.
 *
 *  The simulation moves forward 1 ms (one clock tick) at a time. In every tick:
 *    1. addNewArrivals   - processes that arrive now join Q1
 *    2. pickProcessToRun - choose the process that gets the CPU
 *    3. runForOneTick    - run it for 1 ms and add it to the Gantt chart
 *    4. applyAging       - promote the processes that waited too long in Q2/Q3
 *    5. finishOrDemote   - has it finished? has it used its whole quantum?
 *  At the end the program prints the Gantt chart and a table with the waiting,
 *  turnaround and response time of every process.
 *
 *  How to compile : make            (or: g++ -O2 -std=c++17 -Wall -o mlfq mlfq.cpp)
 *  How to run     : ./mlfq          (type the input yourself)
 *                   ./mlfq < sample_input.txt
 * ============================================================================
 */
#include <stdio.h>
#include <string>
#include <vector>
#include <deque>
#include <algorithm>    // find, min

using namespace std;

const int QUANTUM_Q1 = 4;       // ms
const int QUANTUM_Q2 = 8;       // ms
const int AGING_LIMIT = 25;     // ms a process may wait in Q2 or Q3 before it is promoted

/* Everything the simulator needs to know about one process. */
struct Process {
    string name;                // P1, P2, P3, ...
    int arrivalTime;
    int burstTime;              // total CPU time the process needs
    int remainingTime;          // CPU time it still needs
    int queueLevel;             // the queue it is in now: 1, 2 or 3
    int quantumUsed;            // how many ms of its current quantum it has used
    int waitingTimeInQueue;     // ms it has waited in Q2/Q3 since it last had the CPU (for aging)
    int firstRunTime;           // the first time it got the CPU (-1 = not yet)
    int finishTime;
};

/* One block of the Gantt chart, for example "P1(Q1)" from 0 to 4. */
struct GanttBlock {
    string label;
    int startTime;
    int endTime;
};

/*
 * The data of the simulator is global, so every function below can use it.
 *   processes  : all processes in input order (P1 is processes[0], P2 is processes[1], ...)
 *   readyQueue : readyQueue[1], readyQueue[2] and readyQueue[3] are the three queues.
 *                They store the process number (the index in "processes"), not a copy
 *                of the process, so a change made to a process is seen everywhere.
 *                readyQueue[0] is not used, so the index is the same as the queue number.
 *   ganttChart : the blocks of the Gantt chart in time order
 */
vector<Process> processes;
deque<int> readyQueue[4];
vector<GanttBlock> ganttChart;


/*
 * readProcesses
 * -------------
 * Asks the user for the number of processes and then for the arrival time and
 * the burst time of each one. The processes get the names P1, P2, P3, ... in the
 * order they are typed. Every process starts in queue 1 and still needs its
 * whole burst time.
 * Returns false if the input is wrong: not a number, no processes, a negative
 * arrival time, or a burst time smaller than 1 ms.
 */
bool readProcesses()
{
    int numberOfProcesses;
    printf("Number of processes: ");
    if (scanf("%d", &numberOfProcesses) != 1 || numberOfProcesses < 1)
        return false;

    for (int processNumber = 1; processNumber <= numberOfProcesses; processNumber++) {
        Process newProcess;
        newProcess.name = "P" + to_string(processNumber);
        printf("Arrival time and burst time of %s: ", newProcess.name.c_str());
        if (scanf("%d %d", &newProcess.arrivalTime, &newProcess.burstTime) != 2)
            return false;
        if (newProcess.arrivalTime < 0 || newProcess.burstTime < 1)
            return false;

        newProcess.remainingTime = newProcess.burstTime;
        newProcess.queueLevel = 1;
        newProcess.quantumUsed = 0;
        newProcess.waitingTimeInQueue = 0;
        newProcess.firstRunTime = -1;
        newProcess.finishTime = 0;
        processes.push_back(newProcess);
    }
    return true;
}


/*
 * addNewArrivals
 * --------------
 * Called at the start of every clock tick. Every process whose arrival time is
 * exactly "currentTime" is added to the back of Q1, because in an MLFQ every
 * new process starts in the highest-priority queue.
 */
void addNewArrivals(int currentTime)
{
    for (int processIndex = 0; processIndex < (int)processes.size(); processIndex++) {
        if (processes[processIndex].arrivalTime == currentTime)
            readyQueue[1].push_back(processIndex);
    }
}


/*
 * pickProcessToRun
 * ----------------
 * Chooses the process that gets the CPU for the next millisecond:
 *   - the process at the front of Q1, if Q1 is not empty (Round Robin order);
 *   - otherwise the process at the front of Q2;
 *   - otherwise the process in Q3 with the shortest remaining time (SRTF).
 *     If two processes have the same remaining time, the one that came into Q3
 *     first is chosen.
 * The choice is made again in every tick. So when a new process arrives in Q1,
 * it gets the CPU straight away and the Q2 or Q3 process is preempted. The
 * preempted process stays at the front of its queue and keeps the part of its
 * quantum it has already used, so later it continues where it stopped.
 * Returns the process number, or -1 if all queues are empty (the CPU is idle).
 */
int pickProcessToRun()
{
    if (!readyQueue[1].empty())
        return readyQueue[1].front();
    if (!readyQueue[2].empty())
        return readyQueue[2].front();
    if (readyQueue[3].empty())
        return -1;

    int shortestProcess = readyQueue[3].front();
    for (int processIndex : readyQueue[3]) {
        if (processes[processIndex].remainingTime < processes[shortestProcess].remainingTime)
            shortestProcess = processIndex;
    }
    return shortestProcess;
}


/*
 * addToGanttChart
 * ---------------
 * Adds one millisecond (from currentTime to currentTime + 1) to the Gantt chart.
 * If the same label also ran in the previous millisecond, the last block is just
 * made 1 ms longer. This way the chart shows one block "P1(Q1)" from 0 to 4,
 * instead of four separate blocks of 1 ms.
 */
void addToGanttChart(string label, int currentTime)
{
    if (!ganttChart.empty() && ganttChart.back().label == label) {
        ganttChart.back().endTime = currentTime + 1;
    } else {
        GanttBlock newBlock;
        newBlock.label = label;
        newBlock.startTime = currentTime;
        newBlock.endTime = currentTime + 1;
        ganttChart.push_back(newBlock);
    }
}


/*
 * runForOneTick
 * -------------
 * Gives the CPU to the chosen process for one millisecond:
 *   - if it is the first time this process runs, its first run time is saved
 *     (this is needed for the response time);
 *   - its remaining time goes down by 1 and the used part of its quantum goes up by 1;
 *   - its aging counter goes back to 0, because it has just had the CPU.
 * The millisecond is also added to the Gantt chart with a label like "P1(Q1)"
 * (process P1 running from queue 1), or "idle" if no process was ready.
 */
void runForOneTick(int runningProcess, int currentTime)
{
    if (runningProcess == -1) {
        addToGanttChart("idle", currentTime);
        return;
    }

    Process& process = processes[runningProcess];    // "process" is another name for processes[runningProcess]
    if (process.firstRunTime == -1)
        process.firstRunTime = currentTime;
    process.remainingTime--;
    process.quantumUsed++;
    process.waitingTimeInQueue = 0;

    addToGanttChart(process.name + "(Q" + to_string(process.queueLevel) + ")", currentTime);
}


/*
 * removeFromQueue
 * ---------------
 * Removes a process number from one of the queues. We have to search for it,
 * because in Q3 the process with the shortest remaining time can be anywhere in
 * the queue, not only at the front.
 */
void removeFromQueue(int queueLevel, int processIndex)
{
    deque<int>& selectedQueue = readyQueue[queueLevel];
    selectedQueue.erase(find(selectedQueue.begin(), selectedQueue.end(), processIndex));
}


/*
 * moveToQueue
 * -----------
 * Puts a process at the back of queue "newLevel" and starts a fresh quantum for it.
 * It is used for both directions:
 *   - demotion : the process used its whole quantum, so it goes one queue DOWN;
 *   - promotion: the process waited too long (aging), so it goes one queue UP.
 * The process must already be removed from its old queue before this is called.
 */
void moveToQueue(int processIndex, int newLevel)
{
    processes[processIndex].queueLevel = newLevel;
    processes[processIndex].quantumUsed = 0;
    processes[processIndex].waitingTimeInQueue = 0;
    readyQueue[newLevel].push_back(processIndex);
}


/*
 * applyAging
 * ----------
 * Every process that is waiting in Q2 or Q3 (all of them except the one that just
 * ran) has now waited one more millisecond without the CPU. When this waiting time
 * becomes more than AGING_LIMIT (25 ms), the process is promoted one queue up
 * (Q3 -> Q2 or Q2 -> Q1) and a message is printed.
 * Without aging, a long process in Q3 could wait forever while new processes keep
 * arriving in Q1 and Q2. This is called starvation.
 * Q2 is checked before Q3, so a process that was just promoted from Q3 to Q2 is
 * not checked a second time in the same tick.
 */
void applyAging(int runningProcess, int currentTime)
{
    for (int queueLevel = 2; queueLevel <= 3; queueLevel++) {
        deque<int> processesStillWaiting;
        for (int processIndex : readyQueue[queueLevel]) {
            if (processIndex != runningProcess)
                processes[processIndex].waitingTimeInQueue++;

            if (processes[processIndex].waitingTimeInQueue > AGING_LIMIT) {
                printf("t=%d: aging - %s waited more than %d ms in Q%d, moved up to Q%d\n",
                       currentTime + 1, processes[processIndex].name.c_str(),
                       AGING_LIMIT, queueLevel, queueLevel - 1);
                moveToQueue(processIndex, queueLevel - 1);
            } else {
                processesStillWaiting.push_back(processIndex);
            }
        }
        readyQueue[queueLevel] = processesStillWaiting;
    }
}


/*
 * finishOrDemote
 * --------------
 * Called after the running process has had its millisecond.
 *   - If its remaining time is 0, it has finished: its finish time is saved and
 *     it is removed from its queue.
 *   - Otherwise, if it has used its whole quantum (4 ms in Q1, 8 ms in Q2), it is
 *     moved one queue down (Q1 -> Q2, Q2 -> Q3). This is how the MLFQ finds out
 *     that a process is CPU-heavy. Q3 uses SRTF and has no quantum, so no process
 *     is ever moved below Q3.
 *   - Otherwise it stays at the front of its queue and can continue in the next tick.
 * Returns true if the process finished, so that main() can count finished processes.
 */
bool finishOrDemote(int runningProcess, int currentTime)
{
    if (runningProcess == -1)       // the CPU was idle, nothing to do
        return false;

    Process& process = processes[runningProcess];
    if (process.remainingTime == 0) {
        process.finishTime = currentTime + 1;
        removeFromQueue(process.queueLevel, runningProcess);
        return true;
    }

    bool quantumIsUsedUp = (process.queueLevel == 1 && process.quantumUsed == QUANTUM_Q1) ||
                           (process.queueLevel == 2 && process.quantumUsed == QUANTUM_Q2);
    if (quantumIsUsedUp) {
        removeFromQueue(process.queueLevel, runningProcess);
        moveToQueue(runningProcess, process.queueLevel + 1);
    }
    return false;
}


/*
 * printGanttChart
 * ---------------
 * Prints the Gantt chart with 10 blocks per line, so that it fits in the terminal.
 * The first line of each part shows what ran (the process and its queue). The
 * second line shows the time at which each block started, and the last number is
 * the time at which the last block ended. Example:
 *     | P1(Q1) | P2(Q1) |
 *     0        4        8
 */
void printGanttChart()
{
    printf("\nGantt chart:\n");
    int numberOfBlocks = ganttChart.size();
    for (int firstBlock = 0; firstBlock < numberOfBlocks; firstBlock += 10) {
        int lastBlock = min(firstBlock + 10, numberOfBlocks) - 1;
        for (int block = firstBlock; block <= lastBlock; block++)
            printf("| %-7s", ganttChart[block].label.c_str());
        printf("|\n");
        for (int block = firstBlock; block <= lastBlock; block++)
            printf("%-9d", ganttChart[block].startTime);
        printf("%d\n\n", ganttChart[lastBlock].endTime);
    }
}


/*
 * printResultTable
 * ----------------
 * Prints one line for every process and the averages at the end:
 *   Turnaround time = finish time - arrival time     (total time in the system)
 *   Waiting time    = turnaround time - burst time   (time spent waiting in the queues)
 *   Response time   = first run time - arrival time  (time until it first got the CPU)
 */
void printResultTable()
{
    printf("Process  Arrival  Burst  Finish  Turnaround  Waiting  Response\n");
    double totalTurnaroundTime = 0, totalWaitingTime = 0, totalResponseTime = 0;

    for (int processIndex = 0; processIndex < (int)processes.size(); processIndex++) {
        Process& process = processes[processIndex];
        int turnaroundTime = process.finishTime - process.arrivalTime;
        int waitingTime = turnaroundTime - process.burstTime;
        int responseTime = process.firstRunTime - process.arrivalTime;

        totalTurnaroundTime += turnaroundTime;
        totalWaitingTime += waitingTime;
        totalResponseTime += responseTime;
        printf("%-7s  %7d  %5d  %6d  %10d  %7d  %8d\n", process.name.c_str(), process.arrivalTime,
               process.burstTime, process.finishTime, turnaroundTime, waitingTime, responseTime);
    }

    int numberOfProcesses = processes.size();
    printf("Average                         %10.2f  %7.2f  %8.2f\n",
           totalTurnaroundTime / numberOfProcesses, totalWaitingTime / numberOfProcesses,
           totalResponseTime / numberOfProcesses);
}


/*
 * main
 * ----
 * Reads the processes, then runs the simulation one clock tick (1 ms) at a time
 * until every process has finished. At the end it prints the Gantt chart and the
 * result table.
 */
int main()
{
    if (!readProcesses()) {
        printf("Invalid input. Arrival times must be >= 0 and burst times must be >= 1.\n");
        return 1;
    }
    printf("\n");

    int finishedProcesses = 0;
    for (int currentTime = 0; finishedProcesses < (int)processes.size(); currentTime++) {
        addNewArrivals(currentTime);                        // 1. new processes join Q1
        int runningProcess = pickProcessToRun();            // 2. who gets the CPU?
        runForOneTick(runningProcess, currentTime);         // 3. run it for 1 ms
        applyAging(runningProcess, currentTime);            // 4. promote processes that waited too long
        if (finishOrDemote(runningProcess, currentTime))    // 5. finished? quantum used up?
            finishedProcesses++;
    }

    printGanttChart();
    printResultTable();
    return 0;
}
