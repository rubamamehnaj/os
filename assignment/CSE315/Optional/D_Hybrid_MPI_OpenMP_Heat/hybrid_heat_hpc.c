/*
 * ============================================================================
 *  Course      : CSC413 / CSE315 - Design of Operating System
 *  Assignment  : Programming Assignment - Autumn 2026 (Optional Section)
 *  Problem     : D. Hybrid Heterogeneous Cluster Computing
 *                   (P-cores vs E-cores with MPI + OpenMP)
 * ============================================================================
 *
 *  What the program does (based on the starter code):
 *  It simulates how heat spreads on a square plate of N x N cells for STEPS time
 *  steps. In every step each cell becomes the average of its 4 neighbours:
 *      next[i][j] = 0.25 * (current[i-1][j] + current[i+1][j] + current[i][j-1] + current[i][j+1])
 *
 *  Two MPI ranks share the rows of the plate:
 *      rank 0 runs on the P-cores (fast), rank 1 runs on the E-cores (slow).
 *  Every step has two parts:
 *    1. Halo exchange: the two ranks swap their border rows, because each rank
 *       needs the other rank's edge row to update its own edge row.
 *    2. Compute: each rank updates its own rows with several OpenMP threads.
 *
 *    --mode=symmetric  : 50/50 row split, halo exchange with MPI_Sendrecv
 *    --mode=asymmetric : 70/30 row split (change it with --ratio=0.65 etc.),
 *                        halo exchange with directed MPI_Send / MPI_Recv
 *
 *  Correctness check: the plate starts as a smooth "hill" of heat that is 0 on
 *  all edges. For this starting shape the exact answer is known: after every
 *  step the hill keeps its shape and is multiplied by cos(pi / (N - 1)). At the
 *  end the program compares its result with the exact answer.
 *
 *  How to compile : make     (or: mpicc -O3 -fopenmp -o hybrid_heat_hpc hybrid_heat_hpc.c -lm)
 *  How to run     : ./run_symmetric.sh   and   ./run_asymmetric.sh
 * ============================================================================
 */
#define _GNU_SOURCE              /* for sched_getcpu() */
#include <math.h>
#include <mpi.h>
#include <omp.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef N
#define N 4096                   /* the plate has N x N cells */
#endif
#ifndef STEPS
#define STEPS 500                /* number of time steps */
#endif
#define TAG_HALO_UP   10         /* message tag: a row sent from rank 1 up to rank 0 */
#define TAG_HALO_DOWN 20         /* message tag: a row sent from rank 0 down to rank 1 */


/*
 * cellIndex
 * ---------
 * Each rank stores its rows in one flat array: cell (row, column) is at index
 * row * N + column. size_t is used because 4096 * 4096 cells is a big number.
 * The function is "static inline" so the compiler copies it into the loops
 * instead of calling it millions of times.
 */
static inline size_t cellIndex(int row, int column)
{
    return (size_t)row * N + column;
}


/*
 * startingTemperature
 * -------------------
 * The temperature of cell (globalRow, column) at the start: a smooth hill,
 * sin * sin, with its top (100 degrees) in the middle of the plate and 0 on the
 * outer edge. globalRow is the row number in the WHOLE plate, not in this rank's part.
 */
static double startingTemperature(int globalRow, int column)
{
    if (globalRow <= 0 || globalRow >= N - 1 || column <= 0 || column >= N - 1)
        return 0.0;
    return 100.0 * sin(M_PI * globalRow / (N - 1)) * sin(M_PI * column / (N - 1));
}


/*
 * rowsOfRankZero
 * --------------
 * How many rows of the plate rank 0 (the P-core rank) gets. Rank 1 gets the rest.
 *   symmetric mode : half of the rows (50/50);
 *   asymmetric mode: "ratio" of the rows, for example 0.70 -> 70% (rounded).
 * The fast P-cores get more rows in asymmetric mode, so both ranks need about the
 * same time per step and neither has to wait for the other.
 */
static int rowsOfRankZero(int asymmetric, double ratio)
{
    if (asymmetric)
        return (int)(N * ratio + 0.5);
    return N / 2;
}


/*
 * fillStartingGrid
 * ----------------
 * Fills this rank's part of the plate with the starting temperatures.
 * Local row 0 and local row localRows + 1 are the "halo" rows: copies of the
 * other rank's border row (or the outer edge of the plate). Local rows 1 to
 * localRows are this rank's own rows. Local row r is global row
 * firstGlobalRow + r - 1.
 */
static void fillStartingGrid(double *grid, int localRows, int firstGlobalRow)
{
    for (int row = 0; row < localRows + 2; row++)
        for (int column = 0; column < N; column++)
            grid[cellIndex(row, column)] = startingTemperature(firstGlobalRow + row - 1, column);
}


/*
 * listCoresOfMyThreads
 * --------------------
 * Every OpenMP thread asks sched_getcpu() which CPU core it is running on and adds
 * the number to the text "coreList". This shows that the pinning works: rank 0's
 * threads should be on P-cores and rank 1's threads on E-cores.
 * "critical" lets only one thread at a time change the shared text.
 */
