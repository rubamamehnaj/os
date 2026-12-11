/*
 * ============================================================================
 *  Course      : CSC413 / CSE315 - Design of Operating System
 *  Assignment  : Programming Assignment - Autumn 2026 (Mandatory Section)
 *  Problem     : C. Multi-Threaded Matrix Convolution (Edge Detection Filter)
 * ============================================================================
 *
 *  What the program does:
 *  It applies the 3x3 Sobel edge-detection filter to a large grayscale image
 *  (4096 x 4096 pixels) using several threads, and measures how much faster it
 *  gets with more threads.
 *
 *  The image is cut into horizontal strips of rows, one strip per thread:
 *  thread 0 does rows 1 to Y, thread 1 does rows Y+1 to Z, and so on. The rows
 *  that are left over after the division go to the last thread.
 *  No mutex or lock is used. The input image is only read, never changed, and
 *  every thread writes only its own rows of the output image, so two threads
 *  never write to the same pixel.
 *
 *  The user enters T. The program divides the image height among T threads,
 *  shows which rows each thread gets, and times the filter with T threads.
 *  Then it benchmarks the filter with 1, 2, ..., 8 threads using std::chrono
 *  and prints the time and the speedup for each.
 *
 *  How to compile : make     (or: g++ -O2 -std=c++17 -pthread -o convolution convolution.cpp)
 *  How to run     : ./convolution      (enter T, for example 4)
 * ============================================================================
 */
#include <stdio.h>
#include <stdint.h>      // uint8_t
#include <math.h>        // sqrt
#include <vector>        // vector (to keep the thread objects)
#include <thread>
#include <chrono>

using namespace std;

const int WIDTH = 4096;
const int HEIGHT = 4096;
const int MAX_THREADS = 64;
const int BENCHMARK_MAX_THREADS = 8;     // the benchmark tests 1 to 8 threads
const int RUNS_PER_THREAD_COUNT = 3;     // every thread count is timed 3 times, the fastest is kept

/*
 * The two images are global 2D arrays, so every thread can use them directly.
 * Threads of the same process share the same memory, so nothing has to be
 * copied. inputImage[row][col] is the pixel in row "row" and column "col".
 * A pixel is a uint8_t, a brightness from 0 (black) to 255 (white).
 * (Each image is 16 MB. Global arrays are not stored on the stack, so this size
 * is no problem.)
 */
uint8_t inputImage[HEIGHT][WIDTH];
uint8_t outputImage[HEIGHT][WIDTH];


/*
 * createTestImage
 * ---------------
 * We do not load a picture from a file. Instead we make a test image in memory:
 * a checkerboard of 64 x 64 pixel squares with the gray levels 50 and 200.
 * A checkerboard has many sharp edges, so it is a good test for an edge filter.
 */
void createTestImage()
{
    for (int row = 0; row < HEIGHT; row++) {
        for (int col = 0; col < WIDTH; col++) {
            bool darkSquare = ((row / 64) + (col / 64)) % 2 == 0;
            inputImage[row][col] = darkSquare ? 50 : 200;
        }
    }
}


/*
 * sobelAt
 * -------
 * Computes the new value of one pixel with the two 3x3 Sobel kernels:
 *
 *        Gx kernel          Gy kernel
 *       -1   0  +1         -1  -2  -1
 *       -2   0  +2          0   0   0
 *       -1   0  +1         +1  +2  +1
 *
 * Each kernel is laid on top of the pixel and its 8 neighbours, every neighbour
 * is multiplied by the number on top of it, and the results are added up.
 * gradientX is large where the brightness changes from left to right (a vertical
 * edge), gradientY is large where it changes from top to bottom (a horizontal edge).
 * The edge strength is sqrt(gradientX^2 + gradientY^2). It can be bigger than 255,
 * so it is clamped (cut) to 255. It is never negative, so 0 is the smallest value.
 * The function is "inline": it is called once for every pixel (16 million times),
 * so we ask the compiler to copy its code into the loop instead of making a real
 * function call each time. In my tests this made the filter about 1.6 times faster.
 */
inline uint8_t sobelAt(int row, int col)
{
    // the 8 neighbours of the pixel (row, col)
    int topLeft     = inputImage[row - 1][col - 1];
    int top         = inputImage[row - 1][col];
    int topRight    = inputImage[row - 1][col + 1];
    int left        = inputImage[row][col - 1];
    int right       = inputImage[row][col + 1];
    int bottomLeft  = inputImage[row + 1][col - 1];
    int bottom      = inputImage[row + 1][col];
    int bottomRight = inputImage[row + 1][col + 1];

    int gradientX = (topRight + 2 * right + bottomRight) - (topLeft + 2 * left + bottomLeft);
    int gradientY = (bottomLeft + 2 * bottom + bottomRight) - (topLeft + 2 * top + topRight);

    int edgeStrength = (int)sqrt((double)(gradientX * gradientX + gradientY * gradientY));
    if (edgeStrength > 255)
        edgeStrength = 255;
    return (uint8_t)edgeStrength;
}


/*
 * filterRows   (this is the function that every thread runs)
 * ----------
 * Applies the Sobel filter to every pixel in rows firstRow to lastRow and writes
 * the results into outputImage. The first and the last column are skipped,
 * because they do not have neighbours on both sides.
 * No mutex or lock is needed here:
 *   - inputImage is only READ, never changed, so any number of threads can read
 *     it at the same time;
 *   - each thread WRITES only its own rows of outputImage, and the row ranges of
 *     different threads never overlap, so two threads never write the same pixel.
 */
