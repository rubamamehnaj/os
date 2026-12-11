# Problem C: Multi-Threaded Matrix Convolution (Sobel Edge Detection)

## Files
- `convolution.cpp`: the program (all the code, with comments above every function)
- `Makefile`: builds the program
- `REPORT.pdf`: this report

## What the question asks, and where I did it
- **A 3×3 edge-detection kernel on a large grayscale image, stored in memory as a 2D array of `uint8_t`.** The 4096 × 4096 arrays are `inputImage` and `outputImage`, and the Sobel kernel is in `sobelAt`.
- **Each thread gets a separate horizontal strip of rows, computes the 3×3 neighbourhood for each pixel, clamps the result to [0, 255] and writes it to an output matrix.** This is done in `filterRows`, `sobelAt` and `getRowsOfThread`.
- **Zero-lock partitioning:**
  - thread 0 does rows 1 to Y, thread 1 rows Y+1 to Z, and so on;
  - there is no mutex or lock anywhere;
  - the input is only read, and the output rows never overlap.
- **Enhancement: divide the image height among T threads chosen by the user, with the leftover rows going to the last thread.** `main` reads T, `getRowsOfThread` does the split, and `printRowSplit` shows it.
- **Benchmark the speedup from 1 to 8 threads with std::chrono.** `runBenchmark`, `fastestTimeWithThreads` and `runFilterWithThreads`, using `std::chrono::steady_clock`.

## How to compile and run (Linux, g++)
```
make
./convolution          (enter T, for example 4)
```
The program:
1. shows how the rows are divided among your T threads;
2. times the filter with T threads;
3. runs the benchmark with 1 to 8 threads and prints the time and the speedup for each.

## How my program works
- **The image.** The input and output images are global 2D arrays: `uint8_t inputImage[4096][4096]` and `outputImage[4096][4096]`. A pixel is a brightness from 0 to 255. `createTestImage()` fills the input with a checkerboard of 64 × 64 squares, so there are many edges to find.
- **The filter.** `sobelAt(row, col)` reads the 8 neighbours of a pixel and applies the two 3×3 Sobel kernels:
  - `gradientX` finds vertical edges and `gradientY` finds horizontal edges;
  - the result `sqrt(gradientX² + gradientY²)` is clamped to [0, 255].
- **Splitting the rows.** `getRowsOfThread()` decides which rows each thread gets.
  - Row 0 and row 4095 are skipped, because they do not have a full 3×3 neighbourhood. So rows 1 to 4094 are shared.
  - Every thread gets `(4096 − 2) / T` rows, and the last thread also gets the rows that are left over.
  - `runFilterWithThreads()` starts one `std::thread` per strip; each runs `filterRows(firstRow, lastRow)`. Then `join()` waits for all of them.
- **No locks.**
  - The input image is only *read*, never changed.
  - Each thread *writes* only its own rows of the output image.
  - So two threads never write to the same memory, and no mutex is needed.
- **Timing.** `std::chrono::steady_clock` measures each run, including starting and joining the threads. `fastestTimeWithThreads()` runs the filter 3 times and keeps the fastest time, because other programs can slow down one run. Speedup = time with 1 thread ÷ time with T threads.

## My results (2-core Linux virtual machine), with T = 4
```
How the rows are divided among 4 thread(s):
  thread  0: rows    1 to 1023  (1023 rows)
  thread  1: rows 1024 to 2046  (1023 rows)
  thread  2: rows 2047 to 3069  (1023 rows)
  thread  3: rows 3070 to 4094  (1025 rows)
Sobel filter on the 4096 x 4096 image with 4 thread(s): 31.8 ms

Benchmark: image 4096 x 4096, Sobel filter, 1 to 8 threads
Threads   Time (ms)   Speedup
      1        59.3     1.00x
      2        31.1     1.90x
      3        31.6     1.88x
      4        29.5     2.01x
      5        34.8     1.71x
      6        34.6     1.72x
      7        30.7     1.93x
      8        30.0     1.98x
```
- **The split.** 4094 rows ÷ 4 = 1023 rows per thread, with 2 left over, so the last thread does 1025 rows.
- **With 2 threads** the program is almost 2 times faster, because both cores are working.
- **More than 2 threads.** My virtual machine has only 2 cores, so more threads cannot make it faster than about 2×; extra threads just take turns on the 2 cores. The small ups and downs above 2 threads are noise from the virtual machine.
- **On a laptop with 8 cores** the speedup should keep growing up to about 8 threads.

**Correctness check.** I filled the image with random values and compared the output for 2 to 9 threads with the 1-thread output. It was byte-for-byte the same every time. I also checked one pixel by hand.

## Viva talking points
- **Why no mutex is needed.**
  - A race condition needs two threads using the same memory, where at least one of them writes.
  - Here the input is only read, and the output rows of different threads never overlap.
- **Why the speedup stops at the number of cores.** Threads only run at the same time if they are on different cores.
- **Why the images are global.** All threads of a process share the same memory (the same address space), so every thread can use the arrays directly and nothing is copied.
- **Why `sobelAt` is `inline`.**
  - It is called once per pixel, about 16 million times.
  - `inline` lets the compiler put the code straight into the loop, so there is no function call each time.
  - In my tests the version without `inline` took about 83 ms with 1 thread instead of about 52 ms.
- **Why `join()`.** The time can only be measured after every thread has finished. `join()` also makes sure no thread is still writing when the program uses the output.
