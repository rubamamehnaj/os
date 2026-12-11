# Optional A: Linux Kernel /proc Process Inspector Module

## Files
- `proc_inspector.c`: the kernel module (the starter code plus the extension, with comments above every function)
- `Makefile`: the starter Makefile (`KDIR` can be changed to build for another kernel)
- `REPORT.md`: the short technical report on kernel space vs user space memory
- `REPORT.pdf`: this README and the technical report together

## What the question asks, and where I did it
- **A loadable kernel module that shows live process statistics in `/proc/os_stats`, using `seq_file`.**
  - `proc_inspector_init` creates the file with `proc_create`.
  - `os_stats_open` (`single_open`) and `os_stats_show` (`seq_printf`) produce its text.
- **I. The starter module and Makefile.**
  - All of the starter output lines are still there: total processes, caller PID and name, jiffies.
  - The starter Makefile is used; only a `KDIR` option was added.
- **II. The terminal output and the kernel ring buffer output.** See "My test" below: the output of `cat /proc/os_stats` and of `dmesg`.
- **III. Extension: count the processes in TASK_RUNNING and in the sleeping states.** `count_task_state`.
- **III. Extension: print the total virtual memory pages of all user tasks.** `get_virtual_memory_pages`, which uses `mm->total_vm`; kernel threads, which have no `mm`, are skipped.
- **Deliverables:**
  - `proc_inspector.c` and the `Makefile`;
  - the technical report on kernel space vs user space memory (`REPORT.md`, also in `REPORT.pdf`);
  - for the live demonstration, follow the steps below.

## How to compile and run (Ubuntu 22.04 / 24.04)
```
sudo apt install build-essential linux-headers-$(uname -r)
make
sudo insmod proc_inspector.ko
cat /proc/os_stats
sudo rmmod proc_inspector
sudo dmesg | tail -n 4
```
If `insmod` says "Key was rejected by service", Secure Boot is blocking unsigned modules. Use a virtual machine with Secure Boot turned off.

## How my module works
When the module is loaded, `proc_inspector_init()` creates the file `/proc/os_stats`. When a program reads the file, the kernel calls `os_stats_show()`, which:
1. calls `collect_process_statistics()`. This goes through every process with `for_each_process()`. For each process:
   - `count_task_state()` adds it to the right counter. `TASK_RUNNING` counts as running. `TASK_INTERRUPTIBLE` or `TASK_UNINTERRUPTIBLE` counts as sleeping. Anything else (stopped, zombie, ...) counts as other.
   - `get_virtual_memory_pages()` adds its `mm->total_vm` pages to the total. Kernel threads have no user memory (`mm` is NULL), so they add 0.
2. prints everything with `seq_printf()`, including the PID and name of the process that is reading the file (`current`).

When the module is removed, `proc_inspector_exit()` deletes `/proc/os_stats`.

**What I added to the starter code**
- The running / sleeping / other counters and the total virtual memory (the extension).
- `get_task_state()`. The state field is called `__state` since Linux 5.14 (`state` before), so the function picks the right name and the module builds on both old and new kernels.
- Two safety measures:
  - `rcu_read_lock()` / `rcu_read_unlock()` around the loop, because processes can exit while we walk the list;
  - `task_lock()` / `task_unlock()` around reading `mm`, so it cannot be freed while we read it.
- A check that `proc_create()` worked. If it fails, `insmod` fails too.

## My test
The module builds with no warnings against the Ubuntu kernel 6.8.0-155 headers. To test it safely, I booted that same kernel in a QEMU virtual machine, so a bug could only crash the VM. Before reading the file I started one busy loop (R), one sleeping process (S), one stopped process (T) and one zombie (Z):
```
root@vm# insmod proc_inspector.ko && cat /proc/os_stats
=== CSC413 Kernel Process Inspector ===
Total Active Processes : 72
Running (TASK_RUNNING) : 2
Sleeping (S + D)       : 68
Other states           : 2
Total Virtual Memory   : 3610 pages (14 MB)
Current Caller PID     : 97 (cat)
Kernel Jiffies Uptime  : 4294671564

root@vm# rmmod proc_inspector; dmesg
proc_inspector: module verification failed: signature and/or required key missing - tainting kernel
proc_inspector: Loaded module into kernel space.
proc_inspector: /proc/os_stats queried by PID 97.
proc_inspector: /proc/os_stats queried by PID 99.
proc_inspector: Unloaded module cleanly.
```
(PID 99 was a second read of the file, done as the user `nobody`. It worked, because the file has permissions 0444.)

**How to read the output**
- **Running = 2:** `cat` itself (it is the process reading the file) and my busy loop.
- **Other = 2:** the stopped process and the zombie.
- **Cross-check with `ps -o stat`.** `ps` counted 2 R, 1 T, 1 Z, and 29 S + 43 I = 72 sleeping. That is 4 more than my 68, because the `ps | tail | cut | sort | uniq` pipeline added extra processes at that moment.
- **Jiffies is not the uptime in seconds.** On 64-bit Linux the counter starts near 2^32 (minus 5 minutes' worth), so wrap-around bugs show up early. The VM had only been running for about 4 seconds.
- **The "verification failed" line** only means my module is not signed, so the kernel is marked as "tainted". This is normal for a module you build yourself.

## Viva talking points
- **`insmod` and `rmmod`.**
  - `insmod` uses the `init_module` system call: the kernel links the module into itself and runs `proc_inspector_init()`.
  - `rmmod` runs `proc_inspector_exit()`, which must remove `/proc/os_stats`. Otherwise the next `cat` would call code that is no longer there, and the kernel would crash.
- **`seq_file`.** It builds the text in kernel memory and copies it into `cat`'s buffer with `copy_to_user()`. My module never touches user memory itself.
- **`current`** is the process that called `read()`, which is `cat` here.
- **`for_each_process`** visits one entry per process, not per thread. This is the same as `ps -e`.
- **`total_vm`** counts *virtual* pages, including shared libraries and memory that was reserved but never used. So the total is bigger than the RAM really in use.
- **Why RCU and `task_lock()`.** A bad pointer in user space kills one program, but in the kernel it can crash the whole machine. The process list and the `mm` can change while we read them, so we must protect them.
