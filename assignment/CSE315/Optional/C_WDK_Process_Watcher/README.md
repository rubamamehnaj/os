# Optional C: Windows Kernel-Mode Process Creation Watcher (proc_watch.sys)

## Files
- `proc_watch.c`: the whole driver, with comments above every function
- `install_driver.bat`: registers and starts the driver with `sc.exe`
- `uninstall_driver.bat`: stops and removes the driver with `sc.exe`
- `REPORT.pdf`: this README

## What the question asks, and where I did it
- **Write a kernel-mode driver (proc_watch.sys) with the WDK that catches process creation and termination in real time.** `DriverEntry` registers `ProcessNotifyCallback` with `PsSetCreateProcessNotifyRoutine()`.
- **Part I: disable driver signature enforcement and register the service with `sc.exe`.**
  - The F7 boot option is described in step 2 below.
  - `install_driver.bat` runs `sc create ... type= kernel` and `sc start`.
  - `uninstall_driver.bat` runs `sc stop` and `sc delete`.
- **Part II: see the kernel debug output in Sysinternals DebugView, with the parent PID and child PID of each event.** `PrintProcessEvent` uses `DbgPrintEx`. The DebugView settings are in step 2 below.
- **Critical safety warning: unregister the callback in `DriverUnload` before the driver unloads.** `DriverUnload` calls `PsSetCreateProcessNotifyRoutine(ProcessNotifyCallback, TRUE)` as its first step.

## How my driver works
- **`DriverEntry`** is the driver's `main()`. Windows runs it on `sc start`.
  - It sets `DriverUnload` as the unload function.
  - It registers `ProcessNotifyCallback` with `PsSetCreateProcessNotifyRoutine(callback, FALSE)`.
  - If the registration fails, it returns the error, and the driver does not load.
- **`ProcessNotifyCallback`** is then called by Windows every time **any** process starts (`isCreated = TRUE`) or ends (`isCreated = FALSE`).
- **`PrintProcessEvent`** prints one line with the parent PID and the child PID using `DbgPrintEx`.
- **`DriverUnload`** runs on `sc stop`. It removes the callback with `PsSetCreateProcessNotifyRoutine(callback, TRUE)` **before** the driver leaves memory. This is the critical safety step from the assignment.

**What I could check here.** The file compiles and links with **no warnings** using the MinGW-w64 Windows kernel headers. The only kernel functions the driver uses are `DbgPrintEx` and `PsSetCreateProcessNotifyRoutine`. It still has to be built with Visual Studio and the WDK, and run on Windows.

> Test it in a **virtual machine** (VirtualBox, VMware or Hyper-V), and take a snapshot first. A mistake in a driver gives a blue screen.

## 1. Build (Visual Studio 2022 + WDK)
1. Install:
   - Visual Studio 2022 with **Desktop development with C++**;
   - under *Individual components*, **MSVC v143 Spectre-mitigated libs (x64)**;
   - the **Windows Driver Kit (WDK)**.
2. *File → New → Project →* **Empty WDM Driver**, named `proc_watch`.
3. Delete the generated `proc_watch.inf`. A driver started with `sc` does not need one.
4. Add `proc_watch.c` to *Source Files*.
5. Choose **Release | x64** and build. The result is `x64\Release\proc_watch.sys`.

## 2. Load it in the VM
1. **Allow unsigned drivers for one boot.** Hold Shift and click Restart → Troubleshoot → Advanced options → Startup Settings → Restart → press **F7** (Disable driver signature enforcement).
2. Copy `proc_watch.sys` and the two `.bat` files to, for example, `C:\drivers\`.
3. Open **DebugView as Administrator** and turn on *Capture → Capture Kernel* and *Capture → Enable Verbose Kernel Output*.
4. In an **Administrator** command prompt:
```
cd C:\drivers
install_driver.bat C:\drivers\proc_watch.sys
   (open and close Notepad or Calculator)
uninstall_driver.bat
```
The scripts only run these `sc.exe` commands, so you can also type them yourself:
```
sc create procWatch binPath= C:\drivers\proc_watch.sys type= kernel
sc start procWatch
sc stop procWatch
sc delete procWatch
```
The lines in DebugView should look like this (your PIDs will be different):
```
[proc_watch] DriverEntry: Process Watcher Registered.
[proc_watch] PROCESS CREATED | ParentPID: 5812 -> ChildPID: 9104
[proc_watch] PROCESS EXITED  | ParentPID: 5812 -> ChildPID: 9104
[proc_watch] DriverUnload: Callback Unregistered Cleanly.
```

## Viva talking points
- **`DriverEntry` and `DriverUnload`.** `DriverEntry` runs when `sc start` loads the driver. `DriverUnload` runs on `sc stop`. Without an unload function the driver could never be stopped.
- **Why removing the callback matters.**
  - Windows keeps a list of callback addresses that point *into our driver*.
  - If the driver is unloaded without removing its entry, the next process start makes Windows jump to memory that no longer holds our code.
  - The result is a blue screen (SYSTEM_THREAD_EXCEPTION_NOT_HANDLED).
- **The callback runs for every process on the computer.** It must be short and must never wait, or it slows down the whole system.
- **`DbgPrintEx`** writes to the kernel debug output, which DebugView captures. Messages at `DPFLTR_INFO_LEVEL` only show when verbose kernel output is turned on.
- **Driver signing.** 64-bit Windows normally refuses unsigned drivers, to protect against malicious drivers (rootkits). F7 turns the check off for one boot only, for testing.
- **`sc create ... type= kernel`** adds the driver to the Service Control Manager's list as a kernel driver. `sc start` loads it, `sc stop` unloads it, and `sc delete` removes the entry.
- **`HandleToULong`** turns the `HANDLE` type, which Windows uses for process IDs, into a normal number for printing.
