/*
 * ============================================================================
 *  Course      : CSC413 / CSE315 - Design of Operating System
 *  Assignment  : Programming Assignment - Autumn 2026 (Optional Section)
 *  Problem     : A. Linux Kernel /proc Process Inspector Module
 * ============================================================================
 *
 *  What the module does:
 *  This is a loadable kernel module (LKM). When it is loaded, it creates the
 *  virtual file /proc/os_stats. Every time a user program reads that file (for
 *  example "cat /proc/os_stats"), the kernel calls os_stats_show(). That function
 *  walks through the list of all processes (the task_struct list) and prints:
 *    - the total number of processes                       (starter code)
 *    - how many are running and how many are sleeping      (extension)
 *    - the total virtual memory pages of all user tasks    (extension)
 *    - the PID and the name of the process reading the file (starter code)
 *    - the kernel uptime in jiffies                         (starter code)
 *
 *  How to compile : make
 *  How to test    : sudo insmod proc_inspector.ko
 *                   cat /proc/os_stats
 *                   sudo rmmod proc_inspector
 *                   sudo dmesg | tail
 * ============================================================================
 */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/sched/signal.h>    /* for_each_process() */
#include <linux/sched/task.h>      /* task_lock(), task_unlock() */
#include <linux/mm_types.h>        /* struct mm_struct */
#include <linux/jiffies.h>
#include <linux/version.h>         /* LINUX_VERSION_CODE */

#define PROC_NAME "os_stats"

MODULE_LICENSE("GPL");
MODULE_AUTHOR("CSC413 Student");
MODULE_DESCRIPTION("Linux /proc Process Inspector LKM");

/* The numbers we collect while we walk through all the processes. */
struct process_statistics {
    int total_processes;
    int running_processes;
    int sleeping_processes;
    int other_processes;
    unsigned long total_virtual_memory_pages;
};


/*
 * get_task_state
 * --------------
 * Returns the state of a task: TASK_RUNNING, TASK_INTERRUPTIBLE, and so on.
 * In Linux 5.14 the field in task_struct was renamed from "state" to "__state",
 * so we use the kernel version to pick the right name. This way the module
 * builds on both old and new kernels.
 * READ_ONCE() reads the value exactly once, because the scheduler on another
 * CPU can change the state at the same moment.
 */
static unsigned int get_task_state(struct task_struct *task)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 14, 0)
    return READ_ONCE(task->__state);
#else
    return READ_ONCE(task->state);
#endif
}


/*
 * count_task_state
 * ----------------
 * Looks at the state of one task and adds 1 to the matching counter:
 *   TASK_RUNNING                  -> running (on a CPU now, or ready and waiting for one)
 *   TASK_INTERRUPTIBLE (ps: S) or
 *   TASK_UNINTERRUPTIBLE (ps: D)  -> sleeping (waiting for an event or for I/O)
 *   anything else                 -> other (stopped, traced, zombie, ...)
 * The states are bit flags, so we test the sleeping states with "&".
 */
static void count_task_state(struct task_struct *task, struct process_statistics *statistics)
{
    unsigned int task_state = get_task_state(task);

    if (task_state == TASK_RUNNING)
        statistics->running_processes++;
    else if (task_state & (TASK_INTERRUPTIBLE | TASK_UNINTERRUPTIBLE))
        statistics->sleeping_processes++;
    else
        statistics->other_processes++;
}


/*
 * get_virtual_memory_pages
 * ------------------------
 * Returns the number of virtual memory pages of one task (mm->total_vm).
 * task->mm points to the task's memory descriptor, which describes its user
 * address space. Kernel threads have no user address space, so their mm is
 * NULL and they count as 0 pages.
 * task_lock() makes sure the mm cannot be freed while we read it, for example
 * if the process exits at exactly this moment. Without it we could read freed
 * memory, and in the kernel that can crash the whole system.
 */
static unsigned long get_virtual_memory_pages(struct task_struct *task)
{
    unsigned long memory_pages = 0;

    task_lock(task);
    if (task->mm != NULL)
        memory_pages = task->mm->total_vm;
    task_unlock(task);

    return memory_pages;
}


/*
 * collect_process_statistics
 * --------------------------
 * Walks through every process in the system with for_each_process() and fills
 * in the statistics. Processes can be created or can exit while we walk the list.
 * The list is protected by RCU (Read-Copy-Update), so we walk it between
 * rcu_read_lock() and rcu_read_unlock(). While we are inside, no task_struct we
 * are looking at can be freed. We must not sleep inside this section.
 */
