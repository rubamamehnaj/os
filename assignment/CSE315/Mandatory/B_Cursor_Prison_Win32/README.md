# Problem B: Screen Edge Cursor Prison (Win32 Hook & Window Monitor)

## Files
- `cursor_prison.cpp`: the program (all the code, with comments above every function)
- `build_msvc.bat`: builds it with Visual Studio
- `build_mingw.bat`: builds it with MinGW-w64 / Code::Blocks
- `REPORT.pdf`: this report

## What the question asks, and where I did it
- **A background Windows desktop utility.** Both build scripts make two programs from the same file:
  - `cursor_prison.exe` has a console window that shows messages, which is good for the demo;
  - `cursor_prison_background.exe` has no window at all and runs in the background. You stop it with Ctrl+Shift+Q.
- **Detect when the user focuses the target window, and monitor the foreground window continuously.** This is done by the Win32 hook `SetWinEventHook(EVENT_SYSTEM_FOREGROUND)` and the function `onForegroundWindowChanged`, together with `GetForegroundWindow()` and `GetWindowText()`. The targets are Notepad and Calculator.
- **A centred box, 50% of the primary monitor's width and height.** `calculateSafeZone`, using `GetSystemMetrics()`.
- **When the cursor tries to cross the edge, push it back 10 pixels, smoothly.** `lockCursor` (`ClipCursor()`) and `pushCursorBackInside` (`GetCursorPos()` / `SetCursorPos()`). The push is done in 5 steps of 2 pixels.
- **Emergency exit hotkey Ctrl+Shift+Q.** `RegisterHotKey()` and `exitHotkeyPressed`. It unlocks the cursor, removes the hook and the hotkey, and ends the program cleanly.
- **Key Win32 APIs.** All seven listed functions are used: `GetForegroundWindow`, `GetWindowText`, `GetSystemMetrics`, `GetCursorPos`, `SetCursorPos`, `ClipCursor` and `RegisterHotKey`.
- **The three viva talking points** are at the end of this report.

## How to compile and run (Windows)
- **Visual Studio:** open the *x64 Native Tools Command Prompt for VS 2022*, go to this folder and run `build_msvc.bat`.
- **MinGW-w64:** run `build_mingw.bat`.

Then start `cursor_prison.exe` and test it:
1. Open Notepad or Calculator. The program prints the new foreground window and "cursor locked". The cursor cannot leave a box in the middle of the screen.
2. Push the cursor against the edge of the box. It glides 10 pixels back inside.
3. Switch to another window with Alt+Tab. The program prints "cursor unlocked", and the cursor can move freely.
4. Press **Ctrl+Shift+Q**. The cursor is released and the program ends.

`cursor_prison_background.exe` works the same way, but without any window or messages. You can see it in Task Manager.

I checked that both versions compile without any warnings with MinGW-w64 (`-Wall -Wextra -Wpedantic`). It is a Windows program, so it has to be run on Windows.

## How my program works
`main()`:
- calculates the safe zone;
- registers the Ctrl+Shift+Q hotkey;
- installs the foreground-window hook;
- checks which window is active right now.

Then it runs one loop, every 10 ms:
1. **`exitHotkeyPressed()`** handles the messages waiting for the program with `PeekMessage()`.
   - If one of them is the hotkey, the loop ends.
   - While `PeekMessage()` runs, Windows also calls our hook function `onForegroundWindowChanged()` for every focus change. The hook function checks the title of the new foreground window and sets `targetWindowIsActive`.
2. **If the target window is active:**
   - `lockCursor()` calls `ClipCursor()` to keep the cursor inside the safe zone.
   - `pushCursorBackInside()` reads the cursor position with `GetCursorPos()`. If the cursor is on an edge, it moves it 10 pixels back inside with `SetCursorPos()`, in 5 small steps of 2 pixels with a 5 ms pause between them, so the movement is smooth.
3. **If not, and the cursor was locked:** `unlockCursor()` calls `ClipCursor(NULL)`.
4. **`Sleep(10)`.**

When the hotkey is pressed, the program unlocks the cursor, removes the hook (`UnhookWinEvent`) and the hotkey (`UnregisterHotKey`), and exits.

**The safe zone** (`calculateSafeZone()`) is 50% of the primary monitor's width and height, in the middle of the screen. With width W and height H from `GetSystemMetrics(SM_CXSCREEN)` and `GetSystemMetrics(SM_CYSCREEN)`, it goes from (W/4, H/4) to (3W/4, 3H/4). On a 1920 × 1080 monitor that is (480, 270) to (1440, 810).

**Why a hook.** With the hook, Windows tells the program about each focus change the moment it happens, so the program does not have to ask "which window is in front?" again and again. The hook is *out of context* (`WINEVENT_OUTOFCONTEXT`):
- Windows does not load our code into other programs;
- it calls our function in our own thread, during `PeekMessage()`.

## Viva talking points

**1. How I set up the Windows SDK and compiled the program**
- I installed Visual Studio 2022 with the *Desktop development with C++* workload. It includes the C++ compiler (`cl`) and the Windows SDK, which has `windows.h` and the `.lib` files.
- The *x64 Native Tools Command Prompt* sets the paths, so `cl` can find the SDK.
- `cl /EHsc cursor_prison.cpp user32.lib` compiles and links in one step. `user32.lib` connects the program to `user32.dll`, where the window, cursor, hook and hotkey functions are.
- For the background version, `/link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup` makes a program without a console window that still starts at `main()`.
- With MinGW the same two builds are `g++ cursor_prison.cpp -luser32` and the same command with `-mwindows` added.

**2. How I prevented 100% CPU usage**
- A `while` loop that never waits runs millions of times per second and keeps one CPU core at 100%.
- `Sleep(10)` puts the thread to sleep for 10 ms in every round. While it sleeps, the scheduler does not run it at all.
- So the loop runs only about 100 times per second and uses almost no CPU. This is easy to see in Task Manager.
- 10 ms is still fast enough that the user does not notice any delay.
- The hook also helps: the program does not have to poll for focus changes, because Windows tells it.
- I used `PeekMessage()` instead of `GetMessage()`, because `PeekMessage()` returns at once when there is no message, so the loop never gets stuck.

**3. How the virtual screen works with several monitors**
- Windows puts all the monitors into one big coordinate space, the *virtual screen*.
- The **primary** monitor always starts at (0, 0).
- A monitor placed to the left of it or above it has **negative** coordinates, for example x = −1920.
- `GetSystemMetrics(SM_CXSCREEN / SM_CYSCREEN)` only gives the size of the primary monitor, so my safe zone is always on the primary monitor.
- The whole virtual screen is given by `SM_XVIRTUALSCREEN`, `SM_YVIRTUALSCREEN`, `SM_CXVIRTUALSCREEN` and `SM_CYVIRTUALSCREEN`.
- `GetCursorPos()`, `SetCursorPos()` and `ClipCursor()` all use virtual-screen coordinates, so the same code works on any monitor layout.
