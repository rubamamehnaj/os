/*
 * ============================================================================
 *  Course      : CSC413 / CSE315 - Design of Operating System
 *  Assignment  : Programming Assignment - Autumn 2026 (Optional Section)
 *  Problem     : C. Windows Kernel-Mode Process Creation Watcher Driver (WDK)
 * ============================================================================
 *
 *  What the driver does:
 *  proc_watch.sys is a kernel-mode driver. When it is loaded (sc start),
 *  DriverEntry registers ProcessNotifyCallback with
 *  PsSetCreateProcessNotifyRoutine(). From then on Windows calls that function
 *  every time ANY process on the computer starts or ends, and the driver prints
 *  the parent PID and the child PID with DbgPrintEx(). The lines can be seen in
 *  Sysinternals DebugView.
 *
 *  WARNING: DriverUnload MUST remove the callback (Remove = TRUE) before the
 *  driver is unloaded. Otherwise, the next time a process starts, Windows would
 *  call code that is no longer in memory, and the computer would crash with a
 *  blue screen (SYSTEM_THREAD_EXCEPTION_NOT_HANDLED).
 *
 *  How to build : Visual Studio 2022 + WDK, "Empty WDM Driver" project, Release | x64
 *  How to run   : sc create procWatch binPath= C:\drivers\proc_watch.sys type= kernel
 *                 sc start procWatch     (open and close Notepad or Calculator)
 *                 sc stop procWatch
 *                 sc delete procWatch
 * ============================================================================
 */
#include <ntddk.h>

DRIVER_INITIALIZE DriverEntry;
DRIVER_UNLOAD DriverUnload;


/*
 * PrintProcessEvent
 * -----------------
 * Prints one line to the kernel debug output, for example:
 *     [proc_watch] PROCESS CREATED | ParentPID: 5812 -> ChildPID: 9104
 * Windows stores process IDs in the HANDLE type, so HandleToULong() turns them
 * into normal numbers for printing.
 * DPFLTR_IHVDRIVER_ID is the debug "component" for drivers that are not from
 * Microsoft. DPFLTR_INFO_LEVEL means the line is only shown when verbose kernel
 * output is turned on in DebugView.
 */
VOID PrintProcessEvent(PCSTR eventName, HANDLE parentProcessId, HANDLE processId)
{
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
               "[proc_watch] %s | ParentPID: %lu -> ChildPID: %lu\n",
               eventName, HandleToULong(parentProcessId), HandleToULong(processId));
}


/*
 * ProcessNotifyCallback
 * ---------------------
 * Windows calls this function for every process on the computer: once when it is
 * created (isCreated = TRUE) and once when it exits (isCreated = FALSE).
 * parentProcessId is the PID of the process that started it, and processId is
 * the PID of the new (or exiting) process.
 * Because it runs for every process in the whole system, it must be short and
 * must never wait for anything; otherwise it would slow down every program start.
 */
VOID ProcessNotifyCallback(HANDLE parentProcessId, HANDLE processId, BOOLEAN isCreated)
{
    if (isCreated)
        PrintProcessEvent("PROCESS CREATED", parentProcessId, processId);
    else
        PrintProcessEvent("PROCESS EXITED ", parentProcessId, processId);
}


/*
 * DriverUnload
 * ------------
 * Windows calls this function when the driver is stopped ("sc stop procWatch").
 * The first thing it does is remove our callback, by calling
 * PsSetCreateProcessNotifyRoutine() again with the second argument TRUE (remove).
 * Windows keeps a list of callback addresses that point INTO our driver. If we
 * left our entry in the list, Windows would jump to that address the next time
 * a process starts, after the driver's code has already been removed from
 * memory, and the computer would crash with a blue screen.
 */
VOID DriverUnload(PDRIVER_OBJECT driverObject)
{
    UNREFERENCED_PARAMETER(driverObject);

    PsSetCreateProcessNotifyRoutine(ProcessNotifyCallback, TRUE);

    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
               "[proc_watch] DriverUnload: Callback Unregistered Cleanly.\n");
}


/*
 * DriverEntry
 * -----------
 * This is the "main" function of the driver. Windows calls it when the driver
 * is loaded ("sc start procWatch").
 *   1. It sets DriverUnload as the unload function. Without one, the driver could
 *      never be stopped.
 *   2. It registers ProcessNotifyCallback with PsSetCreateProcessNotifyRoutine()
 *      (second argument FALSE = add the callback).
 * If the registration fails, it returns the error code, so Windows does not load
 * the driver. registryPath (the driver's key in the registry) is not needed here.
 */
NTSTATUS DriverEntry(PDRIVER_OBJECT driverObject, PUNICODE_STRING registryPath)
{
    NTSTATUS registrationStatus;

    UNREFERENCED_PARAMETER(registryPath);
    driverObject->DriverUnload = DriverUnload;

    registrationStatus = PsSetCreateProcessNotifyRoutine(ProcessNotifyCallback, FALSE);
    if (!NT_SUCCESS(registrationStatus)) {
        DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
                   "[proc_watch] DriverEntry: registration failed (0x%08lX)\n",
                   (ULONG)registrationStatus);
        return registrationStatus;
    }

    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
               "[proc_watch] DriverEntry: Process Watcher Registered.\n");
    return STATUS_SUCCESS;
}