static void listCoresOfMyThreads(char *coreList, size_t listSize)
{
    coreList[0] = '\0';
    #pragma omp parallel
    {
        char myCore[16];
        snprintf(myCore, sizeof(myCore), "%d ", sched_getcpu());
        #pragma omp critical
        strncat(coreList, myCore, listSize - strlen(coreList) - 1);
    }
}


/*
 * exchangeHaloSymmetric   (symmetric mode)
 * ---------------------
 * Rank 0 sends its last own row down to rank 1 and receives rank 1's first row
 * into its bottom halo row. Rank 1 does the opposite.
 * MPI_Sendrecv does the send and the receive as ONE operation. If both ranks
 * used a blocking MPI_Send first, each could wait forever for the other one to
 * receive (a circular wait = deadlock). MPI_Sendrecv cannot get stuck like that.
 */
static void exchangeHaloSymmetric(double *grid, int rank, int localRows)
{
    if (rank == 0)
        MPI_Sendrecv(&grid[cellIndex(localRows, 0)], N, MPI_DOUBLE, 1, TAG_HALO_DOWN,
                     &grid[cellIndex(localRows + 1, 0)], N, MPI_DOUBLE, 1, TAG_HALO_UP,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    else
        MPI_Sendrecv(&grid[cellIndex(1, 0)], N, MPI_DOUBLE, 0, TAG_HALO_UP,
                     &grid[cellIndex(0, 0)], N, MPI_DOUBLE, 0, TAG_HALO_DOWN,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);
}


/*
 * exchangeHaloAsymmetric   (asymmetric mode)
 * ----------------------
 * The same row swap, but with directed MPI_Send / MPI_Recv calls and the tags
 * TAG_HALO_DOWN and TAG_HALO_UP. Deadlock is avoided by the ORDER of the calls:
 * rank 0 first sends and then receives, rank 1 first receives and then sends.
 * So whenever one rank is sending, the other one is already waiting to receive.
 */
static void exchangeHaloAsymmetric(double *grid, int rank, int localRows)
{
    if (rank == 0) {
        MPI_Send(&grid[cellIndex(localRows, 0)], N, MPI_DOUBLE, 1, TAG_HALO_DOWN, MPI_COMM_WORLD);
        MPI_Recv(&grid[cellIndex(localRows + 1, 0)], N, MPI_DOUBLE, 1, TAG_HALO_UP,
                 MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    } else {
        MPI_Recv(&grid[cellIndex(0, 0)], N, MPI_DOUBLE, 0, TAG_HALO_DOWN,
                 MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        MPI_Send(&grid[cellIndex(1, 0)], N, MPI_DOUBLE, 0, TAG_HALO_UP, MPI_COMM_WORLD);
    }
}


/*
 * updateGrid
 * ----------
 * One time step for this rank's rows firstRow to lastRow: every cell becomes the
 * average of its 4 neighbours in the current grid, and the result is written into
 * the next grid. The first and last column are the outer edge and stay 0.
 * "#pragma omp parallel for" shares the loop iterations among the OpenMP threads;
 * collapse(2) makes one big loop of both loops so the work is split more evenly.
 * The threads only read "current" and each one writes different cells of "next",
 * so no lock is needed. Only the main thread ever calls MPI (MPI_THREAD_FUNNELED).
 */
static void updateGrid(const double *current, double *next, int firstRow, int lastRow)
{
    #pragma omp parallel for collapse(2)
    for (int row = firstRow; row <= lastRow; row++)
        for (int column = 1; column < N - 1; column++)
            next[cellIndex(row, column)] = 0.25 * (current[cellIndex(row - 1, column)] +
                                                  current[cellIndex(row + 1, column)] +
                                                  current[cellIndex(row, column - 1)] +
                                                  current[cellIndex(row, column + 1)]);
}


/*
 * maximumError
 * ------------
 * Compares this rank's rows with the exact answer, which is the starting hill
 * multiplied by cos(pi / (N - 1)) once for every step, and returns the biggest
 * difference it finds. A tiny value (about 1e-12, rounding errors only) means the
 * simulation and the halo exchange are correct.
 */
static double maximumError(const double *grid, int localRows, int firstGlobalRow)
{
    double shrinkFactor = pow(cos(M_PI / (N - 1)), STEPS);
    double biggestError = 0.0;
    for (int row = 1; row <= localRows; row++)
        for (int column = 0; column < N; column++) {
            double exactValue = shrinkFactor * startingTemperature(firstGlobalRow + row - 1, column);
            double error = fabs(grid[cellIndex(row, column)] - exactValue);
            if (error > biggestError)
                biggestError = error;
        }
    return biggestError;
}


/*
 * printRankLine
 * -------------
 * Prints one line per rank (rank 0 first, then rank 1): the cores its threads
 * run on, the number of threads, its rows, and how long it spent computing and
 * waiting in the halo exchange. The barrier after each turn makes sure the two
 * lines do not get mixed up.
 */
static void printRankLine(int rank, const char *coreList, int localRows,
                          double computeTime, double haloWaitTime)
{
    for (int turn = 0; turn < 2; turn++) {
        if (rank == turn) {
            printf("[Rank %d] cores: %s| threads: %d | rows: %d (%.0f%%) | compute: %.3f s | halo wait: %.3f s\n",
                   rank, coreList, omp_get_max_threads(), localRows, 100.0 * localRows / N,
                   computeTime, haloWaitTime);
            fflush(stdout);
        }
        MPI_Barrier(MPI_COMM_WORLD);
    }
}


/*
 * main
 * ----
 * 1. Starts MPI with MPI_THREAD_FUNNELED (only the main thread will call MPI) and
 *    checks that there are exactly 2 ranks.
 * 2. Reads the mode and the ratio, decides which rows this rank owns and fills
 *    its part of the plate.
 * 3. Runs STEPS time steps: halo exchange, then compute. The time of both parts
 *    is measured separately. The halo time also includes the time spent waiting
 *    for the slower rank.
 * 4. Checks the result against the exact answer and prints the times.
 */
int main(int argc, char **argv)
{
    int threadSupport, rank, numberOfRanks;
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &threadSupport);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &numberOfRanks);
    if (numberOfRanks != 2 || threadSupport < MPI_THREAD_FUNNELED) {
        if (rank == 0)
            printf("Run with exactly 2 MPI ranks (and an MPI library with thread support).\n");
        MPI_Finalize();
        return 1;
    }

    int asymmetric = 0;
    double ratio = 0.70;
    for (int argumentIndex = 1; argumentIndex < argc; argumentIndex++) {
        if (strcmp(argv[argumentIndex], "--mode=asymmetric") == 0)
            asymmetric = 1;
        if (strncmp(argv[argumentIndex], "--ratio=", 8) == 0)
            ratio = atof(argv[argumentIndex] + 8);
    }

    int rowsOfRank0 = rowsOfRankZero(asymmetric, ratio);
    int localRows = (rank == 0) ? rowsOfRank0 : N - rowsOfRank0;
    int firstGlobalRow = (rank == 0) ? 0 : rowsOfRank0;

    /* own rows 1..localRows plus the two halo rows (0 and localRows + 1) */
    double *currentGrid = malloc((size_t)(localRows + 2) * N * sizeof(double));
    double *nextGrid = malloc((size_t)(localRows + 2) * N * sizeof(double));
    if (currentGrid == NULL || nextGrid == NULL) {
        printf("[Rank %d] not enough memory\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 1);
    }
    fillStartingGrid(currentGrid, localRows, firstGlobalRow);
    fillStartingGrid(nextGrid, localRows, firstGlobalRow);

    /* The outer edge of the plate stays at 0: rank 0 does not update global row 0,
       and rank 1 does not update global row N - 1. */
    int firstRowToUpdate = (rank == 0) ? 2 : 1;
    int lastRowToUpdate = (rank == 1) ? localRows - 1 : localRows;

    char coreList[512];
    listCoresOfMyThreads(coreList, sizeof(coreList));

    MPI_Barrier(MPI_COMM_WORLD);
    double startTime = MPI_Wtime();
    double haloWaitTime = 0.0, computeTime = 0.0;

    for (int step = 0; step < STEPS; step++) {
        double exchangeStart = MPI_Wtime();
        if (asymmetric)
            exchangeHaloAsymmetric(currentGrid, rank, localRows);
        else
            exchangeHaloSymmetric(currentGrid, rank, localRows);
        double computeStart = MPI_Wtime();
        haloWaitTime += computeStart - exchangeStart;

        updateGrid(currentGrid, nextGrid, firstRowToUpdate, lastRowToUpdate);
        computeTime += MPI_Wtime() - computeStart;

        double *swap = currentGrid;          /* the new grid becomes the current grid */
        currentGrid = nextGrid;
        nextGrid = swap;
    }
    double myTotalTime = MPI_Wtime() - startTime;

    double myError = maximumError(currentGrid, localRows, firstGlobalRow);
    double largestError, slowestTime;
    MPI_Reduce(&myError, &largestError, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&myTotalTime, &slowestTime, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    if (rank == 0)
        printf("=== %s mode, N = %d, %d steps ===\n", asymmetric ? "ASYMMETRIC" : "SYMMETRIC", N, STEPS);
    printRankLine(rank, coreList, localRows, computeTime, haloWaitTime);
    if (rank == 0) {
        printf("Total execution time: %.3f s\n", slowestTime);
        printf("Check against exact answer: max error %.1e -> %s\n",
               largestError, largestError < 1e-9 ? "PASS" : "FAIL");
    }

    free(currentGrid);
    free(nextGrid);
    MPI_Finalize();
    return 0;
}
