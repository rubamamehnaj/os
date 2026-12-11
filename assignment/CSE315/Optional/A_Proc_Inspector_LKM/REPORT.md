# Report: Kernel Space vs User Space Memory

CSC413 / CSE315, Optional Problem A

## 1. Two modes of the CPU
User programs such as `cat` run in **user mode** (ring 3 on x86). The kernel and every loaded module, including `proc_inspector.ko`, run in **kernel mode** (ring 0). Only kernel mode may run privileged instructions, for example changing page tables or turning interrupts off. A user program can enter the kernel only through fixed doors: system calls (such as `read()`), interrupts and exceptions.

## 2. The address space is split in two
Every process gets its own virtual address space. On 64-bit x86 it is split in half:

| Part | Addresses | What is there |
|---|---|---|
| User space | `0x0000000000000000` – `0x00007fffffffffff` (128 TB) | the program's code, heap, stack and libraries; **different for each process** |
| Kernel space | `0xffff800000000000` – `0xffffffffffffffff` (128 TB) | kernel code and data, the module, a mapping of all RAM; **the same in every process** |

Because the kernel half is mapped into every process, a system call does not have to switch address spaces. When `cat` reads `/proc/os_stats`, the module's code runs "inside" `cat`'s address space. That is why `current->pid` is the PID of `cat`.

## 3. How the boundary is protected
- Each page-table entry has a **user/supervisor bit**. Kernel pages are marked supervisor-only. If a user program touches a kernel address, the CPU raises a page fault and the program gets a segmentation fault.
- Modern CPUs add **SMEP** and **SMAP**. These stop the kernel from accidentally running or reading user memory, except through the special copy functions.
- **KASLR** puts the kernel at a random address on every boot, so attackers cannot guess where kernel code is.

## 4. Moving data across the boundary
- The kernel must never use a pointer from user space directly. It might be invalid or might point into kernel memory.
- The kernel uses `copy_to_user()` and `copy_from_user()`. These check that the address really is in user space and handle bad addresses safely.
- In this module, the **seq_file** layer does that work. `os_stats_show()` writes text into a kernel buffer with `seq_printf()`, and `seq_read()` copies it into the buffer that `cat` passed to `read()`.

## 5. Why kernel code needs extra care
- **A bug crashes everything.** In user space a bad pointer kills one program. In kernel space there is no protection between parts of the kernel, so a bug in a module can crash the whole machine (a "kernel oops" or panic).
- **The data changes under you.**
  - Processes can be created and destroyed while the module walks the process list, so the loop runs inside `rcu_read_lock()`.
  - A process's memory descriptor (`mm`) can be freed when it exits, so it is read under `task_lock()`.
- **No sleeping while holding these locks.** The code inside the loop only reads numbers.

## 6. What the memory numbers show
- `mm->total_vm` is the number of **virtual** pages a process has mapped (4 KB each). That includes shared libraries and memory it reserved but never used, so the total is larger than the RAM actually used.
- **Kernel threads** have no user space at all (`mm == NULL`). They only use kernel memory, which is why they are skipped when adding up the pages.