static void collect_process_statistics(struct process_statistics *statistics)
{
    struct task_struct *task;

    statistics->total_processes = 0;
    statistics->running_processes = 0;
    statistics->sleeping_processes = 0;
    statistics->other_processes = 0;
    statistics->total_virtual_memory_pages = 0;

    rcu_read_lock();
    for_each_process(task) {
        statistics->total_processes++;
        count_task_state(task, statistics);
        statistics->total_virtual_memory_pages += get_virtual_memory_pages(task);
    }
    rcu_read_unlock();
}


/*
 * os_stats_show
 * -------------
 * The seq_file code calls this function every time /proc/os_stats is read.
 * We collect the statistics and print them with seq_printf() into a kernel
 * buffer. The seq_file code then copies the text to the buffer of the user
 * program in a safe way, so this module never writes into user memory itself.
 * "current" is the task that is running this code right now, which is the
 * process that is reading the file (for example "cat").
 * One page is PAGE_SIZE bytes (4096 on x86), so pages * PAGE_SIZE / 2^20 is MB.
 */
static int os_stats_show(struct seq_file *output, void *unused)
{
    struct process_statistics statistics;
    unsigned long total_megabytes;

    collect_process_statistics(&statistics);
    total_megabytes = (statistics.total_virtual_memory_pages * PAGE_SIZE) >> 20;

    seq_printf(output, "=== CSC413 Kernel Process Inspector ===\n");
    seq_printf(output, "Total Active Processes : %d\n", statistics.total_processes);
    seq_printf(output, "Running (TASK_RUNNING) : %d\n", statistics.running_processes);
    seq_printf(output, "Sleeping (S + D)       : %d\n", statistics.sleeping_processes);
    seq_printf(output, "Other states           : %d\n", statistics.other_processes);
    seq_printf(output, "Total Virtual Memory   : %lu pages (%lu MB)\n",
               statistics.total_virtual_memory_pages, total_megabytes);
    seq_printf(output, "Current Caller PID     : %d (%s)\n", current->pid, current->comm);
    seq_printf(output, "Kernel Jiffies Uptime  : %lu\n", jiffies);

    printk(KERN_INFO "proc_inspector: /proc/%s queried by PID %d.\n", PROC_NAME, current->pid);
    return 0;
}


/*
 * os_stats_open
 * -------------
 * Called when a program opens /proc/os_stats. single_open() connects the open
 * file to os_stats_show(), so the whole text is made in one go when it is read.
 */
static int os_stats_open(struct inode *inode, struct file *file)
{
    return single_open(file, os_stats_show, NULL);
}


/*
 * os_stats_fops
 * -------------
 * Tells the /proc file system which functions handle our file:
 * our own open function, and the ready-made seq_file functions for reading,
 * seeking and closing (single_release frees what single_open allocated).
 */
static const struct proc_ops os_stats_fops = {
    .proc_open    = os_stats_open,
    .proc_read    = seq_read,
    .proc_lseek   = seq_lseek,
    .proc_release = single_release,
};


/*
 * proc_inspector_init
 * -------------------
 * Runs when the module is loaded with insmod. It creates /proc/os_stats with
 * the permissions 0444 (everyone may read it, nobody may write it).
 * If the file cannot be created, we return an error code, so insmod fails
 * instead of loading a module that does nothing.
 */
static int __init proc_inspector_init(void)
{
    if (proc_create(PROC_NAME, 0444, NULL, &os_stats_fops) == NULL) {
        printk(KERN_ERR "proc_inspector: could not create /proc/%s\n", PROC_NAME);
        return -ENOMEM;
    }
    printk(KERN_INFO "proc_inspector: Loaded module into kernel space.\n");
    return 0;
}


/*
 * proc_inspector_exit
 * -------------------
 * Runs when the module is removed with rmmod. It removes /proc/os_stats.
 * This is important: if the file stayed after the module's code is gone,
 * the next read of it would jump into freed memory and crash the kernel.
 */
static void __exit proc_inspector_exit(void)
{
    remove_proc_entry(PROC_NAME, NULL);
    printk(KERN_INFO "proc_inspector: Unloaded module cleanly.\n");
}

module_init(proc_inspector_init);
module_exit(proc_inspector_exit);