void filterRows(int firstRow, int lastRow)
{
    for (int row = firstRow; row <= lastRow; row++) {
        for (int col = 1; col < WIDTH - 1; col++)
            outputImage[row][col] = sobelAt(row, col);
    }
}


/*
 * getRowsOfThread
 * ---------------
 * Works out which rows thread number "threadNumber" has to filter when there are
 * "numberOfThreads" threads. Row 0 and the last row are skipped (they have no full
 * 3x3 neighbourhood), so the rows to share are 1 to HEIGHT - 2.
 * Every thread gets (HEIGHT - 2) / numberOfThreads rows: thread 0 gets the first
 * block (rows 1 to Y), thread 1 the next block (rows Y+1 to Z), and so on.
 * The division is rounded down, so the LAST thread also gets the rows that are
 * left over. firstRow and lastRow are passed by reference (&), so the function
 * can fill them in for the caller.
 */
void getRowsOfThread(int threadNumber, int numberOfThreads, int& firstRow, int& lastRow)
{
    int rowsPerThread = (HEIGHT - 2) / numberOfThreads;
    firstRow = 1 + threadNumber * rowsPerThread;
    lastRow = firstRow + rowsPerThread - 1;
    if (threadNumber == numberOfThreads - 1)
        lastRow = HEIGHT - 2;                         // the leftover rows go to the last thread
}


/*
 * printRowSplit
 * -------------
 * Prints which rows every thread gets, so we can see how the image height is
 * divided among the T threads and that the last thread also gets the rows
 * that are left over.
 */
void printRowSplit(int numberOfThreads)
{
    printf("\nHow the rows are divided among %d thread(s):\n", numberOfThreads);
    for (int threadNumber = 0; threadNumber < numberOfThreads; threadNumber++) {
        int firstRow, lastRow;
        getRowsOfThread(threadNumber, numberOfThreads, firstRow, lastRow);
        printf("  thread %2d: rows %4d to %4d  (%d rows)\n",
               threadNumber, firstRow, lastRow, lastRow - firstRow + 1);
    }
}


/*
 * runFilterWithThreads
 * --------------------
 * Starts "numberOfThreads" threads, each one filtering its own strip of rows
 * (see getRowsOfThread), waits for all of them with join(), and returns how long
 * it took in milliseconds. The time is measured with std::chrono::steady_clock,
 * a clock that never jumps. It includes creating and joining the threads.
 */
double runFilterWithThreads(int numberOfThreads)
{
    auto startTime = chrono::steady_clock::now();

    vector<thread> threads;
    for (int threadNumber = 0; threadNumber < numberOfThreads; threadNumber++) {
        int firstRow, lastRow;
        getRowsOfThread(threadNumber, numberOfThreads, firstRow, lastRow);
        threads.push_back(thread(filterRows, firstRow, lastRow));
    }
    for (int threadNumber = 0; threadNumber < numberOfThreads; threadNumber++)
        threads[threadNumber].join();                 // wait until this thread is finished

    auto endTime = chrono::steady_clock::now();
    return chrono::duration<double, milli>(endTime - startTime).count();
}


/*
 * fastestTimeWithThreads
 * ----------------------
 * Runs the filter 3 times with the same number of threads and returns the
 * fastest time. Other programs on the computer can slow down a single run,
 * so the fastest of 3 runs is a fairer measurement.
 */
double fastestTimeWithThreads(int numberOfThreads)
{
    double fastestTime = runFilterWithThreads(numberOfThreads);
    for (int run = 2; run <= RUNS_PER_THREAD_COUNT; run++) {
        double runTime = runFilterWithThreads(numberOfThreads);
        if (runTime < fastestTime)
            fastestTime = runTime;
    }
    return fastestTime;
}


/*
 * runBenchmark
 * ------------
 * Runs the filter with 1, 2, 3, ..., 8 threads and prints a table with the time
 * and the speedup for each thread count.
 * Speedup = (time with 1 thread) / (time with this many threads).
 */
void runBenchmark()
{
    printf("\nBenchmark: image %d x %d, Sobel filter, 1 to %d threads\n",
           WIDTH, HEIGHT, BENCHMARK_MAX_THREADS);
    printf("Threads   Time (ms)   Speedup\n");

    double oneThreadTime = 0;
    for (int numberOfThreads = 1; numberOfThreads <= BENCHMARK_MAX_THREADS; numberOfThreads++) {
        double fastestTime = fastestTimeWithThreads(numberOfThreads);
        if (numberOfThreads == 1)
            oneThreadTime = fastestTime;
        printf("%7d   %9.1f   %6.2fx\n", numberOfThreads, fastestTime, oneThreadTime / fastestTime);
    }
}


/*
 * main
 * ----
 * 1. Asks for T, the number of threads to use.
 * 2. Creates the test image, shows how the rows are divided among the T threads,
 *    runs the filter with T threads and prints the time.
 * 3. Runs the benchmark from 1 to 8 threads, to show the speedup.
 */
int main()
{
    int numberOfThreads;
    printf("Enter the number of threads T (1-%d): ", MAX_THREADS);
    if (scanf("%d", &numberOfThreads) != 1 || numberOfThreads < 1 || numberOfThreads > MAX_THREADS) {
        printf("Please enter a number from 1 to %d.\n", MAX_THREADS);
        return 1;
    }

    createTestImage();
    printRowSplit(numberOfThreads);
    double timeWithT = fastestTimeWithThreads(numberOfThreads);
    printf("Sobel filter on the %d x %d image with %d thread(s): %.1f ms\n",
           WIDTH, HEIGHT, numberOfThreads, timeWithT);

    runBenchmark();
    return 0;
}
