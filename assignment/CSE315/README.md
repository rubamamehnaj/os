# CSC413 / CSE315 Design of Operating System
## Programming Assignment, Autumn 2026

Every problem is in its own folder. Each folder has:
- the source code;
- the build files (a `Makefile`, or `.bat` / `.sh` scripts);
- a `README.md` and a `REPORT.pdf` with the same content. They explain how to compile and run the program, how it works, my results, and the viva talking points.

Every function in the code has a comment above it that explains what it does and why. Every README starts with a list called "What the question asks, and where I did it". It goes through the question line by line and names the function or file that does each part.

## Mandatory section
| Folder | Problem | Language | Build and run |
|---|---|---|---|
| `Mandatory/A_Parallel_Prime_Counter` | A. Parallel Prime Number Counter | C, Linux | `make`, then `./prime_counter` |
| `Mandatory/B_Cursor_Prison_Win32` | B. Screen Edge Cursor Prison | C++, Windows | `build_msvc.bat` or `build_mingw.bat`, then `cursor_prison.exe` (or the windowless `cursor_prison_background.exe`) |
| `Mandatory/C_Matrix_Convolution` | C. Multi-Threaded Matrix Convolution | C++, Linux | `make`, then `./convolution` |
| `Mandatory/D_MLFQ_Scheduler` | D. Aging-Enabled MLFQ Simulator | C++ | `make`, then `./mlfq < sample_input.txt` |
| `Mandatory/E_RealTime_Scheduler` | E. RM / EDF + Polling Server | C++ | `make`, then `./rt_scheduler < sample_rm.txt` (also `sample_edf.txt`, `sample_deadline_rm.txt`, `sample_deadline_edf.txt`) |

## Optional section
| Folder | Problem | Language | Build and run |
|---|---|---|---|
| `Optional/A_Proc_Inspector_LKM` | A. Linux /proc Process Inspector | C, Linux kernel module | `make`, `sudo insmod proc_inspector.ko`, `cat /proc/os_stats` |
| `Optional/B_RMI_Resource_Monitor` | B. Distributed Resource Monitor | Java RMI (Swing GUI client) | `./build.sh`, `./run_server.sh`, `./run_client.sh` |
| `Optional/C_WDK_Process_Watcher` | C. Windows Process Creation Watcher | C, Windows driver (WDK) | Visual Studio + WDK, then `install_driver.bat` / `uninstall_driver.bat`; see its README |
| `Optional/D_Hybrid_MPI_OpenMP_Heat` | D. Hybrid MPI + OpenMP Heat Diffusion | C, Open MPI, OpenMP | `./find_cores.sh`, `make`, `./run_symmetric.sh`, `./run_asymmetric.sh` (two machines: `./run_two_nodes.sh`) |

## Software needed
- **Linux (Ubuntu 22.04 / 24.04):**
  `sudo apt install build-essential openmpi-bin libopenmpi-dev default-jdk linux-headers-$(uname -r)`
- **Windows:**
  - Visual Studio 2022 with *Desktop development with C++*, or MinGW-w64;
  - the Windows Driver Kit (WDK) for Optional C.

## How I tested
- **Linux programs.** I built and ran all of them on Ubuntu 24.04 (a 2-core virtual machine). The outputs in the reports come from these runs.
- **Windows programs (Mandatory B and Optional C).** I compiled them with MinGW-w64 with no warnings (for B both the console and the background version). They have to be run on Windows.
- **Optional B.** I tested the client's window on a virtual screen (Xvfb), and the crash, restart and freeze recovery in the terminal.
- **Optional A.** I loaded the module and read `/proc/os_stats` on the Ubuntu 6.8 kernel, running inside a QEMU virtual machine.
- **Timing results** (A, C and Optional D) depend on the computer, so they will be different on another machine.
